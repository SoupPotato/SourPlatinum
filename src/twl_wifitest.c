#include <nitro.h>

#include "sourplatinum_config.h"
#include "twlwifi_shared.h"

#if SP_DEBUG_TWL_WIFI_TEST

#define REG16(a) (*(vu16 *)(a))
#define REG32(a) (*(vu32 *)(a))
#define REG8(a)  (*(vu8 *)(a))

#define FRAMEBUFFER ((vu16 *)0x06800000)
#define SCALE       2
#define ROW_HEIGHT  12
#if SP_DEBUG_TWL_WIFI_TEST == 3 || SP_DEBUG_TWL_WIFI_TEST == 4
#include "twl_wifitest_cred.h"
#define TEST_FRAMES (60 * 75)
#else
#define TEST_FRAMES (60 * 40)
#endif

static u32 sDhcpOffers;
static u32 sDhcpIp;

static TwlWifiShared sTestShared ATTRIBUTE_ALIGN(32);

static const u16 sGlyphs[16] = {
    0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249,
    0x7BEF, 0x7BCF, 0x7BED, 0x6BAE, 0x7927, 0x6B6E, 0x79E7, 0x79E4
};

static void DrawGlyph(int x, int y, int digit, u16 color)
{
    u16 bits = sGlyphs[digit & 15];

    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            u16 c = (bits & (1 << (14 - (row * 3 + col)))) ? color : 0;

            for (int dy = 0; dy < SCALE; dy++) {
                for (int dx = 0; dx < SCALE; dx++) {
                    FRAMEBUFFER[(y + row * SCALE + dy) * 256 + x + col * SCALE + dx] = c;
                }
            }
        }
    }
}

static void DrawHex(int x, int y, u32 value, u16 color)
{
    for (int i = 0; i < 8; i++) {
        DrawGlyph(x + i * 4 * SCALE, y, (value >> (28 - i * 4)) & 15, color);
    }
}

static void DrawRow(int row, u32 a, u32 b, u16 color)
{
    DrawHex(4, 2 + row * ROW_HEIGHT, a, color);
    DrawHex(132, 2 + row * ROW_HEIGHT, b, color);
}

static void WaitFrame(void)
{
    while (REG16(0x04000006) != 192) {
    }

    while (REG16(0x04000006) == 192) {
    }
}

static u32 ApWord0(const TwlWifiAp *ap)
{
    return ((u32)ap->bssid[2] << 24) | ((u32)ap->bssid[3] << 16) | ((u32)ap->bssid[4] << 8) | ap->bssid[5];
}

static u32 ApWord1(const TwlWifiAp *ap)
{
    return ((u32)ap->channel << 24) | ((u32)(u8)ap->rssi << 16) | ((u32)ap->security << 12) | ((u32)ap->pairCrypt << 8) | ap->ssidLen;
}

static void Draw(const TwlWifiStatus *st)
{
    int row = 0;

    DrawRow(row++, st->curMode, st->stats[TWLWIFI_STAT_INIT_STEP], 0x7FE0);
    DrawRow(row++, st->stats[TWLWIFI_STAT_LOOPS], st->stats[TWLWIFI_STAT_FW_VERSION], 0x7FFF);
    DrawRow(row++, ((u32)st->macAddr[0] << 24) | ((u32)st->macAddr[1] << 16) | ((u32)st->macAddr[2] << 8) | st->macAddr[3], ((u32)st->macAddr[4] << 24) | ((u32)st->macAddr[5] << 16) | st->apCount, 0x7FFF);
    DrawRow(row++, st->stats[TWLWIFI_STAT_LAST_WMI_ERROR], st->stats[TWLWIFI_STAT_DISCONNECT_REASON], 0x7FFF);
    DrawRow(row++, st->stats[TWLWIFI_STAT_DBG_IRQ], st->stats[TWLWIFI_STAT_DBG_PKT], 0x7C1F);
    DrawRow(row++, st->stats[TWLWIFI_STAT_DBG_CMD], 0, 0x7C1F);

    for (int i = 0; i < 8; i += 2) {
        DrawRow(row++, st->dbg[i], st->dbg[i + 1], 0x03E0);
    }

    DrawRow(row++, sDhcpOffers, sDhcpIp, 0x7FE0);

    for (int i = 0; i < 6; i++) {
        const TwlWifiAp *ap = &st->aps[i];

        if (ap->active) {
            DrawRow(row, ApWord0(ap), ApWord1(ap), 0x03FF);
        } else {
            DrawRow(row, 0, 0, 0x2108);
        }

        row++;
    }
}

static void TxPush(TwlWifiShared *shared, const u8 *frame, u32 len)
{
    u8 *data = shared->req.txData;
    u32 need = 4 + ((len + 3) & ~3);
    u32 w = shared->req.txWrite;
    u32 r;

    DC_InvalidateRange(&shared->status, 32);
    r = shared->status.txRead;

    if (w >= r) {
        if (w + need + 4 > TWLWIFI_TX_SIZE) {
            if (need >= r) {
                return;
            }

            *(u32 *)(data + w) = TWLWIFI_WRAP;
            DC_FlushRange(data + w, 4);
            w = 0;
        }
    } else if (w + need >= r) {
        return;
    }

    *(u32 *)(data + w) = len;
    MI_CpuCopy8(frame, data + w + 4, len);
    DC_FlushRange(data + w, need);
    DC_WaitWriteBufferEmpty();
    shared->req.txWrite = w + need;
    DC_FlushRange(&shared->req, 192);
    DC_WaitWriteBufferEmpty();
}

#if SP_DEBUG_TWL_WIFI_TEST == 3 || SP_DEBUG_TWL_WIFI_TEST == 4
static BOOL SsidEqual(const u8 *a, const u8 *b, u32 len)
{
    u32 i;

    for (i = 0; i < len; i++) {
        if (a[i] != b[i]) {
            return FALSE;
        }
    }

    return TRUE;
}
#endif

static void RxScan(TwlWifiShared *shared)
{
    u32 r = shared->req.rxRead;
    u32 w = shared->status.rxWrite;
    u8 *data = shared->status.rxData;

    DC_InvalidateRange(data, TWLWIFI_RX_SIZE);

    while (r != w) {
        u32 len = *(u32 *)(data + r);
        u8 *f;

        if (len == TWLWIFI_WRAP) {
            r = 0;
            continue;
        }

        f = data + r + 4;

        if (len >= 14 + 20 + 8 + 20 && f[12] == 0x08 && f[13] == 0x00 && f[23] == 17 && f[36] == 0 && f[37] == 68) {
            sDhcpOffers++;
            sDhcpIp = ((u32)f[58] << 24) | ((u32)f[59] << 16) | ((u32)f[60] << 8) | f[61];
        }

        r += 4 + ((len + 3) & ~3);

        if (r >= TWLWIFI_RX_SIZE) {
            r = 0;
        }
    }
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

static void SendDhcpDiscover(TwlWifiShared *shared)
{
    static u8 frame[14 + 20 + 8 + 240 + 4];
    u8 *ip = frame + 14;
    u8 *udp = ip + 20;
    u8 *bootp = udp + 8;
    u16 sum;

    MI_CpuClear8(frame, sizeof(frame));
    MI_CpuFill8(frame, 0xFF, 6);
    MI_CpuCopy8(shared->status.macAddr, frame + 6, 6);
    frame[12] = 0x08;
    frame[13] = 0x00;

    ip[0] = 0x45;
    ip[2] = (u8)((20 + 8 + 244) >> 8);
    ip[3] = (u8)(20 + 8 + 244);
    ip[8] = 64;
    ip[9] = 17;
    MI_CpuFill8(ip + 16, 0xFF, 4);
    sum = IpChecksum(ip, 20);
    ip[10] = (u8)(sum >> 8);
    ip[11] = (u8)sum;

    udp[1] = 68;
    udp[3] = 67;
    udp[4] = (u8)((8 + 244) >> 8);
    udp[5] = (u8)(8 + 244);

    bootp[0] = 1;
    bootp[1] = 1;
    bootp[2] = 6;
    bootp[4] = 0x53;
    bootp[5] = 0x50;
    bootp[6] = 0x54;
    bootp[7] = 0x57;
    bootp[10] = 0x80;
    MI_CpuCopy8(shared->status.macAddr, bootp + 28, 6);
    bootp[236] = 99;
    bootp[237] = 130;
    bootp[238] = 83;
    bootp[239] = 99;
    bootp[240] = 53;
    bootp[241] = 1;
    bootp[242] = 1;
    bootp[243] = 255;

    TxPush(shared, frame, sizeof(frame));
}

#if SP_DEBUG_TWL_WIFI_TEST == 4
#include "sound_playback.h"

static u32 sBgFrames;
static BOOL sBgAttached;
static BOOL sBgConnectedSfx;
static BOOL sBgDhcpSfx;

void TwlWifiBg_Update(void)
{
    TwlWifiShared *shared = &sTestShared;
    u32 t;

    sBgFrames++;

    if (!sBgAttached) {
        if (sBgFrames < 600 || !PXI_IsCallbackReady(TWLWIFI_PXI_TAG, PXI_PROC_ARM7)) {
            return;
        }

        MI_CpuClear8(shared, sizeof(TwlWifiShared));
        shared->req.magic = TWLWIFI_MAGIC;
        shared->req.reqMode = TWLWIFI_MODE_SCAN;
        DC_FlushRange(shared, sizeof(TwlWifiShared));
        DC_WaitWriteBufferEmpty();
        PXI_SendWordByFifo(TWLWIFI_PXI_TAG, ((u32)shared - HW_MAIN_MEM) >> 5, FALSE);
        sBgAttached = TRUE;
        sBgFrames = 0;
        return;
    }

    t = sBgFrames;
    DC_InvalidateRange(&shared->status, sizeof(TwlWifiStatus));

    if (t >= 300 && (t % 30) == 0 && shared->req.reqMode == TWLWIFI_MODE_SCAN) {
        for (int j = 0; j < TWLWIFI_MAX_AP; j++) {
            const TwlWifiAp *cand = &shared->status.aps[j];

            if (cand->active && cand->ssidLen == sCredSsidLen && SsidEqual(cand->ssid, sCredSsid, sCredSsidLen)) {
                shared->req.ap = *cand;
                MI_CpuCopy8(sCredPmk, shared->req.pmk, 32);
                shared->req.hasPmk = 1;
                shared->req.reqMode = TWLWIFI_MODE_IDLE;
                DC_FlushRange(&shared->req, 192);
                DC_WaitWriteBufferEmpty();
                break;
            }
        }
    }

    if (shared->req.reqMode == TWLWIFI_MODE_IDLE && shared->status.curMode == TWLWIFI_MODE_IDLE) {
        shared->req.reqMode = TWLWIFI_MODE_CONNECTED;
        DC_FlushRange(&shared->req, 192);
        DC_WaitWriteBufferEmpty();
    }

    if (shared->status.curMode == TWLWIFI_MODE_CONNECTED) {
        if (!sBgConnectedSfx) {
            sBgConnectedSfx = TRUE;
            Sound_PlayEffect(SEQ_SE_DP_PC_LOGIN_sseq);
        }

        if ((t % 30) == 0) {
            SendDhcpDiscover(shared);
        }
    }

    if (shared->status.rxWrite != shared->req.rxRead) {
        RxScan(shared);
        shared->req.rxRead = shared->status.rxWrite;
        DC_FlushRange(&shared->req, 192);
        DC_WaitWriteBufferEmpty();
    }

    if (sDhcpOffers > 0 && !sBgDhcpSfx) {
        sBgDhcpSfx = TRUE;
        Sound_PlayEffect(SEQ_SE_DP_DECIDE_sseq);
    }
}
#endif

void TwlWifiTest_Run(void)
{
    TwlWifiShared *shared = &sTestShared;
    int i;

    REG32(0x04000304) |= 0x8003;
    REG8(0x04000240) = 0x80;
    REG32(0x04000000) = 0x00020000;

    for (i = 0; i < 256 * 192; i++) {
        FRAMEBUFFER[i] = 0;
    }

#if SP_DEBUG_TWL_WIFI_TEST == 9
    for (i = 0; i < TEST_FRAMES; i++) {
        WaitFrame();
    }

    REG32(0x04000000) = 0;
    REG8(0x04000240) = 0;
    return;
#endif

    for (i = 0; i < 120 && !PXI_IsCallbackReady(TWLWIFI_PXI_TAG, PXI_PROC_ARM7); i++) {
        WaitFrame();
    }

    if (!PXI_IsCallbackReady(TWLWIFI_PXI_TAG, PXI_PROC_ARM7)) {
        static const u32 sDumpAddrs[] = {
            0x0C7E0000, 0x0C7E0004, 0x0C7E0100, 0x0C7E1000, 0x0C7E2000, 0x0C7E2E00,
            0x0C7E3000, 0x0C7E3B00, 0x0C7E4000, 0x0C7E6000, 0x0C7D8000, 0x0C7DA000,
            0x0C7C0000, 0x0C7FC000
        };
        u32 values[NELEMS(sDumpAddrs)];
        OSIntrMode intr;

        DrawRow(0, 0xDEAD0000, REG32(0x04004008), 0x001F);

        for (i = 0; i < 600; i++) {
            WaitFrame();

            if ((i % 30) == 0) {
                intr = OS_DisableInterrupts();
                OS_DisableProtectionUnit();

                for (int j = 0; j < NELEMS(sDumpAddrs); j++) {
                    values[j] = REG32(sDumpAddrs[j]);
                }

                OS_EnableProtectionUnit();
                OS_RestoreInterrupts(intr);

                for (int j = 0; j < NELEMS(sDumpAddrs); j++) {
                    DrawRow(j + 1, sDumpAddrs[j], values[j], 0x7FFF);
                }
            }
        }

        for (i = 0; i < 180; i++) {
            WaitFrame();
        }
    } else {
        MI_CpuClear8(shared, sizeof(TwlWifiShared));
        shared->req.magic = TWLWIFI_MAGIC;
        shared->req.reqMode = TWLWIFI_MODE_SCAN;
        DC_FlushRange(shared, sizeof(TwlWifiShared));
        DC_WaitWriteBufferEmpty();

        PXI_SendWordByFifo(TWLWIFI_PXI_TAG, ((u32)shared - HW_MAIN_MEM) >> 5, FALSE);

        for (i = 0; i < TEST_FRAMES; i++) {
            WaitFrame();
            DC_InvalidateRange(&shared->status, sizeof(TwlWifiStatus));
            Draw(&shared->status);

#if SP_DEBUG_TWL_WIFI_TEST >= 2
            if (i >= 600 && (i % 60) == 0 && shared->req.reqMode == TWLWIFI_MODE_SCAN) {
                for (int j = 0; j < TWLWIFI_MAX_AP; j++) {
#if SP_DEBUG_TWL_WIFI_TEST == 3
                    const TwlWifiAp *cand = &shared->status.aps[j];

                    if (cand->active && cand->ssidLen == sCredSsidLen && SsidEqual(cand->ssid, sCredSsid, sCredSsidLen)) {
                        shared->req.ap = *cand;
                        MI_CpuCopy8(sCredPmk, shared->req.pmk, 32);
                        shared->req.hasPmk = 1;
#else
                    if (shared->status.aps[j].active && shared->status.aps[j].security == TWLWIFI_SEC_OPEN) {
                        shared->req.ap = shared->status.aps[j];
#endif
                        shared->req.reqMode = TWLWIFI_MODE_IDLE;
                        DC_FlushRange(&shared->req, 192);
                        DC_WaitWriteBufferEmpty();
                        break;
                    }
                }
            }

            if (shared->status.curMode == TWLWIFI_MODE_CONNECTED && (i % 60) == 0) {
                SendDhcpDiscover(shared);
            }

            if (shared->status.rxWrite != shared->req.rxRead) {
                RxScan(shared);
                shared->req.rxRead = shared->status.rxWrite;
                DC_FlushRange(&shared->req, 192);
                DC_WaitWriteBufferEmpty();
            }

            if (shared->req.reqMode == TWLWIFI_MODE_IDLE && shared->status.curMode == TWLWIFI_MODE_IDLE) {
                shared->req.reqMode = TWLWIFI_MODE_CONNECTED;
                DC_FlushRange(&shared->req, 192);
                DC_WaitWriteBufferEmpty();
            }
#endif
        }

        shared->req.reqMode = TWLWIFI_MODE_OFF;
        DC_FlushRange(&shared->req, 32);
        DC_WaitWriteBufferEmpty();

        for (i = 0; i < 120; i++) {
            WaitFrame();
            DC_InvalidateRange(&shared->status, 32);

            if (shared->status.curMode == TWLWIFI_MODE_OFF) {
                break;
            }
        }

        PXI_SendWordByFifo(TWLWIFI_PXI_TAG, 0, FALSE);

        for (i = 0; i < 4; i++) {
            WaitFrame();
        }
    }

    REG32(0x04000000) = 0;
    REG8(0x04000240) = 0;
}

#endif
