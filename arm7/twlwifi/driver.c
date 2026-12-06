#include "twlwifi.h"

#define THREAD_PRIO   13
#define STACK_SIZE    2048
#define AP_MAX_AGE    64
#define INIT_TIMEOUT  5000
#define CONNECT_TIMEOUT 20000

#define REG_VCOUNT_7  (*(vu16 *)0x04000006)

TwlWifiShared *gTwlWifi;
TwlWifiAp gTwlCurAp;
u8 gTwlPass[64];
u8 gTwlPassLen;
u8 gTwlPmk[32];

static OSThread sThread;
static u64 sStack[STACK_SIZE / sizeof(u64)];
static u32 sAttachedAddr;
static u32 sRandom = 0x2545F491;
static u32 sModeTimer;

void TwlWifi_Sleep(u32 ms)
{
    OS_Sleep(ms);
}

void TwlWifi_AddEntropy(u32 value)
{
    sRandom = (sRandom ^ value) * 1664525 + 1013904223;
}

u8 TwlWifi_Random(void)
{
    TwlWifi_AddEntropy((u32)OS_GetTick() ^ REG_VCOUNT_7);
    return (u8)(sRandom >> 24);
}

void TwlWifi_ApListClear(void)
{
    TwlWifiStatus *st = &gTwlWifi->status;

    MI_CpuClear8(st->aps, sizeof(st->aps));
    st->apCount = 0;
    st->scanGeneration++;
}

static BOOL SameBssid(const u8 *a, const u8 *b)
{
    int i;

    for (i = 0; i < 6; i++) {
        if (a[i] != b[i]) {
            return FALSE;
        }
    }

    return TRUE;
}

void TwlWifi_ApListAdd(const TwlWifiAp *ap)
{
    TwlWifiStatus *st = &gTwlWifi->status;
    int slot = -1;
    int oldest = 0;
    int i;

    for (i = 0; i < TWLWIFI_MAX_AP; i++) {
        if (st->aps[i].active && SameBssid(st->aps[i].bssid, ap->bssid)) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        for (i = 0; i < TWLWIFI_MAX_AP; i++) {
            if (!st->aps[i].active) {
                slot = i;
                break;
            }

            if (st->aps[i].age > st->aps[oldest].age) {
                oldest = i;
            }
        }
    }

    if (slot < 0) {
        slot = oldest;
    }

    st->aps[slot] = *ap;
    st->aps[slot].active = TRUE;
    st->aps[slot].age = 0;

    st->apCount = 0;

    for (i = 0; i < TWLWIFI_MAX_AP; i++) {
        if (st->aps[i].active) {
            st->apCount++;
        }
    }

    st->scanGeneration++;
}

void TwlWifi_ApListTick(void)
{
    TwlWifiStatus *st = &gTwlWifi->status;
    int i;

    for (i = 0; i < TWLWIFI_MAX_AP; i++) {
        if (st->aps[i].active && ++st->aps[i].age > AP_MAX_AGE) {
            st->aps[i].active = FALSE;
            st->apCount--;
            st->scanGeneration++;
        }
    }
}

int TwlWifi_RxPush(const u8 *dst, const u8 *src, const u8 *type, const u8 *payload, u32 payloadLen)
{
    TwlWifiStatus *st = &gTwlWifi->status;
    u8 *data = st->rxData;
    u32 frameLen = 14 + payloadLen;
    u32 need = 4 + ((frameLen + 3) & ~3);
    u32 w = st->rxWrite;
    u32 r = gTwlWifi->req.rxRead;

    if (r >= TWLWIFI_RX_SIZE || (r & 3) != 0 || payloadLen > 1500) {
        return -1;
    }

    if (w >= r) {
        if (w + need + 4 > TWLWIFI_RX_SIZE) {
            if (need >= r) {
                return -1;
            }

            *(u32 *)(data + w) = TWLWIFI_WRAP;
            w = 0;
        }
    } else if (w + need >= r) {
        return -1;
    }

    *(u32 *)(data + w) = frameLen;
    MI_CpuCopy8(dst, data + w + 4, 6);
    MI_CpuCopy8(src, data + w + 10, 6);
    data[w + 16] = type[0];
    data[w + 17] = type[1];
    MI_CpuCopy8(payload, data + w + 18, payloadLen);

    st->rxWrite = w + need;

    return 0;
}

static void TxFlush(BOOL send)
{
    TwlWifiStatus *st = &gTwlWifi->status;
    const u8 *data = gTwlWifi->req.txData;
    u32 r = st->txRead;
    u32 w = gTwlWifi->req.txWrite;
    int count = 0;

    while (r != w && count < 8) {
        u32 len;

        if (r > TWLWIFI_TX_SIZE - 4 || w >= TWLWIFI_TX_SIZE) {
            r = w;
            break;
        }

        len = *(const u32 *)(data + r);

        if (len == TWLWIFI_WRAP) {
            r = 0;
            continue;
        }

        if (len > 1514 || r + 4 + len > TWLWIFI_TX_SIZE) {
            r = w;
            break;
        }

        if (send) {
            TwlWmi_SendFrame(data + r + 4, len);
            st->stats[TWLWIFI_STAT_TX_PACKETS]++;
        }

        r += 4 + ((len + 3) & ~3);
        count++;
    }

    st->txRead = r;
}

static void LoadRequest(void)
{
    TwlWifiRequest *rq = &gTwlWifi->req;

    gTwlCurAp = rq->ap;
    gTwlPassLen = rq->passLen > 64 ? 64 : rq->passLen;
    MI_CpuCopy8(rq->pass, gTwlPass, sizeof(gTwlPass));

    if (gTwlCurAp.ssidLen > 32) {
        gTwlCurAp.ssidLen = 32;
    }

    if (gTwlCurAp.security >= TWLWIFI_SEC_WPA) {
        if (rq->hasPmk) {
            MI_CpuCopy8(rq->pmk, gTwlPmk, 32);
        } else {
            TwlCrypto_CalcPmk(gTwlCurAp.ssid, gTwlCurAp.ssidLen, gTwlPass, gTwlPassLen, gTwlPmk);
        }

        MI_CpuCopy8(gTwlPmk, gTwlWifi->status.pmk, 32);
    }
}

static void SetMode(u8 mode)
{
    gTwlWifi->status.curMode = mode;
    sModeTimer = 0;
}

static void Update(void)
{
    TwlWifiStatus *st = &gTwlWifi->status;
    u8 req = gTwlWifi->req.reqMode;

    sModeTimer++;

    switch (st->curMode) {
    case TWLWIFI_MODE_OFF:
        if (req != TWLWIFI_MODE_OFF) {
            SetMode(TWLWIFI_MODE_INIT);

            if (TwlCard_Init() != 0) {
                SetMode(TWLWIFI_MODE_INIT_FAILED);
            }
        }

        break;
    case TWLWIFI_MODE_INIT:
        if (TwlCard_IsInitialized()) {
            SetMode(TWLWIFI_MODE_IDLE);
        } else if (sModeTimer > INIT_TIMEOUT) {
            SetMode(TWLWIFI_MODE_INIT_FAILED);
        }

        break;
    case TWLWIFI_MODE_INIT_FAILED:
        if (req == TWLWIFI_MODE_OFF) {
            TwlCard_Deinit();
            SetMode(TWLWIFI_MODE_OFF);
        }

        break;
    case TWLWIFI_MODE_IDLE:
        if (req == TWLWIFI_MODE_OFF) {
            TwlCard_Deinit();
            SetMode(TWLWIFI_MODE_OFF);
        } else if (req == TWLWIFI_MODE_SCAN) {
            TwlWifi_ApListClear();
            TwlWmi_ScanStart();
            SetMode(TWLWIFI_MODE_SCAN);
        } else if (req == TWLWIFI_MODE_CONNECTED) {
            LoadRequest();
            TwlWmi_Connect();
            SetMode(TWLWIFI_MODE_CONNECTING);
        }

        break;
    case TWLWIFI_MODE_SCAN:
        if (req != TWLWIFI_MODE_SCAN) {
            SetMode(TWLWIFI_MODE_IDLE);
        } else {
            TwlWmi_ScanTick();
        }

        break;
    case TWLWIFI_MODE_CONNECTING:
        if (TwlWmi_IsConnected()) {
            SetMode(TWLWIFI_MODE_CONNECTED);
        } else if (!TwlWmi_IsConnecting() || sModeTimer > CONNECT_TIMEOUT) {
            TwlWmi_Disconnect();
            SetMode(TWLWIFI_MODE_CANNOT_CONNECT);
        } else if (req != TWLWIFI_MODE_CONNECTED) {
            TwlWmi_Disconnect();
            SetMode(TWLWIFI_MODE_DISCONNECTING);
        }

        break;
    case TWLWIFI_MODE_CONNECTED:
        if (req != TWLWIFI_MODE_CONNECTED) {
            TwlWmi_Disconnect();
            SetMode(TWLWIFI_MODE_DISCONNECTING);
        } else if (!TwlWmi_IsConnected()) {
            TwlWmi_Disconnect();
            SetMode(TWLWIFI_MODE_CANNOT_CONNECT);
        }

        break;
    case TWLWIFI_MODE_DISCONNECTING:
        if (!TwlWmi_IsConnected() || sModeTimer > 2000) {
            SetMode(TWLWIFI_MODE_IDLE);
        }

        break;
    case TWLWIFI_MODE_CANNOT_CONNECT:
        if (req != TWLWIFI_MODE_CONNECTED) {
            SetMode(TWLWIFI_MODE_IDLE);
        }

        break;
    }

    if (st->curMode != TWLWIFI_MODE_OFF && st->curMode != TWLWIFI_MODE_INIT_FAILED) {
        TwlCard_Poll();
    }

    TxFlush(st->curMode == TWLWIFI_MODE_CONNECTED);
}

static void Attach(u32 data)
{
    sAttachedAddr = data;

    if (data == 0) {
        gTwlWifi = NULL;
        return;
    }

    gTwlWifi = (TwlWifiShared *)(HW_MAIN_MEM + (data << 5));
    MI_CpuClear8(&gTwlWifi->status, sizeof(TwlWifiStatus));
    gTwlWifi->status.sysBase = gTwlSysBase;
    gTwlWifi->status.sysHeader = gTwlSysHeader;
    gTwlWifi->status.sysRead = gTwlSysRead;
    MI_CpuCopy8(gTwlSysAps, gTwlWifi->status.sysAps, sizeof(gTwlSysAps));
    gTwlWifi->status.curMode = TWLWIFI_MODE_OFF;
    sModeTimer = 0;
}

static void ThreadMain(void *arg)
{
    (void)arg;

    while (TRUE) {
        if (gTwlPendingAddr != sAttachedAddr) {
            if (gTwlWifi != NULL && gTwlWifi->status.curMode != TWLWIFI_MODE_OFF) {
                TwlCard_Deinit();
            }

            Attach(gTwlPendingAddr);
        }

        if (gTwlWifi == NULL || gTwlWifi->req.magic != TWLWIFI_MAGIC) {
            OS_Sleep(16);
            continue;
        }

        Update();
        gTwlWifi->status.stats[TWLWIFI_STAT_LOOPS]++;
        OS_Sleep(gTwlWifi->status.curMode == TWLWIFI_MODE_OFF ? 16 : 1);
    }
}

void TwlWifi_Start(void)
{
    OS_CreateThread(&sThread, ThreadMain, NULL, sStack + STACK_SIZE / sizeof(u64), STACK_SIZE, THREAD_PRIO);
    OS_WakeupThreadDirect(&sThread);
}
