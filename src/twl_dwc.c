#include "twl_dwc.h"

#include <nitro.h>
#include <nitroWiFi/soc.h>
#include <nitroWiFi/socl.h>
#include <nitroWiFi/wcm.h>
#include <auth/dwc_auth.h>
#include <auth/dwc_netcheck.h>
#include <string.h>

#include "twl_wifi.h"

#define AC_ALLOC_NAME 1

#define SEARCH_MIN_MS     1500
#define SEARCH_TIMEOUT_MS 10000
#define DHCP_TIMEOUT_MS   15000
#define RX_POLL_US        2000
#define TX_RETRIES        50

#define SEND_NO_CONNECTION (-4)
#define SEND_FAILURE       (-5)
#define SEND_ILLEGAL_PARAM (-2)

#define ERROR_NO_SETTINGS  (-50099)
#define ERROR_AP_NOT_FOUND (-51099)
#define ERROR_ASSOC        (-51300)
#define ERROR_DHCP         (-52000)
#define ERROR_NETCHECK     (-52100)

#define NETCHECK_OK 11

enum AcPhase {
    AC_PHASE_NONE = 0,
    AC_PHASE_START,
    AC_PHASE_SEARCH,
    AC_PHASE_CONNECT,
    AC_PHASE_DHCP,
    AC_PHASE_NETCHECK,
    AC_PHASE_COMPLETE,
    AC_PHASE_ERROR,
};

typedef void (*RecvCallback)(const u8 *srcAddr, const u8 *dstAddr, const u8 *buf, s32 len);

typedef struct Candidate {
    u8 ssid[TWL_WIFI_SSID_MAX];
    u8 pmk[32];
    u8 dns[2][4];
    u8 ssidLen;
    u8 apType;
} Candidate;

typedef struct TwlAc {
    DWCACConfig config;
    void *mem;
    u8 phase;
    u8 apType;
    BOOL socStarted;
    BOOL netcheckStarted;
    BOOL alarmOn;
    volatile BOOL linkUp;
    int error;
    OSTick phaseTick;
    Candidate cands[TWLWIFI_SYS_AP_COUNT + 1];
    int candCount;
    BOOL savedLoaded;
    TwlWifiSettings saved;
    TwlWifiAp target;
    u8 dns[2][4];
    u8 apMac[6];
    u8 myMac[6];
    u8 essid[TWL_WIFI_SSID_MAX];
    u16 essidLen;
    RecvCallback recv;
    OSAlarm alarm;
    OSMutex txMutex;
    SOCConfig soc;
    DWCNetcheckParam netcheck;
} TwlAc;

static TwlAc sAc;
static TwlWifiAp sScan[TWLWIFI_MAX_AP];
static u8 sRxBuf[8 + 1600] ATTRIBUTE_ALIGN(4);
static u8 sTxBuf[14 + 1600] ATTRIBUTE_ALIGN(4);

static const u8 sLlcSnap[6] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00 };
static const u8 sPkmnClassicDns[4] = { 178, 62, 43, 212 };
static const char sNwfcDomain[] = "nintendowifi.net";
static const char sWiimmfiDomain[] = "wiimmfi.de";
static const char sHttps[] = "https://";
static const char sHttp[] = "http://";

static u8 sServer;
static BOOL sServerLoaded;
static BOOL sDnsApplied;
static char sNasUrl[64];

static s32 Hook_GetPhase(void);
static WMLinkLevel Hook_GetLinkLevel(void);
static u8 *Hook_GetApMacAddress(void);
static u8 *Hook_GetApEssid(u16 *length);
static void Hook_SetRecvCallback(void *callback);
static s32 Hook_SendData(const u8 *dstAddr, const u8 *header, s32 headerLen, const u8 *body, s32 bodyLen);

static const WCMiTwlHooks sHooks = {
    Hook_GetPhase,
    Hook_GetLinkLevel,
    Hook_GetApMacAddress,
    Hook_GetApEssid,
    Hook_SetRecvCallback,
    Hook_SendData,
};

static BOOL UseTwl(void)
{
    return TwlWifi_IsAvailable();
}

static const char *Rewrite(const char *url, char *buf, u32 size, BOOL toHttp)
{
    const char *src;
    const char *domain;
    const char *rest;
    u32 len = 0;
    u32 pre;

    if (url == NULL || buf == NULL) {
        return url;
    }

    src = url;

    if (toHttp && strncmp(src, sHttps, sizeof(sHttps) - 1) == 0) {
        src += sizeof(sHttps) - 1;
        len = sizeof(sHttp) - 1;
    }

    domain = strstr(src, sNwfcDomain);

    if (domain == NULL && src == url) {
        return url;
    }

    if (domain != NULL) {
        pre = (u32)(domain - src);
        rest = domain + sizeof(sNwfcDomain) - 1;
    } else {
        pre = strlen(src);
        rest = src + pre;
    }

    if (len + pre + (domain != NULL ? sizeof(sWiimmfiDomain) - 1 : 0) + strlen(rest) + 1 > size) {
        return url;
    }

    if (len != 0) {
        MI_CpuCopy8(sHttp, buf, len);
    }

    MI_CpuCopy8(src, buf + len, pre);
    len += pre;

    if (domain != NULL) {
        MI_CpuCopy8(sWiimmfiDomain, buf + len, sizeof(sWiimmfiDomain) - 1);
        len += sizeof(sWiimmfiDomain) - 1;
    }

    strcpy(buf + len, rest);
    return buf;
}

static const char *ResolveHook(const char *hostname, char *buf, int size)
{
    return Rewrite(hostname, buf, (u32)size, FALSE);
}

static void LoadServer(void)
{
    sServer = (u8)TwlWifiSettings_LoadServer();
    sServerLoaded = TRUE;
    SOCLi_ResolveHook = sServer == TWL_WIFI_SERVER_WIIMMFI ? ResolveHook : NULL;
}

const char *DWCi_Twl_RewriteUrl(const char *url, char *buf, u32 size)
{
    if (!sServerLoaded) {
        LoadServer();
    }

    if (sServer != TWL_WIFI_SERVER_WIIMMFI) {
        return url;
    }

    return Rewrite(url, buf, size, TRUE);
}

void DWCi_Twl_SetCustomNas(const char *nasaddr)
{
    LoadServer();
    DWC_Auth_SetCustomNas(DWCi_Twl_RewriteUrl(nasaddr, sNasUrl, sizeof(sNasUrl)));
}

static BOOL IsZeroAddr(const u8 *addr)
{
    return addr[0] == 0 && addr[1] == 0 && addr[2] == 0 && addr[3] == 0;
}

static void ApplyDns(void)
{
    SOCInAddr dns1;
    SOCInAddr dns2;
    const u8 *primary = NULL;
    const u8 *secondary = NULL;

    if (sDnsApplied || SOC_GetHostID() == 0) {
        return;
    }

    sDnsApplied = TRUE;

    if (sServer == TWL_WIFI_SERVER_PKMN_CLASSIC || sServer == TWL_WIFI_SERVER_WIIMMFI) {
        primary = sPkmnClassicDns;
        secondary = sPkmnClassicDns;
    } else if (sServer == TWL_WIFI_SERVER_CONSOLE_DNS && UseTwl() && !IsZeroAddr(sAc.dns[0])) {
        primary = sAc.dns[0];
        secondary = IsZeroAddr(sAc.dns[1]) ? sAc.dns[0] : sAc.dns[1];
    }

    if (primary == NULL) {
        return;
    }

    MI_CpuCopy8(primary, &dns1.addr, sizeof(dns1.addr));
    MI_CpuCopy8(secondary, &dns2.addr, sizeof(dns2.addr));
    SOC_SetResolver(&dns1, &dns2);
}

static void SetPhase(u8 phase)
{
    sAc.phase = phase;
    sAc.phaseTick = OS_GetTick();
}

static u32 PhaseMs(void)
{
    return (u32)OS_TicksToMilliSeconds(OS_GetTick() - sAc.phaseTick);
}

static void Fail(int error)
{
    sAc.error = error;
    SetPhase(AC_PHASE_ERROR);
}

static s32 Hook_GetPhase(void)
{
    return sAc.linkUp ? WCM_PHASE_DCF : WCM_PHASE_IDLE;
}

static WMLinkLevel Hook_GetLinkLevel(void)
{
    s16 rssi = sAc.target.rssi;

    if (!sAc.linkUp) {
        return WM_LINK_LEVEL_0;
    }

    if (rssi >= -60) {
        return WM_LINK_LEVEL_3;
    }

    if (rssi >= -70) {
        return WM_LINK_LEVEL_2;
    }

    if (rssi >= -80) {
        return WM_LINK_LEVEL_1;
    }

    return WM_LINK_LEVEL_0;
}

static u8 *Hook_GetApMacAddress(void)
{
    return sAc.linkUp ? sAc.apMac : NULL;
}

static u8 *Hook_GetApEssid(u16 *length)
{
    if (!sAc.linkUp) {
        if (length != NULL) {
            *length = 0;
        }

        return NULL;
    }

    if (length != NULL) {
        *length = sAc.essidLen;
    }

    return sAc.essid;
}

static void Hook_SetRecvCallback(void *callback)
{
    OSIntrMode e = OS_DisableInterrupts();

    sAc.recv = (RecvCallback)callback;
    OS_RestoreInterrupts(e);
}

static s32 Hook_SendData(const u8 *dstAddr, const u8 *header, s32 headerLen, const u8 *body, s32 bodyLen)
{
    u32 payload;
    u32 total;
    BOOL ok = FALSE;

    if (!sAc.linkUp) {
        return SEND_NO_CONNECTION;
    }

    if (dstAddr == NULL || header == NULL || headerLen < 8 || bodyLen < 0 || memcmp(header, sLlcSnap, sizeof(sLlcSnap)) != 0) {
        return SEND_ILLEGAL_PARAM;
    }

    payload = (u32)(headerLen - 8) + (u32)bodyLen;
    total = 14 + payload;

    if (total > sizeof(sTxBuf)) {
        return SEND_ILLEGAL_PARAM;
    }

    OS_LockMutex(&sAc.txMutex);

    MI_CpuCopy8(dstAddr, sTxBuf, 6);
    MI_CpuCopy8(sAc.myMac, sTxBuf + 6, 6);
    sTxBuf[12] = header[6];
    sTxBuf[13] = header[7];
    MI_CpuCopy8(header + 8, sTxBuf + 14, (u32)(headerLen - 8));

    if (bodyLen > 0) {
        MI_CpuCopy8(body, sTxBuf + 14 + (headerLen - 8), (u32)bodyLen);
    }

    for (int i = 0; i < TX_RETRIES && sAc.linkUp; i++) {
        if (TwlWifi_SendFrame(sTxBuf, total)) {
            ok = TRUE;
            break;
        }

        OS_Sleep(1);
    }

    OS_UnlockMutex(&sAc.txMutex);

    return ok ? headerLen + bodyLen : SEND_FAILURE;
}

static void RxHandler(const u8 *frame, u32 len)
{
    RecvCallback recv = sAc.recv;
    u32 payload;

    if (recv == NULL || len < 14) {
        return;
    }

    payload = len - 14;

    if (8 + payload > sizeof(sRxBuf)) {
        return;
    }

    MI_CpuCopy8(sLlcSnap, sRxBuf, sizeof(sLlcSnap));
    sRxBuf[6] = frame[12];
    sRxBuf[7] = frame[13];
    MI_CpuCopy8(frame + 14, sRxBuf + 8, payload);

    recv(frame + 6, frame, sRxBuf, (s32)(8 + payload));
}

static void AlarmHandler(void *arg)
{
    sAc.linkUp = TwlWifi_IsLinkUp();

    if (sAc.linkUp) {
        TwlWifi_PollRx();
    }
}

static void StartAlarm(void)
{
    OSTick period = OS_MicroSecondsToTicks(RX_POLL_US);

    if (sAc.alarmOn) {
        return;
    }

    OS_CreateAlarm(&sAc.alarm);
    OS_SetPeriodicAlarm(&sAc.alarm, OS_GetTick() + period, period, AlarmHandler, NULL);
    sAc.alarmOn = TRUE;
}

static void StopAlarm(void)
{
    if (sAc.alarmOn) {
        OS_CancelAlarm(&sAc.alarm);
        sAc.alarmOn = FALSE;
    }

    sAc.linkUp = FALSE;
}

static u8 *SystemMacAddress(void)
{
    return (u8 *)((u32)(OS_GetSystemWork()->nvramUserInfo) + ((sizeof(NVRAMConfig) + 3) & ~3));
}

static void AddCandidate(const u8 *ssid, int ssidLen, const u8 *pmk, const u8 *dns, u8 apType)
{
    Candidate *cand;

    if (sAc.candCount >= TWLWIFI_SYS_AP_COUNT + 1 || ssidLen <= 0 || ssidLen > TWL_WIFI_SSID_MAX) {
        return;
    }

    cand = &sAc.cands[sAc.candCount++];
    MI_CpuClear8(cand, sizeof(*cand));
    MI_CpuCopy8(ssid, cand->ssid, (u32)ssidLen);
    MI_CpuCopy8(pmk, cand->pmk, sizeof(cand->pmk));

    if (dns != NULL) {
        MI_CpuCopy8(dns, cand->dns, sizeof(cand->dns));
    }

    cand->ssidLen = (u8)ssidLen;
    cand->apType = apType;
}

static void BuildCandidates(void)
{
    const TwlWifiStatus *status = TwlWifi_GetStatus();

    sAc.candCount = 0;

    if (status != NULL) {
        for (int i = 0; i < TWLWIFI_SYS_AP_COUNT; i++) {
            const TwlWifiSysAp *sys = &status->sysAps[i];

            if (sys->status == 0xFF || sys->wepMode != 0 || sys->crcOk != (TWLWIFI_SYS_AP_CRC1_OK | TWLWIFI_SYS_AP_CRC2_OK)) {
                continue;
            }

            AddCandidate(sys->ssid, sys->ssidLen, sys->pmk, &sys->dns[0][0], (u8)(DWC_AC_AP_TYPE_USER1 + i));
        }
    }

    if (sAc.savedLoaded && sAc.saved.valid) {
        AddCandidate(sAc.saved.ssid, sAc.saved.ssidLen, sAc.saved.pmk, NULL, DWC_AC_AP_TYPE_USER1);
    }
}

static BOOL FindCandidate(void)
{
    int count = TwlWifi_GetApList(sScan, TWLWIFI_MAX_AP);

    for (int c = 0; c < sAc.candCount; c++) {
        const Candidate *cand = &sAc.cands[c];

        for (int i = 0; i < count; i++) {
            const TwlWifiAp *ap = &sScan[i];

            if (ap->ssidLen != cand->ssidLen || memcmp(ap->ssid, cand->ssid, cand->ssidLen) != 0) {
                continue;
            }

            if (ap->security == TWLWIFI_SEC_WEP) {
                continue;
            }

            sAc.target = *ap;
            sAc.apType = cand->apType;
            MI_CpuCopy8(cand->dns, sAc.dns, sizeof(sAc.dns));
            TwlWifi_SetLinkMode(RxHandler);
            TwlWifi_Connect(&sAc.target, ap->security == TWLWIFI_SEC_OPEN ? NULL : cand->pmk);
            return TRUE;
        }
    }

    return FALSE;
}

static void StartSocket(void)
{
    u8 *sysMac = SystemMacAddress();
    u8 savedMac[6];
    int result;

    MI_CpuCopy8(sAc.target.bssid, sAc.apMac, sizeof(sAc.apMac));
    MI_CpuCopy8(sAc.target.ssid, sAc.essid, sAc.target.ssidLen);
    sAc.essidLen = sAc.target.ssidLen;
    MI_CpuCopy8(TwlWifi_GetMacAddr(), sAc.myMac, sizeof(sAc.myMac));

    sAc.linkUp = TRUE;
    StartAlarm();

    MI_CpuClear8(&sAc.soc, sizeof(sAc.soc));
    sAc.soc.vendor = SOC_VENDOR_NINTENDO;
    sAc.soc.version = SOC_VERSION;
    sAc.soc.alloc = sAc.config.alloc;
    sAc.soc.free = sAc.config.free;
    sAc.soc.flag = SOC_FLAG_DHCP;
    sAc.soc.timeWaitBuffer = 0x1000;
    sAc.soc.reassemblyBuffer = 0x1000;
    sAc.soc.hostName = "NINTENDO-DS";
    sAc.soc.rdhcp = 4;

    SOCLiYieldWait = 4;

    MI_CpuCopy8(sysMac, savedMac, sizeof(savedMac));
    MI_CpuCopy8(sAc.myMac, sysMac, sizeof(savedMac));
    result = SOC_Startup(&sAc.soc);
    MI_CpuCopy8(savedMac, sysMac, sizeof(savedMac));

    if (result != 0) {
        Fail(DWC_AC_STATE_ERROR_SOCKET_START);
        return;
    }

    sAc.socStarted = TRUE;
    SetPhase(AC_PHASE_DHCP);
}

static int NetcheckError(int code)
{
    switch (code) {
    case -1:
        return -52100;
    case -2:
        return -52200;
    case -3:
        return -52300;
    case -4:
        return -53000;
    case -5:
        return -53100;
    case -6:
        return -53200;
    default:
        return ERROR_NETCHECK;
    }
}

static void UpdateConnect(void)
{
    switch (TwlWifi_GetState()) {
    case TWL_WIFI_STATE_CONNECTED:
        StartSocket();
        break;
    case TWL_WIFI_STATE_FAILED_ASSOC:
    case TWL_WIFI_STATE_FAILED_DHCP:
    case TWL_WIFI_STATE_FAILED_INIT:
        Fail(ERROR_ASSOC - sAc.apType);
        break;
    default:
        break;
    }
}

static void UpdateNetcheck(void)
{
    DWCNetcheckError err = DWC_Netcheck_GetError();
    int code;

    if (err == DWCNETCHECK_E_NOERR) {
        return;
    }

    code = DWC_Netcheck_GetReturnCode();
    DWC_Netcheck_Destroy();
    sAc.netcheckStarted = FALSE;

    if (err == NETCHECK_OK) {
        ApplyDns();
        SetPhase(AC_PHASE_COMPLETE);
    } else {
        Fail(NetcheckError(code) - sAc.apType);
    }
}

BOOL DWCi_TwlAC_Create(DWCACConfig *config)
{
    LoadServer();
    sDnsApplied = FALSE;

    if (!UseTwl()) {
        return DWC_AC_Create(config);
    }

    if (sAc.phase != AC_PHASE_NONE) {
        return FALSE;
    }

    MI_CpuClear8(&sAc, sizeof(sAc));
    sAc.config = *config;
    sAc.mem = config->alloc(AC_ALLOC_NAME, (s32)TWL_WIFI_BUFFER_SIZE);

    if (sAc.mem == NULL) {
        return FALSE;
    }

    if (!TwlWifi_StartWithBuffer(sAc.mem)) {
        config->free(AC_ALLOC_NAME, sAc.mem, (s32)TWL_WIFI_BUFFER_SIZE);
        sAc.mem = NULL;
        return FALSE;
    }

    sAc.savedLoaded = TwlWifiSettings_Load(&sAc.saved);
    OS_InitMutex(&sAc.txMutex);
    WCMi_TwlHooks = &sHooks;
    SetPhase(AC_PHASE_START);

    return TRUE;
}

int DWCi_TwlAC_Process(void)
{
    if (!UseTwl()) {
        int result = DWC_AC_Process();

        if (result == 1) {
            ApplyDns();
        }

        return result;
    }

    switch (sAc.phase) {
    case AC_PHASE_START:
        TwlWifi_Update();

        if (TwlWifi_GetState() == TWL_WIFI_STATE_FAILED_INIT) {
            Fail(DWC_AC_STATE_ERROR_START_UP);
        } else if (TwlWifi_GetState() == TWL_WIFI_STATE_SCANNING) {
            BuildCandidates();

            if (sAc.candCount == 0) {
                Fail(ERROR_NO_SETTINGS);
            } else {
                SetPhase(AC_PHASE_SEARCH);
            }
        }
        break;
    case AC_PHASE_SEARCH:
        TwlWifi_Update();

        if (PhaseMs() >= SEARCH_MIN_MS && FindCandidate()) {
            SetPhase(AC_PHASE_CONNECT);
        } else if (PhaseMs() >= SEARCH_TIMEOUT_MS) {
            Fail(ERROR_AP_NOT_FOUND);
        }
        break;
    case AC_PHASE_CONNECT:
        TwlWifi_Update();
        UpdateConnect();
        break;
    case AC_PHASE_DHCP:
        if (!sAc.linkUp) {
            Fail(ERROR_ASSOC - sAc.apType);
        } else if (SOC_GetHostID() != 0) {
            sAc.netcheck.alloc = sAc.config.alloc;
            sAc.netcheck.free = sAc.config.free;
            sAc.netcheck.bmworkarea = NULL;

            if (DWC_Netcheck_Create(&sAc.netcheck) != DWCNETCHECK_E_NOERR) {
                Fail(DWC_AC_STATE_ERROR_NETCHECK_CREATE);
            } else {
                sAc.netcheckStarted = TRUE;
                SetPhase(AC_PHASE_NETCHECK);
            }
        } else if (PhaseMs() >= DHCP_TIMEOUT_MS) {
            Fail(ERROR_DHCP - sAc.apType);
        }
        break;
    case AC_PHASE_NETCHECK:
        UpdateNetcheck();
        break;
    default:
        break;
    }

    if (sAc.phase == AC_PHASE_COMPLETE) {
        return 1;
    }

    if (sAc.phase == AC_PHASE_ERROR) {
        return -1;
    }

    return 0;
}

int DWCi_TwlAC_GetStatus(void)
{
    if (!UseTwl()) {
        return DWC_AC_GetStatus();
    }

    switch (sAc.phase) {
    case AC_PHASE_NONE:
        return DWC_AC_STATE_NULL;
    case AC_PHASE_START:
    case AC_PHASE_SEARCH:
        return DWC_AC_STATE_SEARCH;
    case AC_PHASE_CONNECT:
        return DWC_AC_STATE_CONNECT;
    case AC_PHASE_DHCP:
    case AC_PHASE_NETCHECK:
        return DWC_AC_STATE_TEST;
    case AC_PHASE_COMPLETE:
        return DWC_AC_STATE_COMPLETE;
    default:
        return sAc.error;
    }
}

u8 DWCi_TwlAC_GetApType(void)
{
    if (!UseTwl()) {
        return DWC_AC_GetApType();
    }

    return sAc.phase == AC_PHASE_COMPLETE ? sAc.apType : DWC_AC_AP_TYPE_FALSE;
}

BOOL DWCi_TwlAC_GetApSpotInfo(u8 *apSpotInfo)
{
    if (!UseTwl()) {
        return DWC_AC_GetApSpotInfo(apSpotInfo);
    }

    return FALSE;
}

BOOL DWCi_TwlAC_Destroy(void)
{
    if (!UseTwl()) {
        BOOL result = DWC_AC_Destroy();

        if (result) {
            SOCLi_ResolveHook = NULL;
        }

        return result;
    }

    if (sAc.phase == AC_PHASE_NONE) {
        return TRUE;
    }

    if (sAc.netcheckStarted) {
        DWC_Netcheck_Abort();
        DWC_Netcheck_Destroy();
        sAc.netcheckStarted = FALSE;
    }

    if (sAc.socStarted) {
        int result;

        if (SOCL_CalmDown() != 0) {
            return FALSE;
        }

        result = SOC_Cleanup();

        if (result != 0 && result != -39) {
            return FALSE;
        }

        sAc.socStarted = FALSE;
    }

    StopAlarm();
    WCMi_TwlHooks = NULL;
    SOCLi_ResolveHook = NULL;
    TwlWifi_Stop();

    if (sAc.mem != NULL) {
        sAc.config.free(AC_ALLOC_NAME, sAc.mem, (s32)TWL_WIFI_BUFFER_SIZE);
    }

    MI_CpuClear8(&sAc, sizeof(sAc));
    return TRUE;
}

void DWCi_TwlAC_SetSpecifyApEx(const void *ssid, const void *wep, int wepMode, const char *apSpotInfo, int overrideType)
{
    if (!UseTwl()) {
        DWC_AC_SetSpecifyApEx(ssid, wep, wepMode, apSpotInfo, overrideType);
    }
}

BOOL DWCi_TwlAC_CheckWiFiStation(const void *ssid, u16 len)
{
    if (!UseTwl()) {
        return DWC_AC_CheckWiFiStation(ssid, len);
    }

    return FALSE;
}

BOOL DWCi_TwlAC_StartupGetWDSInfo(DWCWDSData *nspotInfo)
{
    if (!UseTwl()) {
        return DWC_AC_StartupGetWDSInfo(nspotInfo);
    }

    return FALSE;
}

DWCWDSState DWCi_TwlAC_ProcessGetWDSInfo(void)
{
    if (!UseTwl()) {
        return DWC_AC_ProcessGetWDSInfo();
    }

    return DWC_WDS_STATE_FAILED;
}

void DWCi_TwlAC_CleanupGetWDSInfo(void)
{
    if (!UseTwl()) {
        DWC_AC_CleanupGetWDSInfo();
    }
}
