#include "twl_wifi.h"

#include <nitro.h>
#include <nitro/math/dgt.h>
#include <stddef.h>
#include <string.h>

#include "heap.h"
#include "savedata.h"

#define SHARED_REQ_HEADER_SIZE 192

#define START_TIMEOUT_FRAMES   (60 * 12)
#define CONNECT_TIMEOUT_FRAMES (60 * 25)
#define DHCP_RETRY_FRAMES      (60 * 2)
#define DHCP_MAX_TRIES         8

#define SETTINGS_MAGIC          0x53505746
#define SETTINGS_PRIMARY_ADDR   (63 * 0x1000)
#define SETTINGS_SECONDARY_ADDR (127 * 0x1000)

enum DhcpStage {
    DHCP_STAGE_NONE = 0,
    DHCP_STAGE_DISCOVER,
    DHCP_STAGE_REQUEST,
    DHCP_STAGE_DONE,
};

typedef struct TwlWifiManager {
    void *alloc;
    BOOL ownsAlloc;
    BOOL linkMode;
    TwlWifiRxHandler rxHandler;
    TwlWifiShared *shared;
    enum TwlWifiState state;
    u32 stateFrames;
    u32 disconnectReason;
    BOOL connectPending;
    u8 dhcpStage;
    u8 dhcpTries;
    u16 dhcpTimer;
    u32 xid;
    u8 offerIp[4];
    u8 offerServer[4];
    TwlWifiIpConfig ip;
} TwlWifiManager;

static TwlWifiManager sTwl;
static u8 sFrame[14 + 20 + 8 + 300];

static void SetState(enum TwlWifiState state)
{
    sTwl.state = state;
    sTwl.stateFrames = 0;
}

static void FlushRequest(void)
{
    DC_FlushRange(&sTwl.shared->req, SHARED_REQ_HEADER_SIZE);
    DC_WaitWriteBufferEmpty();
}

BOOL TwlWifi_IsAvailable(void)
{
    return PXI_IsCallbackReady(TWLWIFI_PXI_TAG, PXI_PROC_ARM7);
}

BOOL TwlWifi_Start(enum HeapID heapID)
{
    void *mem;

    if (sTwl.shared != NULL) {
        return TRUE;
    }

    if (!TwlWifi_IsAvailable()) {
        return FALSE;
    }

    mem = Heap_Alloc(heapID, TWL_WIFI_BUFFER_SIZE);

    if (mem == NULL) {
        return FALSE;
    }

    if (!TwlWifi_StartWithBuffer(mem)) {
        Heap_Free(mem);
        return FALSE;
    }

    sTwl.ownsAlloc = TRUE;
    return TRUE;
}

BOOL TwlWifi_StartWithBuffer(void *mem)
{
    TwlWifiShared *shared;

    if (sTwl.shared != NULL || mem == NULL || !TwlWifi_IsAvailable()) {
        return FALSE;
    }

    MI_CpuClear8(&sTwl, sizeof(sTwl));

    sTwl.alloc = mem;
    shared = (TwlWifiShared *)(((u32)sTwl.alloc + 31) & ~31);
    sTwl.shared = shared;

    MI_CpuClear8(shared, sizeof(TwlWifiShared));
    shared->req.magic = TWLWIFI_MAGIC;
    shared->req.reqMode = TWLWIFI_MODE_SCAN;
    DC_FlushRange(shared, sizeof(TwlWifiShared));
    DC_WaitWriteBufferEmpty();

    PXI_SendWordByFifo(TWLWIFI_PXI_TAG, ((u32)shared - HW_MAIN_MEM) >> 5, FALSE);
    SetState(TWL_WIFI_STATE_STARTING);

    return TRUE;
}

static void WaitVBlank(void)
{
    while (*(vu16 *)REG_VCOUNT_ADDR != 192) {
    }

    while (*(vu16 *)REG_VCOUNT_ADDR == 192) {
    }
}

void TwlWifi_Stop(void)
{
    TwlWifiShared *shared = sTwl.shared;

    if (shared == NULL) {
        return;
    }

    shared->req.reqMode = TWLWIFI_MODE_OFF;
    FlushRequest();

    for (int i = 0; i < 180; i++) {
        WaitVBlank();
        DC_InvalidateRange(&shared->status, 32);

        if (shared->status.curMode == TWLWIFI_MODE_OFF) {
            break;
        }
    }

    PXI_SendWordByFifo(TWLWIFI_PXI_TAG, 0, FALSE);

    for (int i = 0; i < 4; i++) {
        WaitVBlank();
    }

    if (sTwl.ownsAlloc) {
        Heap_Free(sTwl.alloc);
    }

    MI_CpuClear8(&sTwl, sizeof(sTwl));
}

void TwlWifi_Scan(void)
{
    if (sTwl.shared == NULL) {
        return;
    }

    sTwl.connectPending = FALSE;
    sTwl.dhcpStage = DHCP_STAGE_NONE;
    sTwl.shared->req.reqMode = TWLWIFI_MODE_SCAN;
    FlushRequest();

    if (sTwl.state != TWL_WIFI_STATE_STARTING && sTwl.state != TWL_WIFI_STATE_FAILED_INIT) {
        SetState(TWL_WIFI_STATE_SCANNING);
    }
}

void TwlWifi_Connect(const TwlWifiAp *ap, const u8 *pmk)
{
    TwlWifiRequest *req;

    if (sTwl.shared == NULL) {
        return;
    }

    req = &sTwl.shared->req;
    req->ap = *ap;
    req->passLen = 0;

    if (pmk != NULL) {
        MI_CpuCopy8(pmk, req->pmk, sizeof(req->pmk));
        req->hasPmk = 1;
    } else {
        MI_CpuClear8(req->pmk, sizeof(req->pmk));
        req->hasPmk = 0;
    }

    req->reqMode = TWLWIFI_MODE_IDLE;
    FlushRequest();

    MI_CpuClear8(&sTwl.ip, sizeof(sTwl.ip));
    sTwl.dhcpStage = DHCP_STAGE_NONE;
    sTwl.connectPending = TRUE;
    sTwl.disconnectReason = 0;
    SetState(TWL_WIFI_STATE_ASSOCIATING);
}

enum TwlWifiState TwlWifi_GetState(void)
{
    return sTwl.state;
}

const TwlWifiIpConfig *TwlWifi_GetIpConfig(void)
{
    return &sTwl.ip;
}

const u8 *TwlWifi_GetMacAddr(void)
{
    if (sTwl.shared == NULL) {
        return NULL;
    }

    return sTwl.shared->status.macAddr;
}

u32 TwlWifi_GetDisconnectReason(void)
{
    return sTwl.disconnectReason;
}

int TwlWifi_GetApList(TwlWifiAp *out, int max)
{
    int count = 0;

    if (sTwl.shared == NULL) {
        return 0;
    }

    for (int i = 0; i < TWLWIFI_MAX_AP; i++) {
        const TwlWifiAp *ap = &sTwl.shared->status.aps[i];
        int pos;

        if (!ap->active || ap->ssidLen == 0 || ap->ssid[0] == 0) {
            continue;
        }

        for (pos = 0; pos < count; pos++) {
            if (out[pos].ssidLen == ap->ssidLen && memcmp(out[pos].ssid, ap->ssid, ap->ssidLen) == 0) {
                break;
            }
        }

        if (pos < count) {
            if (ap->rssi > out[pos].rssi) {
                out[pos] = *ap;
            }

            continue;
        }

        if (count < max) {
            out[count++] = *ap;
        }
    }

    for (int i = 1; i < count; i++) {
        TwlWifiAp tmp = out[i];
        int j = i - 1;

        while (j >= 0 && out[j].rssi < tmp.rssi) {
            out[j + 1] = out[j];
            j--;
        }

        out[j + 1] = tmp;
    }

    return count;
}

static BOOL SendFrameLocked(const u8 *head, u32 headLen, const u8 *body, u32 bodyLen)
{
    TwlWifiShared *shared = sTwl.shared;
    u8 *data;
    u32 need, w, r;
    u32 len = headLen + bodyLen;

    if (shared == NULL || len > 1600) {
        return FALSE;
    }

    data = shared->req.txData;
    need = 4 + ((len + 3) & ~3);
    w = shared->req.txWrite;

    DC_InvalidateRange(&shared->status, 32);
    r = shared->status.txRead;

    if (w >= r) {
        if (w + need + 4 > TWLWIFI_TX_SIZE) {
            if (need >= r) {
                return FALSE;
            }

            *(u32 *)(data + w) = TWLWIFI_WRAP;
            DC_FlushRange(data + w, 4);
            w = 0;
        }
    } else if (w + need >= r) {
        return FALSE;
    }

    *(u32 *)(data + w) = len;
    MI_CpuCopy8(head, data + w + 4, headLen);

    if (bodyLen > 0) {
        MI_CpuCopy8(body, data + w + 4 + headLen, bodyLen);
    }

    DC_FlushRange(data + w, need);
    DC_WaitWriteBufferEmpty();
    shared->req.txWrite = w + need;
    FlushRequest();

    return TRUE;
}

BOOL TwlWifi_SendFrame2(const u8 *head, u32 headLen, const u8 *body, u32 bodyLen)
{
    OSIntrMode e = OS_DisableInterrupts();
    BOOL ok = SendFrameLocked(head, headLen, body, bodyLen);

    OS_RestoreInterrupts(e);
    return ok;
}

BOOL TwlWifi_SendFrame(const u8 *frame, u32 len)
{
    return TwlWifi_SendFrame2(frame, len, NULL, 0);
}

static u16 IpChecksum(const u8 *p, int len)
{
    u32 sum = 0;

    for (int i = 0; i < len; i += 2) {
        sum += (p[i] << 8) | p[i + 1];
    }

    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }

    return (u16)~sum;
}

static void SendDhcp(u8 type)
{
    u8 *ip = sFrame + 14;
    u8 *udp = ip + 20;
    u8 *bootp = udp + 8;
    u8 *opt = bootp + 240;
    u32 bootpLen, total;
    u16 sum;

    MI_CpuClear8(sFrame, sizeof(sFrame));
    MI_CpuFill8(sFrame, 0xFF, 6);
    MI_CpuCopy8(sTwl.shared->status.macAddr, sFrame + 6, 6);
    sFrame[12] = 0x08;
    sFrame[13] = 0x00;

    bootp[0] = 1;
    bootp[1] = 1;
    bootp[2] = 6;
    bootp[4] = (u8)(sTwl.xid >> 24);
    bootp[5] = (u8)(sTwl.xid >> 16);
    bootp[6] = (u8)(sTwl.xid >> 8);
    bootp[7] = (u8)sTwl.xid;
    bootp[10] = 0x80;
    MI_CpuCopy8(sTwl.shared->status.macAddr, bootp + 28, 6);
    bootp[236] = 99;
    bootp[237] = 130;
    bootp[238] = 83;
    bootp[239] = 99;

    *opt++ = 53;
    *opt++ = 1;
    *opt++ = type;

    *opt++ = 61;
    *opt++ = 7;
    *opt++ = 1;
    MI_CpuCopy8(sTwl.shared->status.macAddr, opt, 6);
    opt += 6;

    if (type == 3) {
        *opt++ = 50;
        *opt++ = 4;
        MI_CpuCopy8(sTwl.offerIp, opt, 4);
        opt += 4;

        *opt++ = 54;
        *opt++ = 4;
        MI_CpuCopy8(sTwl.offerServer, opt, 4);
        opt += 4;
    }

    *opt++ = 55;
    *opt++ = 3;
    *opt++ = 1;
    *opt++ = 3;
    *opt++ = 6;

    *opt++ = 255;

    bootpLen = (u32)(opt - bootp);

    if (bootpLen < 300) {
        bootpLen = 300;
    }

    total = 20 + 8 + bootpLen;

    ip[0] = 0x45;
    ip[2] = (u8)(total >> 8);
    ip[3] = (u8)total;
    ip[8] = 64;
    ip[9] = 17;
    MI_CpuFill8(ip + 16, 0xFF, 4);
    sum = IpChecksum(ip, 20);
    ip[10] = (u8)(sum >> 8);
    ip[11] = (u8)sum;

    udp[1] = 68;
    udp[3] = 67;
    udp[4] = (u8)((8 + bootpLen) >> 8);
    udp[5] = (u8)(8 + bootpLen);

    TwlWifi_SendFrame(sFrame, 14 + total);
}

static void StartDhcp(void)
{
    const u8 *mac = sTwl.shared->status.macAddr;

    sTwl.xid = ((u32)mac[3] << 24 | (u32)mac[4] << 16 | (u32)mac[5] << 8) ^ (u32)OS_GetTick();
    sTwl.dhcpStage = DHCP_STAGE_DISCOVER;
    sTwl.dhcpTries = 0;
    sTwl.dhcpTimer = 0;
    MI_CpuClear8(&sTwl.ip, sizeof(sTwl.ip));
}

static void HandleDhcp(const u8 *f, u32 len)
{
    const u8 *ip = f + 14;
    const u8 *udp, *bootp, *opt, *end;
    u32 ihl;
    u8 type = 0;
    u8 server[4] = { 0 };
    TwlWifiIpConfig cfg;

    if (len < 14 + 20 + 8 + 240 || f[12] != 0x08 || f[13] != 0x00 || (ip[0] >> 4) != 4 || ip[9] != 17) {
        return;
    }

    ihl = (ip[0] & 15) * 4;
    udp = ip + ihl;
    bootp = udp + 8;

    if (udp[2] != 0 || udp[3] != 68 || (u32)(bootp - f) + 240 > len) {
        return;
    }

    if (bootp[0] != 2 || bootp[4] != (u8)(sTwl.xid >> 24) || bootp[5] != (u8)(sTwl.xid >> 16) || bootp[6] != (u8)(sTwl.xid >> 8) || bootp[7] != (u8)sTwl.xid) {
        return;
    }

    if (bootp[236] != 99 || bootp[237] != 130 || bootp[238] != 83 || bootp[239] != 99) {
        return;
    }

    MI_CpuClear8(&cfg, sizeof(cfg));
    MI_CpuCopy8(bootp + 16, cfg.ip, 4);

    opt = bootp + 240;
    end = f + len;

    while (opt < end && *opt != 255) {
        u8 code = opt[0];
        u8 olen;

        if (code == 0) {
            opt++;
            continue;
        }

        if (opt + 2 > end) {
            break;
        }

        olen = opt[1];

        if (opt + 2 + olen > end) {
            break;
        }

        switch (code) {
        case 53:
            type = opt[2];
            break;
        case 54:
            if (olen >= 4) {
                MI_CpuCopy8(opt + 2, server, 4);
            }
            break;
        case 1:
            if (olen >= 4) {
                MI_CpuCopy8(opt + 2, cfg.mask, 4);
            }
            break;
        case 3:
            if (olen >= 4) {
                MI_CpuCopy8(opt + 2, cfg.gateway, 4);
            }
            break;
        case 6:
            if (olen >= 4) {
                MI_CpuCopy8(opt + 2, cfg.dns[0], 4);
            }
            if (olen >= 8) {
                MI_CpuCopy8(opt + 6, cfg.dns[1], 4);
            }
            break;
        }

        opt += 2 + olen;
    }

    if (sTwl.dhcpStage == DHCP_STAGE_DISCOVER && type == 2) {
        MI_CpuCopy8(cfg.ip, sTwl.offerIp, 4);
        MI_CpuCopy8(server, sTwl.offerServer, 4);
        sTwl.dhcpStage = DHCP_STAGE_REQUEST;
        sTwl.dhcpTries = 0;
        sTwl.dhcpTimer = 0;
    } else if (sTwl.dhcpStage == DHCP_STAGE_REQUEST && type == 5) {
        MI_CpuCopy8(server, cfg.server, 4);
        sTwl.ip = cfg;
        sTwl.dhcpStage = DHCP_STAGE_DONE;
        SetState(TWL_WIFI_STATE_CONNECTED);
    } else if (sTwl.dhcpStage == DHCP_STAGE_REQUEST && type == 6) {
        StartDhcp();
    }
}

static void ProcessRx(void)
{
    TwlWifiShared *shared = sTwl.shared;
    u32 r = shared->req.rxRead;
    u32 w = shared->status.rxWrite;
    u8 *data = shared->status.rxData;

    if (r == w) {
        return;
    }

    while (r != w) {
        u32 len;

        DC_InvalidateRange(data + r, 4);
        len = *(u32 *)(data + r);

        if (len == TWLWIFI_WRAP) {
            r = 0;
            continue;
        }

        if (len > TWLWIFI_RX_SIZE || r + 4 + len > TWLWIFI_RX_SIZE) {
            r = w;
            break;
        }

        DC_InvalidateRange(data + r + 4, len);

        if (sTwl.linkMode) {
            if (sTwl.rxHandler != NULL) {
                sTwl.rxHandler(data + r + 4, len);
            }
        } else if (sTwl.dhcpStage == DHCP_STAGE_DISCOVER || sTwl.dhcpStage == DHCP_STAGE_REQUEST) {
            HandleDhcp(data + r + 4, len);
        }

        r += 4 + ((len + 3) & ~3);

        if (r >= TWLWIFI_RX_SIZE) {
            r = 0;
        }
    }

    shared->req.rxRead = r;
    FlushRequest();
}

static void UpdateDhcp(void)
{
    if (sTwl.dhcpStage != DHCP_STAGE_DISCOVER && sTwl.dhcpStage != DHCP_STAGE_REQUEST) {
        return;
    }

    if (sTwl.dhcpTimer > 0) {
        sTwl.dhcpTimer--;
        return;
    }

    if (sTwl.dhcpTries >= DHCP_MAX_TRIES) {
        sTwl.dhcpStage = DHCP_STAGE_NONE;
        SetState(TWL_WIFI_STATE_FAILED_DHCP);
        return;
    }

    SendDhcp(sTwl.dhcpStage == DHCP_STAGE_DISCOVER ? 1 : 3);
    sTwl.dhcpTries++;
    sTwl.dhcpTimer = DHCP_RETRY_FRAMES;
}

void TwlWifi_Update(void)
{
    TwlWifiShared *shared = sTwl.shared;
    u8 cur;

    if (shared == NULL) {
        return;
    }

    sTwl.stateFrames++;
    DC_InvalidateRange(&shared->status, sizeof(TwlWifiStatus));
    cur = shared->status.curMode;

    switch (sTwl.state) {
    case TWL_WIFI_STATE_STARTING:
        if (cur == TWLWIFI_MODE_INIT_FAILED) {
            SetState(TWL_WIFI_STATE_FAILED_INIT);
        } else if (cur == TWLWIFI_MODE_SCAN || cur == TWLWIFI_MODE_IDLE) {
            SetState(TWL_WIFI_STATE_SCANNING);
        } else if (sTwl.stateFrames > START_TIMEOUT_FRAMES) {
            SetState(TWL_WIFI_STATE_FAILED_INIT);
        }
        break;
    case TWL_WIFI_STATE_ASSOCIATING:
        if (sTwl.connectPending && shared->req.reqMode == TWLWIFI_MODE_IDLE && cur == TWLWIFI_MODE_IDLE) {
            shared->req.reqMode = TWLWIFI_MODE_CONNECTED;
            FlushRequest();
            sTwl.connectPending = FALSE;
        } else if (!sTwl.connectPending && cur == TWLWIFI_MODE_CONNECTED) {
            if (sTwl.linkMode) {
                SetState(TWL_WIFI_STATE_CONNECTED);
            } else {
                SetState(TWL_WIFI_STATE_DHCP);
                StartDhcp();
            }
        } else if (!sTwl.connectPending && cur == TWLWIFI_MODE_CANNOT_CONNECT) {
            sTwl.disconnectReason = shared->status.stats[TWLWIFI_STAT_DISCONNECT_REASON];
            shared->req.reqMode = TWLWIFI_MODE_IDLE;
            FlushRequest();
            SetState(TWL_WIFI_STATE_FAILED_ASSOC);
        } else if (sTwl.stateFrames > CONNECT_TIMEOUT_FRAMES) {
            sTwl.disconnectReason = shared->status.stats[TWLWIFI_STAT_DISCONNECT_REASON];
            sTwl.connectPending = FALSE;
            shared->req.reqMode = TWLWIFI_MODE_IDLE;
            FlushRequest();
            SetState(TWL_WIFI_STATE_FAILED_ASSOC);
        }
        break;
    case TWL_WIFI_STATE_DHCP:
    case TWL_WIFI_STATE_CONNECTED:
        if (cur != TWLWIFI_MODE_CONNECTED) {
            sTwl.disconnectReason = shared->status.stats[TWLWIFI_STAT_DISCONNECT_REASON];
            sTwl.dhcpStage = DHCP_STAGE_NONE;
            shared->req.reqMode = TWLWIFI_MODE_IDLE;
            FlushRequest();
            SetState(TWL_WIFI_STATE_FAILED_ASSOC);
        }
        break;
    default:
        break;
    }

    if (!sTwl.linkMode) {
        ProcessRx();
    }

    if (sTwl.state == TWL_WIFI_STATE_DHCP) {
        UpdateDhcp();
    }
}

typedef struct HmacState {
    DGTHash2Context inner;
    DGTHash2Context outer;
} HmacState;

static void Hmac_Init(HmacState *state, const u8 *key, u32 keyLen)
{
    u8 pad[64];

    MI_CpuFill8(pad, 0x36, sizeof(pad));

    for (u32 i = 0; i < keyLen; i++) {
        pad[i] ^= key[i];
    }

    DGT_Hash2Reset(&state->inner);
    DGT_Hash2SetSource(&state->inner, (u8 *)pad, sizeof(pad));

    MI_CpuFill8(pad, 0x5C, sizeof(pad));

    for (u32 i = 0; i < keyLen; i++) {
        pad[i] ^= key[i];
    }

    DGT_Hash2Reset(&state->outer);
    DGT_Hash2SetSource(&state->outer, (u8 *)pad, sizeof(pad));
}

static void Hmac_Calc(const HmacState *state, const u8 *msg, u32 msgLen, u8 *out)
{
    DGTHash2Context ctx = state->inner;
    u8 inner[20];

    DGT_Hash2SetSource(&ctx, (u8 *)msg, msgLen);
    DGT_Hash2GetDigest(&ctx, inner);

    ctx = state->outer;
    DGT_Hash2SetSource(&ctx, (u8 *)inner, sizeof(inner));
    DGT_Hash2GetDigest(&ctx, out);
}

void TwlWifi_CalcPmk(const u8 *pass, u32 passLen, const u8 *ssid, u32 ssidLen, u8 *pmk)
{
    HmacState state;
    u8 msg[TWL_WIFI_SSID_MAX + 4];
    u8 u[20];
    u8 t[20];

    if (passLen > 64) {
        passLen = 64;
    }

    if (ssidLen > TWL_WIFI_SSID_MAX) {
        ssidLen = TWL_WIFI_SSID_MAX;
    }

    Hmac_Init(&state, pass, passLen);

    for (u32 block = 1; block <= 2; block++) {
        MI_CpuCopy8(ssid, msg, ssidLen);
        msg[ssidLen] = 0;
        msg[ssidLen + 1] = 0;
        msg[ssidLen + 2] = 0;
        msg[ssidLen + 3] = (u8)block;

        Hmac_Calc(&state, msg, ssidLen + 4, u);
        MI_CpuCopy8(u, t, sizeof(t));

        for (int i = 1; i < 4096; i++) {
            Hmac_Calc(&state, u, sizeof(u), u);

            for (int k = 0; k < 20; k++) {
                t[k] ^= u[k];
            }
        }

        MI_CpuCopy8(t, pmk + (block - 1) * 20, block == 1 ? 20 : 12);
    }
}

static u16 Settings_Checksum(const TwlWifiSettings *settings)
{
    const u8 *p = (const u8 *)settings;
    u32 a = 1, b = 0;

    for (u32 i = 0; i < offsetof(TwlWifiSettings, crc); i++) {
        a = (a + p[i]) % 251;
        b = (b + a) % 251;
    }

    return (u16)((b << 8) | a);
}

static BOOL Settings_IsValid(const TwlWifiSettings *settings)
{
    return settings->magic == SETTINGS_MAGIC && settings->crc == Settings_Checksum(settings) && settings->ssidLen <= TWL_WIFI_SSID_MAX;
}

BOOL TwlWifiSettings_Load(TwlWifiSettings *settings)
{
    TwlWifiSettings a, b;
    BOOL aValid, bValid;

    SaveData_CardLoad(SETTINGS_PRIMARY_ADDR, &a, sizeof(a));
    SaveData_CardLoad(SETTINGS_SECONDARY_ADDR, &b, sizeof(b));

    aValid = Settings_IsValid(&a);
    bValid = Settings_IsValid(&b);

    if (aValid && (!bValid || (s32)(a.counter - b.counter) >= 0)) {
        *settings = a;
    } else if (bValid) {
        *settings = b;
    } else {
        MI_CpuClear8(settings, sizeof(*settings));
        return FALSE;
    }

    return settings->valid != 0;
}

BOOL TwlWifiSettings_Save(TwlWifiSettings *settings)
{
    TwlWifiSettings a, b;
    BOOL aValid, bValid;
    u32 addr;

    SaveData_CardLoad(SETTINGS_PRIMARY_ADDR, &a, sizeof(a));
    SaveData_CardLoad(SETTINGS_SECONDARY_ADDR, &b, sizeof(b));

    aValid = Settings_IsValid(&a);
    bValid = Settings_IsValid(&b);

    if (aValid && (!bValid || (s32)(a.counter - b.counter) >= 0)) {
        settings->counter = a.counter + 1;
        addr = SETTINGS_SECONDARY_ADDR;
    } else if (bValid) {
        settings->counter = b.counter + 1;
        addr = SETTINGS_PRIMARY_ADDR;
    } else {
        settings->counter = 1;
        addr = SETTINGS_PRIMARY_ADDR;
    }

    settings->magic = SETTINGS_MAGIC;
    settings->reserved = 0;
    settings->crc = Settings_Checksum(settings);

    return SaveData_CardSave(addr, settings, sizeof(*settings));
}

void TwlWifi_SetLinkMode(TwlWifiRxHandler handler)
{
    OSIntrMode e = OS_DisableInterrupts();

    sTwl.linkMode = TRUE;
    sTwl.rxHandler = handler;
    OS_RestoreInterrupts(e);
}

void TwlWifi_PollRx(void)
{
    if (sTwl.shared == NULL || !sTwl.linkMode) {
        return;
    }

    DC_InvalidateRange(&sTwl.shared->status, 32);
    ProcessRx();
}

BOOL TwlWifi_IsLinkUp(void)
{
    if (sTwl.shared == NULL) {
        return FALSE;
    }

    DC_InvalidateRange(&sTwl.shared->status, 32);
    return sTwl.state == TWL_WIFI_STATE_CONNECTED && sTwl.shared->status.curMode == TWLWIFI_MODE_CONNECTED;
}

const TwlWifiAp *TwlWifi_GetTargetAp(void)
{
    if (sTwl.shared == NULL) {
        return NULL;
    }

    return &sTwl.shared->req.ap;
}

enum TwlWifiServer TwlWifiSettings_LoadServer(void)
{
    TwlWifiSettings settings;

    TwlWifiSettings_Load(&settings);

    if (settings.server >= TWL_WIFI_SERVER_COUNT) {
        return TWL_WIFI_SERVER_PKMN_CLASSIC;
    }

    return (enum TwlWifiServer)settings.server;
}

const TwlWifiStatus *TwlWifi_GetStatus(void)
{
    if (sTwl.shared == NULL) {
        return NULL;
    }

    return &sTwl.shared->status;
}
