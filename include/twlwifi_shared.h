#ifndef POKEPLATINUM_TWLWIFI_SHARED_H
#define POKEPLATINUM_TWLWIFI_SHARED_H

#include <nitro/types.h>

#define TWLWIFI_MAGIC     0x54574946
#define TWLWIFI_PXI_TAG   PXI_FIFO_TAG_USER_0
#define TWLWIFI_MAX_AP    16
#define TWLWIFI_RX_SIZE   0x3000
#define TWLWIFI_TX_SIZE   0x2000
#define TWLWIFI_MBOX_SIZE 0x800
#define TWLWIFI_WRAP      0xFFFFFFFF

enum TwlWifiMode {
    TWLWIFI_MODE_OFF = 0,
    TWLWIFI_MODE_INIT,
    TWLWIFI_MODE_IDLE,
    TWLWIFI_MODE_SCAN,
    TWLWIFI_MODE_CONNECTING,
    TWLWIFI_MODE_CONNECTED,
    TWLWIFI_MODE_DISCONNECTING,
    TWLWIFI_MODE_CANNOT_CONNECT,
    TWLWIFI_MODE_INIT_FAILED,
};

enum TwlWifiSecurity {
    TWLWIFI_SEC_OPEN = 0,
    TWLWIFI_SEC_WEP,
    TWLWIFI_SEC_WPA,
    TWLWIFI_SEC_WPA2,
};

enum TwlWifiCrypt {
    TWLWIFI_CRYPT_NONE = 1,
    TWLWIFI_CRYPT_WEP = 2,
    TWLWIFI_CRYPT_TKIP = 3,
    TWLWIFI_CRYPT_AES = 4,
};

enum TwlWifiStat {
    TWLWIFI_STAT_RX_PACKETS = 0,
    TWLWIFI_STAT_RX_LOST,
    TWLWIFI_STAT_TX_PACKETS,
    TWLWIFI_STAT_INIT_STEP,
    TWLWIFI_STAT_LAST_WMI_ERROR,
    TWLWIFI_STAT_DISCONNECT_REASON,
    TWLWIFI_STAT_LOOPS,
    TWLWIFI_STAT_FW_VERSION,
    TWLWIFI_STAT_DBG_IRQ,
    TWLWIFI_STAT_DBG_PKT,
    TWLWIFI_STAT_DBG_CMD,
    TWLWIFI_STAT_MAX,
};

typedef struct TwlWifiAp {
    u8 bssid[6];
    u8 ssidLen;
    u8 channel;
    u8 ssid[32];
    s16 rssi;
    u8 security;
    u8 groupCrypt;
    u8 pairCrypt;
    u8 active;
    u16 age;
} TwlWifiAp;

typedef struct TwlWifiRequest {
    u32 magic;
    u8 reqMode;
    u8 passLen;
    u8 hasPmk;
    u8 padding0;
    TwlWifiAp ap;
    u8 pass[64];
    u8 pmk[32];
    u32 rxRead;
    u32 txWrite;
    u8 padding1[32];
    u8 txData[TWLWIFI_TX_SIZE];
} TwlWifiRequest;

#define TWLWIFI_SYS_AP_COUNT 3

#define TWLWIFI_SYS_AP_CRC1_OK 0x01
#define TWLWIFI_SYS_AP_CRC2_OK 0x02

typedef struct TwlWifiSysAp {
    u8 ssid[32];
    u8 pmk[32];
    u8 ssidLen;
    u8 status;
    u8 wpaType;
    u8 wepMode;
    u8 configured;
    u8 crcOk;
    u8 padding[2];
    u8 dns[2][4];
} TwlWifiSysAp;

typedef struct TwlWifiStatus {
    u8 curMode;
    u8 apCount;
    u8 macAddr[6];
    u32 scanGeneration;
    u32 rxWrite;
    u32 txRead;
    u32 stats[TWLWIFI_STAT_MAX];
    u8 pmk[32];
    u32 dbg[8];
    u32 sysBase;
    u8 sysHeader;
    u8 sysRead;
    u8 sysPadding[2];
    TwlWifiSysAp sysAps[TWLWIFI_SYS_AP_COUNT];
    TwlWifiAp aps[TWLWIFI_MAX_AP];
    u8 rxData[TWLWIFI_RX_SIZE];
} TwlWifiStatus;

typedef struct TwlWifiShared {
    TwlWifiRequest req;
    TwlWifiStatus status;
    u8 mboxIn[TWLWIFI_MBOX_SIZE];
    u8 mboxOut[TWLWIFI_MBOX_SIZE];
} TwlWifiShared;

#endif
