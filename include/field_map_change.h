#ifndef POKEPLATINUM_FIELD_MAP_CHANGE_H
#define POKEPLATINUM_FIELD_MAP_CHANGE_H

#include "generated/map_headers.h"

#include "field/field_system_decl.h"
#include "overlay005/save_info_window.h"
#include "overlay006/field_warp.h"

#include "bg_window.h"
#include "field_task.h"
#include "location.h"
#include "menu.h"
#include "string.h"

typedef struct MapChangeUndergroundContext {
    int state;
    int transitionState;
    enum MapHeaderID mapHeaderID;
    int dummy;
    int destX;
    int destZ;
    BOOL animationDone;
    u16 saveResult;
    SaveInfoWindow *saveInfoWin;
    Window window;
    String *string;
    u8 printerID;
    Menu *menu;
} MapChangeUndergroundContext;

void FieldMapChange_Set3DDisplay(FieldSystem *fieldSystem);
void FieldMapChange_UpdateGameData(FieldSystem *fieldSystem, BOOL param1);
void FieldMapChange_UpdateGameDataDistortionWorld(FieldSystem *fieldSystem, BOOL param1);
void sub_02053494(FieldSystem *fieldSystem);
void FieldSystem_SetLoadNewGameSpawnTask(FieldSystem *fieldSystem);
void FieldSystem_SetLoadSavedGameMapTask(FieldSystem *fieldSystem);
void FieldSystem_StartLoadMapFromErrorTask(FieldSystem *fieldSystem);
void FieldSystem_StartChangeMapTask(FieldTask *task, const Location *param1);
void FieldTask_ChangeMapByLocation(FieldTask *task, const Location *param1);
void FieldTask_ChangeMapToLocation(FieldTask *task, enum MapHeaderID mapHeaderID, int warpId, int x, int z, int dir);
void FieldTask_StartMapChangeFull(FieldTask *task, enum MapHeaderID mapHeaderID, int warpId, int x, int z, int dir);
void FieldTask_StartMapChangeFly(FieldSystem *fieldSystem, enum MapHeaderID mapHeaderID, int warpId, int x, int z, int dir);
void FieldTask_ChangeMapChangeFly(FieldTask *task, enum MapHeaderID mapHeaderID, int warpId, int x, int z, int dir);
void FieldTask_ChangeMapByFieldWarp(FieldTask *task, const Location *location, enum FieldWarpType param2);
void FieldSystem_StartMapChangeWarpTask(FieldSystem *fieldSystem, int param1, int param2);
MapChangeUndergroundContext *MapChangeUndergroundContext_New(FieldSystem *fieldSystem);
void FieldTask_SetUndergroundMapChange(FieldSystem *fieldSystem);
typedef struct HideawayEntrance {
    u16 x;
    u16 z;
    u16 mapHeaderID;
    u16 destX;
    u16 destZ;
    u8 destDir;
    u8 cell;
    u8 exitDir;
    u8 side;
} HideawayEntrance;

const HideawayEntrance *FieldMapChange_GetHideawayEntrance(int x, int z);
const HideawayEntrance *FieldMapChange_GetAnyHideawayEntrance(void);
void FieldMapChange_GetHideawayMapPosition(const HideawayEntrance *entrance, int *x, int *z);
void FieldSystem_StartEnterHideaway(FieldSystem *fieldSystem, const HideawayEntrance *entrance);
void FieldTask_ReturnToUndergroundFromHideaway(FieldTask *task, int exitDir);
BOOL FieldTask_MapChangeToUnderground(FieldTask *task);
BOOL FieldTask_MapChangeFromUnderground(FieldTask *task);
FieldTaskFunc FieldMapChange_GetMapChangeUndergroundTask(const FieldSystem *fieldSystem);
void sub_020544F0(FieldTask *task, const Location *param1);
void sub_020545EC(FieldSystem *fieldSystem);
void sub_02054708(FieldTask *task);
void FieldTask_StartChangeMapColosseum(FieldTask *task, enum MapHeaderID mapHeaderID, int warpId, int x, int z, int dir);
void sub_02054864(FieldTask *task);

#endif // POKEPLATINUM_FIELD_MAP_CHANGE_H
