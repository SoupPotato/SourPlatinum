#include "twlwifi.h"

#define HTC_MSG_READY          1
#define HTC_MSG_CONN_SVC       2
#define HTC_MSG_SETUP_COMPLETE 4

#define WMI_CONNECT_CMD                     0x0001
#define WMI_DISCONNECT_CMD                  0x0003
#define WMI_SYNCHRONIZE_CMD                 0x0004
#define WMI_CREATE_PSTREAM_CMD              0x0005
#define WMI_START_SCAN_CMD                  0x0007
#define WMI_SET_SCAN_PARAMS_CMD             0x0008
#define WMI_SET_BSS_FILTER_CMD              0x0009
#define WMI_SET_PROBED_SSID_CMD             0x000A
#define WMI_SET_DISCONNECT_TIMEOUT_CMD      0x000D
#define WMI_GET_CHANNEL_LIST_CMD            0x000E
#define WMI_SET_CHANNEL_PARAMS_CMD          0x0011
#define WMI_SET_POWER_MODE_CMD              0x0012
#define WMI_ADD_CIPHER_KEY_CMD              0x0016
#define WMI_TARGET_ERROR_REPORT_BITMASK_CMD 0x0022
#define WMI_WMIX_CMD                        0x002E
#define WMI_SET_KEEPALIVE_CMD               0x003D
#define WMI_SET_WSC_STATUS_CMD              0x0041
#define WMI_SET_HEARTBEAT_TIMEOUT_CMD       0x0047

#define WMI_GET_CHANNEL_LIST_RESP     0x000E
#define WMI_CONNECT_EVENT             0x1002
#define WMI_DISCONNECT_EVENT          0x1003
#define WMI_BSS_INFO_EVENT            0x1004
#define WMI_CMD_ERROR_EVENT           0x1005
#define WMI_REG_DOMAIN_EVENT          0x1006
#define WMI_SCAN_COMPLETE_EVENT       0x100A
#define WMI_TARGET_ERROR_REPORT_EVENT 0x100D
#define WMI_READY_EVENT               0x1001

#define WMIX_DBGLOG_CFG_MODULE_CMD 0x2009

#define CONNECT_CTRL_FLAGS 0x0020

#define IE_SSID   0
#define IE_RSN    48

#define IEEE_CRYPT_TKIP 0x000FAC02
#define IEEE_CRYPT_AES  0x000FAC04
#define IEEE_AUTH_PSK   0x000FAC02

static u8 sNumChannels;
static u8 sCurChannelIdx;
static u16 sChannelFreqs[32];
static u16 sWmiExtra;
static BOOL sReady;
static BOOL sScanning;
static BOOL sConnected;
static BOOL sConnecting;
static BOOL sSentHs2;
static BOOL sSentHs4;
static u8 sApNonce[32];
static u8 sDevNonce[32];
static TwlPtk sPtk;
static TwlGtk sGtk;
static u8 sHtcBuffer[0x80];

static void AddCipherKey(u8 idx, u8 usage, const u8 *key, const u8 *rsc);
static void PostHandshake(const u8 *tk, const TwlGtk *gtk, const u8 *rsc);

void TwlHtc_SendPacket(u16 type, u8 ackType, const void *data, u16 len)
{
    MI_CpuClear8(sHtcBuffer, sizeof(sHtcBuffer));
    TwlPutLE16(sHtcBuffer, type);

    if (len > sizeof(sHtcBuffer) - 2) {
        len = sizeof(sHtcBuffer) - 2;
    }

    if (data != NULL) {
        MI_CpuCopy8(data, sHtcBuffer + 2, len);
    }

    TwlCard_SendMboxPacket(MBOXPKT_HTC, ackType, sHtcBuffer, (u16)(len + 2), 0);
}

void TwlHtc_HandlePacket(u16 cmd, u8 *data, u32 len)
{
    u8 svc[6] = { 0, 1, 0, 0, 0, 0 };
    int i;

    (void)data;
    (void)len;

    if (cmd != HTC_MSG_READY) {
        return;
    }

    gTwlWifi->status.stats[TWLWIFI_STAT_INIT_STEP] = 10;

    for (i = 0; i < 5; i++) {
        svc[0] = (u8)i;
        svc[2] = (u8)(i == 0 ? 0 : 5);
        TwlCard_Dbg(0, (u32)(0x10 + i) << 16);
        TwlHtc_SendPacket(HTC_MSG_CONN_SVC, MBOXPKT_NOACK, svc, sizeof(svc));
        TwlCard_Dbg(0, (u32)(0x20 + i) << 16);
        TwlCard_Dbg(0, ((u32)(0x30 + i) << 16) | TwlCard_ReadPacket());
    }

    TwlCard_Dbg(0, 0x400000);

    TwlHtc_SendPacket(HTC_MSG_SETUP_COMPLETE, MBOXPKT_NOACK, NULL, 0);
    TwlCard_WriteFunc1U32(F1_INT_STATUS_ENABLE, 0x010300D1);
    TwlCard_WriteFunc0(0x4, 0x3);
    TwlCard_Dbg(0, 0x500000);
}

void TwlWmi_SendPacket(u16 type, u8 ackType, const void *data, u16 len)
{
    u8 *out = TwlCard_MboxOutBuffer();

    if (len > TWLWIFI_MBOX_SIZE - 8) {
        len = TWLWIFI_MBOX_SIZE - 8;
    }

    out[0] = MBOXPKT_WMI;
    out[1] = ackType;
    TwlPutLE16(out + 2, (u16)(len + 2));
    TwlPutLE16(out + 4, sWmiExtra);
    TwlPutLE16(out + 6, type);

    if (data != NULL) {
        MI_CpuCopy8(data, out + 8, len);
    }

    TwlCard_SendMboxBuffer(len + 8);
}

static void SendU32(u16 type, u32 value)
{
    u8 buf[4];

    TwlPutLE32(buf, value);
    TwlWmi_SendPacket(type, MBOXPKT_REQACK, buf, 4);
}

static void SendU8(u16 type, u8 value)
{
    TwlWmi_SendPacket(type, MBOXPKT_REQACK, &value, 1);
}

void TwlWmi_Init(void)
{
    sReady = FALSE;
    sScanning = FALSE;
    sConnected = FALSE;
    sConnecting = FALSE;
    sSentHs4 = FALSE;
    sWmiExtra = 0;
}

BOOL TwlWmi_IsReady(void)
{
    return sReady;
}

BOOL TwlWmi_IsConnected(void)
{
    if (gTwlCurAp.security >= TWLWIFI_SEC_WPA) {
        return sConnected && sSentHs4;
    }

    return sConnected;
}

BOOL TwlWmi_IsConnecting(void)
{
    if (gTwlCurAp.security >= TWLWIFI_SEC_WPA) {
        return sConnecting || (sConnected && !sSentHs4);
    }

    return sConnecting;
}

static int ChannelFromMhz(u32 mhz)
{
    if (mhz == 2484) {
        return 14;
    }

    return 1 + (int)(mhz - 2412) / 5;
}

static u16 MhzFromChannel(int channel)
{
    if (channel == 14) {
        return 2484;
    }

    return (u16)(2412 + (channel - 1) * 5);
}

static u8 CryptFromIeee(u32 ieee)
{
    if (ieee == IEEE_CRYPT_TKIP) {
        return TWLWIFI_CRYPT_TKIP;
    }

    if (ieee == IEEE_CRYPT_AES) {
        return TWLWIFI_CRYPT_AES;
    }

    return TWLWIFI_CRYPT_NONE;
}

static void HandleBssInfo(const u8 *data, u32 len)
{
    TwlWifiAp ap;
    const u8 *ie;
    s32 left;

    if (len <= 16 + 12) {
        return;
    }

    if (data[3] < 0x10) {
        return;
    }

    MI_CpuClear8(&ap, sizeof(ap));
    MI_CpuCopy8(data + 6, ap.bssid, 6);
    ap.channel = (u8)ChannelFromMhz(TwlGetLE16(data));
    ap.rssi = (s16)TwlGetLE16(data + 4);
    ap.security = (TwlGetLE16(data + 16 + 10) & 0x10) ? TWLWIFI_SEC_WEP : TWLWIFI_SEC_OPEN;
    ap.groupCrypt = TWLWIFI_CRYPT_NONE;
    ap.pairCrypt = TWLWIFI_CRYPT_NONE;

    ie = data + 16 + 12;
    left = (s32)len - 16 - 12;

    while (left >= 2) {
        u8 id = ie[0];
        u8 ieLen = ie[1];
        const u8 *p = ie + 2;

        left -= 2;

        if (ieLen > left) {
            break;
        }

        if (id == IE_SSID && ieLen > 0 && p[0] != 0) {
            ap.ssidLen = (u8)(ieLen > 32 ? 32 : ieLen);
            MI_CpuCopy8(p, ap.ssid, ap.ssidLen);
        } else if (id == IE_RSN && ieLen >= 8 && TwlGetLE16(p) == 1) {
            u32 idx = 6;
            u32 count, i;

            ap.security = TWLWIFI_SEC_WPA2;
            ap.groupCrypt = CryptFromIeee(TwlGetBE32(p + 2));

            count = TwlGetLE16(p + idx);
            idx += 2;

            for (i = 0; i < count && i < 4 && idx + 4 * i + 4 <= ieLen; i++) {
                ap.pairCrypt = CryptFromIeee(TwlGetBE32(p + idx + 4 * i));

                if (ap.pairCrypt == TWLWIFI_CRYPT_AES) {
                    break;
                }
            }

            if (ap.pairCrypt == TWLWIFI_CRYPT_TKIP) {
                ap.security = TWLWIFI_SEC_WPA;
            }
        }

        ie += 2 + ieLen;
        left -= ieLen;
    }

    TwlWifi_ApListAdd(&ap);
}

static void SetScanParams(u8 flags, u16 maxAct, u16 pas, u16 minAct)
{
    u8 p[20];

    MI_CpuClear8(p, sizeof(p));
    TwlPutLE16(p, 0xFFFF);
    TwlPutLE16(p + 2, 0xFFFF);
    TwlPutLE16(p + 4, 0xFFFF);
    TwlPutLE16(p + 6, maxAct);
    TwlPutLE16(p + 8, pas);
    p[10] = 3;
    p[11] = flags;
    TwlPutLE16(p + 12, minAct);
    TwlWmi_SendPacket(WMI_SET_SCAN_PARAMS_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

static void SetBssFilter(u8 filter)
{
    u8 p[8];

    MI_CpuClear8(p, sizeof(p));
    p[0] = filter;
    TwlWmi_SendPacket(WMI_SET_BSS_FILTER_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

static void SetChannelParams(u16 mhz)
{
    u8 p[6];

    p[0] = 0;
    p[1] = 0;
    p[2] = 3;
    p[3] = 1;
    TwlPutLE16(p + 4, mhz);
    TwlWmi_SendPacket(WMI_SET_CHANNEL_PARAMS_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

static void StartScan(void)
{
    u8 p[20];

    MI_CpuClear8(p, sizeof(p));
    TwlPutLE32(p + 8, 20);
    sScanning = TRUE;
    TwlWmi_SendPacket(WMI_START_SCAN_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

static void DbgOff(void)
{
    u8 p[12];

    TwlPutLE32(p, WMIX_DBGLOG_CFG_MODULE_CMD);
    TwlPutLE32(p + 4, 0xFFFFFFFF);
    TwlPutLE32(p + 8, 0);
    TwlWmi_SendPacket(WMI_WMIX_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

void TwlWmi_HandlePacket(u16 cmd, u8 *data, u32 len)
{
    switch (cmd) {
    case WMI_READY_EVENT:
        MI_CpuCopy8(data, gTwlWifi->status.macAddr, 6);
        gTwlWifi->status.stats[TWLWIFI_STAT_INIT_STEP] = 11;
        break;
    case WMI_REG_DOMAIN_EVENT: {
        u32 addr = TwlCard_ReadInternWord(TwlCard_HostInterestAddr());

        TwlCard_WriteInternWord(addr, 3);
        SetScanParams(0, 20, 50, 0);
        DbgOff();
        sReady = TRUE;
        gTwlWifi->status.stats[TWLWIFI_STAT_INIT_STEP] = 12;
        break;
    }
    case WMI_GET_CHANNEL_LIST_RESP: {
        u8 count = data[1];

        if (count > 32) {
            count = 32;
        }

        MI_CpuCopy8(data + 2, sChannelFreqs, count * 2);
        sNumChannels = count;
        break;
    }
    case WMI_CMD_ERROR_EVENT:
        gTwlWifi->status.stats[TWLWIFI_STAT_LAST_WMI_ERROR] = TwlGetLE16(data);
        TwlCard_WriteFunc1U32(F1_HOST_INT_STATUS, TwlCard_ReadFunc1U32(F1_HOST_INT_STATUS));
        SendU32(WMI_TARGET_ERROR_REPORT_BITMASK_CMD, 0x7F);
        break;
    case WMI_SCAN_COMPLETE_EVENT:
        sScanning = FALSE;
        break;
    case WMI_BSS_INFO_EVENT:
        HandleBssInfo(data, len);
        break;
    case WMI_CONNECT_EVENT:
        sConnected = TRUE;
        sConnecting = FALSE;

        if (gTwlCurAp.security <= TWLWIFI_SEC_WEP) {
            PostHandshake(NULL, NULL, NULL);
        }

        break;
    case WMI_DISCONNECT_EVENT:
        gTwlWifi->status.stats[TWLWIFI_STAT_DISCONNECT_REASON] = TwlGetLE16(data) | ((u32)data[8] << 16);
        sConnected = FALSE;
        sConnecting = FALSE;
        break;
    case WMI_TARGET_ERROR_REPORT_EVENT:
        SendU32(WMI_TARGET_ERROR_REPORT_BITMASK_CMD, 0x7F);

        if (TwlGetLE32(data) == 8) {
            TwlWmi_Disconnect();
        }

        break;
    default:
        break;
    }
}

void TwlWmi_ScanStart(void)
{
    u8 p[35];

    sCurChannelIdx = 0;
    SendU32(WMI_TARGET_ERROR_REPORT_BITMASK_CMD, 0x7F);
    SendU32(WMI_SET_HEARTBEAT_TIMEOUT_CMD, 0);
    TwlWmi_SendPacket(WMI_GET_CHANNEL_LIST_CMD, MBOXPKT_REQACK, NULL, 0);
    SetBssFilter(0);

    MI_CpuClear8(p, sizeof(p));
    TwlWmi_SendPacket(WMI_SET_PROBED_SSID_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

void TwlWmi_ScanTick(void)
{
    u16 mhz;

    if (sNumChannels == 0 || sScanning) {
        return;
    }

    TwlWifi_ApListTick();

    mhz = sChannelFreqs[sCurChannelIdx];

    if (++sCurChannelIdx >= sNumChannels) {
        sCurChannelIdx = 0;
    }

    if (mhz == 0) {
        return;
    }

    SetChannelParams(mhz);
    SetScanParams(1, 20, 50, 0);
    SetBssFilter(1);
    StartScan();
}

static void CreatePstream(void)
{
    static const u32 words[13] = { 20, 20, 9999999, 0xFFFFFFFF, 0, 83200, 83200, 83200, 0, 0, 6000000, 8192, 0 };
    u8 p[63];
    int i;

    for (i = 0; i < 13; i++) {
        TwlPutLE32(p + i * 4, words[i]);
    }

    TwlPutLE16(p + 52, 0x80D0);
    TwlPutLE16(p + 54, 0x00D0);
    p[56] = 0;
    p[57] = 2;
    p[58] = 0xFF;
    p[59] = 1;
    p[60] = 0;
    p[61] = 5;
    p[62] = 0;
    TwlWmi_SendPacket(WMI_CREATE_PSTREAM_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

static void ConnectCmd(void)
{
    u8 p[52];

    MI_CpuClear8(p, sizeof(p));
    p[0] = 1;

    if (gTwlCurAp.security == TWLWIFI_SEC_OPEN) {
        p[1] = 1;
        p[2] = 1;
        p[3] = TWLWIFI_CRYPT_NONE;
        p[5] = TWLWIFI_CRYPT_NONE;
    } else if (gTwlCurAp.security == TWLWIFI_SEC_WEP) {
        AddCipherKey(0, 3, gTwlPass, NULL);
        AddCipherKey(1, 1, gTwlPass, NULL);
        AddCipherKey(2, 1, gTwlPass, NULL);
        AddCipherKey(3, 1, gTwlPass, NULL);
        p[1] = 2;
        p[2] = 1;
        p[3] = TWLWIFI_CRYPT_WEP;
        p[5] = TWLWIFI_CRYPT_WEP;
    } else {
        p[1] = 1;
        p[2] = 5;
        p[3] = gTwlCurAp.pairCrypt;
        p[5] = gTwlCurAp.groupCrypt;
    }

    p[7] = gTwlCurAp.ssidLen;
    MI_CpuCopy8(gTwlCurAp.ssid, p + 8, gTwlCurAp.ssidLen);
    TwlPutLE16(p + 40, MhzFromChannel(gTwlCurAp.channel));
    MI_CpuCopy8(gTwlCurAp.bssid, p + 42, 6);
    TwlPutLE32(p + 48, CONNECT_CTRL_FLAGS);
    TwlWmi_SendPacket(WMI_CONNECT_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

void TwlWmi_Connect(void)
{
    if (sConnecting) {
        return;
    }

    sConnecting = TRUE;
    sSentHs2 = FALSE;
    sSentHs4 = FALSE;

    SetBssFilter(4);
    SetScanParams(5, 200, 200, 200);
    SetChannelParams(MhzFromChannel(gTwlCurAp.channel));

    sWmiExtra = 0x2008;
    SendU8(WMI_SYNCHRONIZE_CMD, 0);
    sWmiExtra = 0;

    SendU8(WMI_SET_POWER_MODE_CMD, 2);
    SendU8(WMI_SYNCHRONIZE_CMD, 0);
    CreatePstream();
    SendU8(WMI_SET_WSC_STATUS_CMD, 0);
    SendU8(WMI_SET_DISCONNECT_TIMEOUT_CMD, 5);
    SendU8(WMI_SET_KEEPALIVE_CMD, 0);
    ConnectCmd();
}

void TwlWmi_Disconnect(void)
{
    sConnecting = FALSE;
    TwlWmi_SendPacket(WMI_DISCONNECT_CMD, MBOXPKT_REQACK, NULL, 0);
}

static void AddCipherKey(u8 idx, u8 usage, const u8 *key, const u8 *rsc)
{
    u8 p[45];
    u8 type = (usage == 1) ? gTwlCurAp.groupCrypt : TWLWIFI_CRYPT_AES;
    u8 keyLen = (type == TWLWIFI_CRYPT_TKIP) ? 0x20 : 0x10;

    if (gTwlCurAp.security == TWLWIFI_SEC_WEP) {
        type = TWLWIFI_CRYPT_WEP;
        keyLen = gTwlPassLen;
    }

    MI_CpuClear8(p, sizeof(p));
    p[0] = idx;
    p[1] = type;
    p[2] = usage;
    p[3] = keyLen;

    if (rsc != NULL) {
        MI_CpuCopy8(rsc, p + 4, 8);
    }

    MI_CpuCopy8(key, p + 12, keyLen < 0x10 ? keyLen : 0x10);

    if (keyLen > 0x10) {
        MI_CpuCopy8(key + 0x18, p + 12 + 0x10, 8);
        MI_CpuCopy8(key + 0x10, p + 12 + 0x18, 8);
    }

    p[44] = 3;
    TwlWmi_SendPacket(WMI_ADD_CIPHER_KEY_CMD, MBOXPKT_REQACK, p, sizeof(p));
}

static void SendDataPacket(const u8 *data, u32 len, u16 extra)
{
    TwlCard_SendMboxPacket(MBOXPKT_DATA, MBOXPKT_NOACK, data, (u16)len, extra);
}

static void PostHandshake(const u8 *tk, const TwlGtk *gtk, const u8 *rsc)
{
    u8 dummy[2] = { 0x00, 0x02 };

    SendU8(WMI_SYNCHRONIZE_CMD, 1);
    SendDataPacket(dummy, 2, 0);
    SendDataPacket(dummy, 2, 0);

    if (gTwlCurAp.security >= TWLWIFI_SEC_WPA && tk != NULL) {
        AddCipherKey(0, 0, tk, NULL);
        AddCipherKey(gtk->keyIdx, 1, gtk->key, rsc);
    }

    SendU8(WMI_SYNCHRONIZE_CMD, 1);
}

static void PutBE64(u8 *p, const u8 *src)
{
    MI_CpuCopy8(src, p, 8);
}

static u32 BuildEapolKey(u8 *buf, const u8 *apMac, const u8 *devMac, const u8 *replay, u16 keyInfo, const u8 *nonce, BOOL withRsnIe)
{
    u32 total = withRsnIe ? 145 : 123;
    u16 authLen = (u16)(total - 28);

    MI_CpuClear8(buf, total);
    buf[0] = 0x00;
    buf[1] = 0x1C;
    MI_CpuCopy8(apMac, buf + 2, 6);
    MI_CpuCopy8(devMac, buf + 8, 6);
    TwlPutBE16(buf + 14, (u16)(total - 16));
    buf[16] = 0xAA;
    buf[17] = 0xAA;
    buf[18] = 0x03;
    buf[22] = 0x88;
    buf[23] = 0x8E;
    buf[24] = 1;
    buf[25] = 3;
    TwlPutBE16(buf + 26, authLen);
    buf[28] = 2;
    TwlPutBE16(buf + 29, keyInfo);
    PutBE64(buf + 33, replay);

    if (nonce != NULL) {
        MI_CpuCopy8(nonce, buf + 41, 32);
    }

    if (withRsnIe) {
        static const u8 rsnIe[0x16] = { 0x30, 0x14, 0x01, 0x00, 0x00, 0x0F, 0xAC, 0x04, 0x01, 0x00, 0x00, 0x0F, 0xAC, 0x04, 0x01, 0x00, 0x00, 0x0F, 0xAC, 0x02, 0x00, 0x00 };

        TwlPutBE16(buf + 121, 0x16);
        MI_CpuCopy8(rsnIe, buf + 123, 0x16);

        if (gTwlCurAp.groupCrypt != TWLWIFI_CRYPT_AES) {
            buf[123 + 7] = 0x02;
        }
    }

    TwlCrypto_CalcMic(sPtk.kck, buf + 24, authLen + 4, buf + 105);

    return total;
}

static u8 sEapolBuf[160];

static void HandleAuth(const u8 *auth, u32 len, const u8 *devMac, const u8 *apMac)
{
    u16 keyInfo;
    u16 keyDataLen;
    const u8 *replay;
    u32 total;
    int i;

    if (len < 99) {
        return;
    }

    keyInfo = TwlGetBE16(auth + 5);
    keyDataLen = TwlGetBE16(auth + 97);
    replay = auth + 9;

    if (keyDataLen > len - 99) {
        keyDataLen = (u16)(len - 99);
    }

    if (keyInfo == 0x008A) {
        MI_CpuCopy8(auth + 17, sApNonce, 32);

        for (i = 0; i < 32; i++) {
            sDevNonce[i] = TwlWifi_Random();
        }

        TwlCrypto_CalcPtk(devMac, apMac, sDevNonce, sApNonce, gTwlPmk, &sPtk);
        total = BuildEapolKey(sEapolBuf, apMac, devMac, replay, 0x010A, sDevNonce, TRUE);
        SendDataPacket(sEapolBuf, total, 0);
        sSentHs2 = TRUE;
    } else if (keyInfo == 0x13CA || keyInfo == 0x1382) {
        total = BuildEapolKey(sEapolBuf, apMac, devMac, replay, keyInfo == 0x13CA ? 0x030A : 0x0302, NULL, FALSE);
        SendDataPacket(sEapolBuf, total, 0);

        if (TwlCrypto_DecryptGtk(sPtk.kek, auth + 99, keyDataLen, &sGtk)) {
            PostHandshake(sPtk.tk, &sGtk, auth + 65);
        }

        sSentHs4 = TRUE;
    }
}

void TwlWmi_HandleData(u8 *pkt, u32 len)
{
    u32 dataLen;

    if (len < 24) {
        return;
    }

    if (pkt[22] == 0x88 && pkt[23] == 0x8E) {
        HandleAuth(pkt + 24, len - 24, pkt + 2, pkt + 8);
        return;
    }

    dataLen = TwlGetBE16(pkt + 14);

    if (dataLen < 8 || dataLen + 16 > len) {
        dataLen = len - 16;
    }

    if (TwlWifi_RxPush(pkt + 2, pkt + 8, pkt + 22, pkt + 24, dataLen - 8) != 0) {
        gTwlWifi->status.stats[TWLWIFI_STAT_RX_LOST]++;
    } else {
        gTwlWifi->status.stats[TWLWIFI_STAT_RX_PACKETS]++;
    }
}

void TwlWmi_SendFrame(const u8 *frame, u32 len)
{
    u8 *out = TwlCard_MboxOutBuffer();
    u32 payloadLen;

    if (len < 14 || len > 1514) {
        return;
    }

    payloadLen = len - 14;
    out[0] = MBOXPKT_DATA;
    out[1] = MBOXPKT_NOACK;
    TwlPutLE16(out + 2, (u16)(payloadLen + 24));
    TwlPutLE16(out + 4, 0x2008);
    out[6] = 0;
    out[7] = 0;
    MI_CpuCopy8(frame, out + 8, 12);
    TwlPutBE16(out + 20, (u16)(payloadLen + 8));
    out[22] = 0xAA;
    out[23] = 0xAA;
    out[24] = 0x03;
    out[25] = 0;
    out[26] = 0;
    out[27] = 0;
    out[28] = frame[12];
    out[29] = frame[13];
    MI_CpuCopy8(frame + 14, out + 30, payloadLen);
    TwlCard_SendMboxBuffer(payloadLen + 30);
}
