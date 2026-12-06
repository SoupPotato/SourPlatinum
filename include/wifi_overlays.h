#ifndef POKEPLATINUM_WIFI_OVERLAYS_H
#define POKEPLATINUM_WIFI_OVERLAYS_H

#include "savedata.h"

void Overlay_LoadWFCOverlay(void);
void Overlay_UnloadWFCOverlay(void);
BOOL Overlay_IsWFCOverlayLoaded(void);
void Overlay_LoadWFCSettingsOverlay(void);
void Overlay_UnloadWFCSettingsOverlay(void);
void Overlay_LoadHttpOverlay(void);
void Overlay_UnloadHttpOverlay(void);

#endif // POKEPLATINUM_WIFI_OVERLAYS_H
