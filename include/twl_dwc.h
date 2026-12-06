#ifndef POKEPLATINUM_TWL_DWC_H
#define POKEPLATINUM_TWL_DWC_H

#include <nitro/types.h>
#include <ac/dwc_ac.h>

BOOL DWCi_TwlAC_Create(DWCACConfig *config);
int DWCi_TwlAC_Process(void);
int DWCi_TwlAC_GetStatus(void);
u8 DWCi_TwlAC_GetApType(void);
BOOL DWCi_TwlAC_GetApSpotInfo(u8 *apSpotInfo);
BOOL DWCi_TwlAC_Destroy(void);
void DWCi_TwlAC_SetSpecifyApEx(const void *ssid, const void *wep, int wepMode, const char *apSpotInfo, int overrideType);
BOOL DWCi_TwlAC_CheckWiFiStation(const void *ssid, u16 len);
BOOL DWCi_TwlAC_StartupGetWDSInfo(DWCWDSData *nspotInfo);
DWCWDSState DWCi_TwlAC_ProcessGetWDSInfo(void);
void DWCi_TwlAC_CleanupGetWDSInfo(void);
void DWCi_Twl_SetCustomNas(const char *nasaddr);
const char *DWCi_Twl_RewriteUrl(const char *url, char *buf, u32 size);

#endif
