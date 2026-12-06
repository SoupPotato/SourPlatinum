#ifndef POKEPLATINUM_TWL_WIFI_H
#define POKEPLATINUM_TWL_WIFI_H

#include <nitro/types.h>

#include "constants/heap.h"
#include "twlwifi_shared.h"

#define TWL_WIFI_SSID_MAX 32
#define TWL_WIFI_PASS_MIN 8
#define TWL_WIFI_PASS_MAX 63

enum TwlWifiState {
    TWL_WIFI_STATE_OFF = 0,
    TWL_WIFI_STATE_STARTING,
    TWL_WIFI_STATE_SCANNING,
    TWL_WIFI_STATE_ASSOCIATING,
    TWL_WIFI_STATE_DHCP,
    TWL_WIFI_STATE_CONNECTED,
    TWL_WIFI_STATE_FAILED_ASSOC,
    TWL_WIFI_STATE_FAILED_DHCP,
    TWL_WIFI_STATE_FAILED_INIT,
};

enum TwlWifiServer {
    TWL_WIFI_SERVER_PKMN_CLASSIC = 0,
    TWL_WIFI_SERVER_WIIMMFI,
    TWL_WIFI_SERVER_CONSOLE_DNS,
    TWL_WIFI_SERVER_COUNT,
};

typedef struct TwlWifiSettings {
    u32 magic;
    u32 counter;
    u8 valid;
    u8 security;
    u8 ssidLen;
    u8 server;
    u8 ssid[TWL_WIFI_SSID_MAX];
    u8 pmk[32];
    u16 reserved;
    u16 crc;
} TwlWifiSettings;

typedef struct TwlWifiIpConfig {
    u8 ip[4];
    u8 mask[4];
    u8 gateway[4];
    u8 dns[2][4];
    u8 server[4];
} TwlWifiIpConfig;

#define TWL_WIFI_BUFFER_SIZE (sizeof(TwlWifiShared) + 32)

typedef void (*TwlWifiRxHandler)(const u8 *frame, u32 len);

BOOL TwlWifi_IsAvailable(void);
BOOL TwlWifi_Start(enum HeapID heapID);
BOOL TwlWifi_StartWithBuffer(void *mem);
void TwlWifi_SetLinkMode(TwlWifiRxHandler handler);
void TwlWifi_PollRx(void);
BOOL TwlWifi_IsLinkUp(void);
const TwlWifiAp *TwlWifi_GetTargetAp(void);
BOOL TwlWifi_SendFrame2(const u8 *head, u32 headLen, const u8 *body, u32 bodyLen);
void TwlWifi_Stop(void);
void TwlWifi_Update(void);
void TwlWifi_Scan(void);
void TwlWifi_Connect(const TwlWifiAp *ap, const u8 *pmk);
enum TwlWifiState TwlWifi_GetState(void);
int TwlWifi_GetApList(TwlWifiAp *out, int max);
const TwlWifiIpConfig *TwlWifi_GetIpConfig(void);
const u8 *TwlWifi_GetMacAddr(void);
u32 TwlWifi_GetDisconnectReason(void);
const TwlWifiStatus *TwlWifi_GetStatus(void);
BOOL TwlWifi_SendFrame(const u8 *frame, u32 len);

void TwlWifi_CalcPmk(const u8 *pass, u32 passLen, const u8 *ssid, u32 ssidLen, u8 *pmk);

BOOL TwlWifiSettings_Load(TwlWifiSettings *settings);
BOOL TwlWifiSettings_Save(TwlWifiSettings *settings);
enum TwlWifiServer TwlWifiSettings_LoadServer(void);

#endif
