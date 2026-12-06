#ifndef POKEPLATINUM_ARM7_TWLWIFI_H
#define POKEPLATINUM_ARM7_TWLWIFI_H

#include <nitro.h>

#include "../../include/twlwifi_shared.h"

#pragma thumb on

#define MBOXPKT_HTC    0
#define MBOXPKT_WMI    1
#define MBOXPKT_DATA   2

#define MBOXPKT_NOACK  0
#define MBOXPKT_REQACK 1
#define MBOXPKT_RETACK 2

#define F1_HOST_INT_STATUS   0x400
#define F1_RX_LOOKAHEAD_VALID 0x405
#define F1_RX_LOOKAHEAD0     0x408
#define F1_INT_STATUS_ENABLE 0x418

typedef struct TwlPtk {
    u8 kck[16];
    u8 kek[16];
    u8 tk[16];
    u8 micTx[8];
    u8 micRx[8];
} TwlPtk;

typedef struct TwlGtk {
    u8 keyType[4];
    u8 keyIdx;
    u8 unused;
    u8 key[32];
} TwlGtk;

extern TwlWifiShared *gTwlWifi;
extern TwlWifiAp gTwlCurAp;
extern u8 gTwlPass[64];
extern u8 gTwlPassLen;
extern u8 gTwlPmk[32];
extern volatile u32 gTwlPendingAddr;
extern TwlWifiSysAp gTwlSysAps[TWLWIFI_SYS_AP_COUNT];
extern u32 gTwlSysBase;
extern u8 gTwlSysHeader;
extern u8 gTwlSysRead;
extern const u32 gTwlWifiCodeMagic;

#define TWLWIFI_CODE_MAGIC 0x54574943

static inline u16 TwlGetBE16(const u8 *p)
{
    return (u16)((p[0] << 8) | p[1]);
}

static inline u16 TwlGetLE16(const u8 *p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static inline u32 TwlGetBE32(const u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static inline u32 TwlGetLE32(const u8 *p)
{
    return p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static inline void TwlPutBE16(u8 *p, u16 v)
{
    p[0] = (u8)(v >> 8);
    p[1] = (u8)v;
}

static inline void TwlPutLE16(u8 *p, u16 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static inline void TwlPutLE32(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

void TwlSdio_Delay(u32 count);
int TwlCard_Init(void);
void TwlCard_Deinit(void);
BOOL TwlCard_IsInitialized(void);
u8 TwlCard_ReadFunc0(u32 addr);
int TwlCard_WriteFunc0(u32 addr, u8 val);
u8 TwlCard_ReadFunc1(u32 addr);
u32 TwlCard_ReadFunc1U32(u32 addr);
void TwlCard_WriteFunc1U32(u32 addr, u32 val);
u32 TwlCard_ReadInternWord(u32 addr);
void TwlCard_WriteInternWord(u32 addr, u32 data);
u32 TwlCard_HostInterestAddr(void);
void TwlCard_SendMboxPacket(u8 type, u8 ackType, const u8 *data, u16 len, u16 extra);
u8 *TwlCard_MboxOutBuffer(void);
void TwlCard_SendMboxBuffer(u32 len);
u16 TwlCard_ReadPacket(void);
void TwlCard_Dbg(int index, u32 value);

void TwlCard_Poll(void);

void TwlHtc_HandlePacket(u16 cmd, u8 *data, u32 len);
void TwlHtc_SendPacket(u16 type, u8 ackType, const void *data, u16 len);

void TwlWmi_Init(void);
void TwlWmi_HandlePacket(u16 cmd, u8 *data, u32 len);
void TwlWmi_SendPacket(u16 type, u8 ackType, const void *data, u16 len);
void TwlWmi_HandleData(u8 *pkt, u32 len);
void TwlWmi_ScanStart(void);
void TwlWmi_ScanTick(void);
void TwlWmi_Connect(void);
void TwlWmi_Disconnect(void);
BOOL TwlWmi_IsReady(void);
BOOL TwlWmi_IsConnected(void);
BOOL TwlWmi_IsConnecting(void);
void TwlWmi_SendFrame(const u8 *frame, u32 len);

void TwlCrypto_CalcPmk(const u8 *ssid, u32 ssidLen, const u8 *pass, u32 passLen, u8 *pmk);
void TwlCrypto_CalcPtk(const u8 *devMac, const u8 *apMac, const u8 *devNonce, const u8 *apNonce, const u8 *pmk, TwlPtk *ptk);
void TwlCrypto_CalcMic(const u8 *kck, const u8 *data, u32 len, u8 *mic);
BOOL TwlCrypto_DecryptGtk(const u8 *kek, const u8 *data, u32 len, TwlGtk *out);

void TwlWifi_ApListClear(void);
void TwlWifi_ApListAdd(const TwlWifiAp *ap);
void TwlWifi_ApListTick(void);
int TwlWifi_RxPush(const u8 *dst, const u8 *src, const u8 *type, const u8 *payload, u32 payloadLen);
u8 TwlWifi_Random(void);
void TwlWifi_AddEntropy(u32 value);
void TwlWifi_Sleep(u32 ms);
void TwlWifi_Start(void);

#endif
