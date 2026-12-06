#include "twlwifi.h"

#include <nitro/spi/ARM7/nvram.h>

#define REG_SCFG_EXT7 (*(vu32 *)0x04004008)

volatile u32 gTwlPendingAddr;

TwlWifiSysAp gTwlSysAps[TWLWIFI_SYS_AP_COUNT];
u32 gTwlSysBase;
u8 gTwlSysHeader;
u8 gTwlSysRead;

static u8 sSysApBuf[0x200];

void TwlWifi_ReadSystemAps(void)
{
    u16 userOffset = 0;
    u8 header = 0;

    if (!(REG_SCFG_EXT7 & 0x80000000)) {
        return;
    }

    NVRAM_ReadDataBytes(0x20, 2, (u8 *)&userOffset);
    NVRAM_ReadDataBytes(0x1FE, 1, &header);

    gTwlSysBase = (u32)userOffset * 8;
    gTwlSysHeader = header;
    gTwlSysRead = 1;

    if (gTwlSysBase < 0x1000 || gTwlSysBase > 0x80000) {
        return;
    }

    for (int i = 0; i < TWLWIFI_SYS_AP_COUNT; i++) {
        TwlWifiSysAp *ap = &gTwlSysAps[i];
        u8 *b = sSysApBuf;

        NVRAM_ReadDataBytes(gTwlSysBase - 0xA00 + i * 0x200, 0x200, b);

        MI_CpuClear8(ap, sizeof(*ap));
        ap->status = b[0xE7];
        ap->wepMode = b[0xE6];
        ap->configured = b[0xEF];
        ap->wpaType = b[0x181];
        ap->ssidLen = b[0xE8] > 32 ? 32 : b[0xE8];
        MI_CpuCopy8(b + 0x40, ap->ssid, ap->ssidLen);
        MI_CpuCopy8(b + 0x100, ap->pmk, 32);
        MI_CpuCopy8(b + 0xC8, ap->dns, sizeof(ap->dns));

        if (SVC_GetCRC16(0, b, 0xFE) == (u16)(b[0xFE] | (b[0xFF] << 8))) {
            ap->crcOk |= TWLWIFI_SYS_AP_CRC1_OK;
        }

        if (SVC_GetCRC16(0, b + 0x100, 0xFE) == (u16)(b[0x1FE] | (b[0x1FF] << 8))) {
            ap->crcOk |= TWLWIFI_SYS_AP_CRC2_OK;
        }
    }

    MI_CpuClear8(sSysApBuf, sizeof(sSysApBuf));
}

static void PxiCallback(PXIFifoTag tag, u32 data, BOOL err)
{
    (void)tag;

    if (!err) {
        gTwlPendingAddr = data;
    }
}

void TwlWifi_Init(void)
{
    if (!(REG_SCFG_EXT7 & 0x80000000)) {
        return;
    }

    PXI_SetFifoRecvCallback(TWLWIFI_PXI_TAG, PxiCallback);
    TwlWifi_Start();
}
