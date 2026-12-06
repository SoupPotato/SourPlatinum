#include "overlay005/fieldmap.h"

#include <nitro.h>
#include <string.h>

#include "constants/field/dynamic_map_features.h"
#include "constants/field/field_effect_renderer.h"
#include "constants/field/map.h"
#include "constants/field/map_load.h"
#include "constants/heap.h"

#include "field/field_system.h"
#include "field/field_system_sub2_decl.h"
#include "field/field_system_sub2_t.h"
#include "overlay005/area_data.h"
#include "overlay005/area_light.h"
#include "overlay005/dynamic_terrain_height.h"
#include "overlay005/field_camera.h"
#include "overlay005/field_effect_manager.h"
#include "overlay005/field_effect_renderer.h"
#include "overlay005/fog_manager.h"
#include "overlay005/hblank_system.h"
#include "overlay005/honey_tree.h"
#include "overlay005/land_data.h"
#include "overlay005/map_name_popup.h"
#include "overlay005/map_prop.h"
#include "overlay005/map_prop_animation.h"
#include "overlay005/model_attributes.h"
#include "overlay005/ov5_021D1A94.h"
#include "overlay005/ov5_021D5BC0.h"
#include "overlay005/ov5_021D5EB8.h"
#include "overlay005/ov5_021EA714.h"
#include "overlay005/ov5_021ECC20.h"
#include "overlay005/ov5_021ECE40.h"
#include "overlay005/ov5_021EE75C.h"
#include "overlay005/ov5_021EF4BC.h"
#include "overlay005/ov5_021F10E8.h"
#include "overlay005/secret_base_props.h"
#include "overlay005/signpost.h"
#include "overlay005/struct_ov5_021ED0A4.h"
#include "overlay005/texture_resource_manager.h"
#include "overlay009/ov9_02249960.h"

#include "berry_patch_manager.h"
#include "bg_window.h"
#include "communication_system.h"
#include "billboard.h"
#include "camera.h"
#include "char_transfer.h"
#include "comm_player_manager.h"
#include "dynamic_map_features.h"
#include "easy3d.h"
#include "field_bgm.h"
#include "field_map_change.h"
#include "field_message.h"
#include "field_overworld_state.h"
#include "field_system.h"
#include "field_task.h"
#include "game_overlay.h"
#include "graphics.h"
#include "gx_layers.h"
#include "heap.h"
#include "inlines.h"
#include "map_header.h"
#include "map_header_data.h"
#include "map_matrix.h"
#include "map_object.h"
#include "narc.h"
#include "overlay_manager.h"
#include "overworld_map_history.h"
#include "persisted_map_features.h"
#include "player_avatar.h"
#include "pltt_transfer.h"
#include "pokeradar.h"
#include "render_oam.h"
#include "savedata_misc.h"
#include "screen_fade.h"
#include "frame_profile.h"
#include "script_manager.h"
#include "sourplatinum_config.h"
#include "charcode.h"
#include "constants/charcode.h"
#include "font.h"
#include "string_gf.h"
#include "text.h"
#include "sys_task.h"
#include "sys_task_manager.h"
#include "system.h"
#include "unk_0202419C.h"
#include "unk_020559DC.h"
#include "vram_transfer.h"

#define FIELD_MAP_INIT_STATE_RESET         0
#define FIELD_MAP_INIT_STATE_LOAD          1
#define FIELD_MAP_INIT_STATE_BOTTOM_SCREEN 2
#define FIELD_MAP_INIT_STATE_DONE          3

FS_EXTERN_OVERLAY(overlay6);
FS_EXTERN_OVERLAY(overlay7);
FS_EXTERN_OVERLAY(gym_features);
FS_EXTERN_OVERLAY(overlay9);

enum FieldExtensionOverlay {
    FIELD_EXTENSION_OVERLAY_GYM = 0,
    FIELD_EXTENSION_OVERLAY_GENERIC,
    FIELD_EXTENSION_OVERLAY_DISTORTION_WORLD,
};

static void BgConfig_Init(BgConfig *bgl);
static void ov5_021D1524(BgConfig *bgl);
static void ov5_021D154C(void);
static void ov5_021D1570(void);
static void FieldMap_InitModelAttributes(ModelAttributes *modelAttrs);
static void ov5_021D15F4(FieldSystem *fieldSystem);
static void ov5_021D173C(FieldSystem *fieldSystem);
static void ov5_021D1414(void);
static void ov5_021D15B4(void);
static void ov5_021D15E8(void);
static void InitGraphicsAndManagers(FieldSystem *fieldSystem);
static void FieldSystem_InitLandManager(FieldSystem *fieldSystem);
static void ov5_021D1878(FieldSystem *fieldSystem);
static void ov5_021D1968(FieldSystem *fieldSystem);
static BOOL FieldMap_Init(ApplicationManager *appMan, int *state);
static BOOL FieldMap_Main(ApplicationManager *appMan, int *param1);
static BOOL FieldMap_Exit(ApplicationManager *appMan, int *param1);
static BOOL FieldMap_ChangeZone(FieldSystem *fieldSystem);
static void ov5_021D134C(FieldSystem *fieldSystem, u8 param1);
static BOOL FieldSystem_UpdateLocationToPlayerPosition(FieldSystem *fieldSystem);
static void fieldmap(void *param0);
static void ov5_021D13B4(FieldSystem *fieldSystem);
static enum FieldExtensionOverlay FieldMap_GetExtOverlayForActiveDynMapFeatures(FieldSystem *fieldSystem);
static BOOL FieldMap_InDistortionWorld(FieldSystem *fieldSystem);
static MapObjectsToPreload *FetchMapObjectsToPreload(enum HeapID heapID, int memberID);
static const int *MapObjectsToPreload_GetIDs(const MapObjectsToPreload *mapObjectsToPreload);
static int MapObjectsToPreload_GetCount(const MapObjectsToPreload *mapObjectsToPreload);
static void MapObjectsToPreload_Free(MapObjectsToPreload *mapObjectsToPreload);

static inline void inline_fieldmap(FieldSystem *fieldSystem)
{
    UnkStruct_ov5_021ED0A4 *v0 = sub_0206285C(fieldSystem->mapObjMan);
    BillboardList *v1 = ov5_021EDC8C(v0);

    BillboardList_ResetRedraw(v1);
}

static void fieldmap(void *param0)
{
    FieldSystem *fieldSystem = param0;

    Bg_RunScheduledUpdates(fieldSystem->bgConfig);
    VramTransfer_Process();
    RenderOam_Transfer();

    inline_fieldmap(fieldSystem);
}

#if SP_OVERWORLD_60FPS
#define FIELD_INTERP_MAX_STEP (24 * FX32_ONE)

static SysTask *sFieldRedrawTask = NULL;
static VecFx32 sPrevCameraTarget;
static BOOL sPrevCameraTargetValid = FALSE;
static BOOL sInterpActive = FALSE;
static VecFx32 sSavedTarget;
static Camera sSavedCamera;
static CameraPositionHistory sSavedHistory;
static VecFx32 sSavedHistoryPositions[16];

static void FieldMap_BeginInterpolation(FieldSystem *fieldSystem)
{
    Camera *camera = fieldSystem->camera;

    sInterpActive = FALSE;

    if (!gSystem.fps60) {
        Easy3D_SetInterpolation(EASY3D_INTERP_OFF);
        return;
    }

    if (gSystem.logicTick) {
        Easy3D_SetInterpolation(EASY3D_INTERP_RECORD);
        sPrevCameraTargetValid = FALSE;

        if (camera != NULL && camera->targetPos != NULL) {
            sPrevCameraTarget = *camera->targetPos;
            sPrevCameraTargetValid = TRUE;
        }

        return;
    }

    Easy3D_SetInterpolation(EASY3D_INTERP_APPLY);

    if (!sPrevCameraTargetValid || camera == NULL || camera->targetPos == NULL) {
        return;
    }

    if (camera->history != NULL && camera->history->historySize > 16) {
        return;
    }

    VecFx32 *target = (VecFx32 *)camera->targetPos;
    fx32 dx = target->x - sPrevCameraTarget.x;
    fx32 dy = target->y - sPrevCameraTarget.y;
    fx32 dz = target->z - sPrevCameraTarget.z;

    if (dx <= -FIELD_INTERP_MAX_STEP || dx >= FIELD_INTERP_MAX_STEP || dy <= -FIELD_INTERP_MAX_STEP || dy >= FIELD_INTERP_MAX_STEP || dz <= -FIELD_INTERP_MAX_STEP || dz >= FIELD_INTERP_MAX_STEP) {
        return;
    }

    sSavedCamera = *camera;

    if (camera->history != NULL) {
        sSavedHistory = *camera->history;
        MI_CpuCopy8(camera->history->positions, sSavedHistoryPositions, sizeof(VecFx32) * camera->history->historySize);
    }

    sSavedTarget = *target;
    target->x = sPrevCameraTarget.x + (dx >> 1);
    target->y = sPrevCameraTarget.y + (dy >> 1);
    target->z = sPrevCameraTarget.z + (dz >> 1);
    sInterpActive = TRUE;
}

static void FieldMap_EndInterpolation(FieldSystem *fieldSystem)
{
    Camera *camera = fieldSystem->camera;

    if (sInterpActive) {
        VecFx32 *target = (VecFx32 *)sSavedCamera.targetPos;
        CameraPositionHistory *history = camera->history;
        VecFx32 *positions = history != NULL ? history->positions : NULL;

        *camera = sSavedCamera;

        if (history != NULL) {
            *history = sSavedHistory;
            history->positions = positions;
            MI_CpuCopy8(sSavedHistoryPositions, positions, sizeof(VecFx32) * history->historySize);
        }

        *target = sSavedTarget;
        sInterpActive = FALSE;
    }

    Easy3D_SetInterpolation(EASY3D_INTERP_OFF);
}

#if SP_DEBUG_FPS_METER
static Window sMeterWindow;
static String *sMeterString = NULL;
static u32 sMeterStartVBlank = 0;
static u32 sMeterLastVBlank = 0;
static u32 sMeterPasses = 0;
static u32 sMeterLogic = 0;
static u32 sMeterDrawn = 0;
static u32 sMeterSlow = 0;
static u32 sMeterWorst = 0;
static BOOL sMeterSkipNext = FALSE;

static charcode_t *FieldMap_MeterPutNumber(charcode_t *out, charcode_t label, u32 value)
{
    *out++ = label;

    if (value >= 100) {
        *out++ = CHAR_0 + (value / 100) % 10;
    }

    if (value >= 10) {
        *out++ = CHAR_0 + (value / 10) % 10;
    }

    *out++ = CHAR_0 + value % 10;
    *out++ = CHAR_SPACE;
    return out;
}

static void FieldMap_MeterStart(FieldSystem *fieldSystem)
{
    Window_Add(fieldSystem->bgConfig, &sMeterWindow, BG_LAYER_MAIN_3, 0, 0, 14, 2, 12, 380);
    Window_FillTilemap(&sMeterWindow, 15);
    Window_CopyToVRAM(&sMeterWindow);
    sMeterString = String_Init(24, HEAP_ID_FIELD1);
    sMeterStartVBlank = gSystem.vblankIsrCounter;
    sMeterLastVBlank = sMeterStartVBlank;
    sMeterPasses = 0;
    sMeterLogic = 0;
    sMeterDrawn = 0;
    sMeterSlow = 0;
    sMeterWorst = 0;
}

static void FieldMap_MeterStop(void)
{
    if (sMeterString != NULL) {
        String_Free(sMeterString);
        sMeterString = NULL;
        Window_Remove(&sMeterWindow);
    }
}

static void FieldMap_MeterTick(void)
{
    if (sMeterString == NULL) {
        return;
    }

    u32 now = gSystem.vblankIsrCounter;
    u32 gap = now - sMeterLastVBlank;

    sMeterLastVBlank = now;
    sMeterPasses++;

    if (gSystem.logicTick) {
        sMeterLogic++;
    }

    if (sMeterSkipNext) {
        sMeterSkipNext = FALSE;
        sMeterPasses += gap > 1 ? gap - 1 : 0;
    } else {
        if (gap > 1) {
            sMeterSlow++;
        }

        if (gap > sMeterWorst) {
            sMeterWorst = gap;
        }
    }

    if (now - sMeterStartVBlank >= 60) {
        charcode_t buffer[24];
        charcode_t *out = buffer;

        out = FieldMap_MeterPutNumber(out, CHAR_F, sMeterLogic + sMeterDrawn);
        out = FieldMap_MeterPutNumber(out, CHAR_L, sMeterLogic);
        out = FieldMap_MeterPutNumber(out, CHAR_S, sMeterSlow);
        out = FieldMap_MeterPutNumber(out, CHAR_W, sMeterWorst);
        *out = CHAR_EOS;

        String_CopyChars(sMeterString, buffer);
        Window_FillTilemap(&sMeterWindow, 15);
        Text_AddPrinterWithParams(&sMeterWindow, FONT_SYSTEM, sMeterString, 0, 0, TEXT_SPEED_INSTANT, NULL);
        Window_CopyToVRAM(&sMeterWindow);

        sMeterSkipNext = TRUE;
        sMeterStartVBlank = now;
        sMeterPasses = 0;
        sMeterLogic = 0;
        sMeterDrawn = 0;
        sMeterSlow = 0;
        sMeterWorst = 0;
    }
}
#else
#define FieldMap_MeterStart(fieldSystem)
#define FieldMap_MeterStop()
#define FieldMap_MeterTick()
#endif

#define FIELD_OVERLOAD_HOLD_VBLANKS  120
#define FIELD_OVERLOAD_WINDOW_VBLANKS 60
#define FIELD_OVERLOAD_ENTER_SLOW    15

static u32 sRedrawLastVBlank = 0;
static BOOL sLogicRendered = FALSE;
static u32 sOverloadHold = 0;
static u32 sOverloadWindowStart = 0;
static u32 sOverloadSlowCount = 0;

static void FieldMap_RedrawTask(SysTask *task, void *param)
{
    FieldSystem *fieldSystem = param;
    u32 now = gSystem.vblankIsrCounter;
    u32 gap = now - sRedrawLastVBlank;

    sRedrawLastVBlank = now;

    if (sOverloadHold > 0) {
        sOverloadHold = sOverloadHold > gap ? sOverloadHold - gap : 0;
        sOverloadWindowStart = now;
        sOverloadSlowCount = 0;
    } else {
        if (gap > 1 && gap < 30) {
            sOverloadSlowCount++;
        }

        if (now - sOverloadWindowStart >= FIELD_OVERLOAD_WINDOW_VBLANKS) {
            if (sOverloadSlowCount >= FIELD_OVERLOAD_ENTER_SLOW) {
                sOverloadHold = FIELD_OVERLOAD_HOLD_VBLANKS;
            }

            sOverloadWindowStart = now;
            sOverloadSlowCount = 0;
        }
    }

    FieldMap_MeterTick();

    if (gSystem.fps60 && !gSystem.logicTick && sLogicRendered && sOverloadHold == 0 && fieldSystem->unk_04 != NULL && (fieldSystem->unk_C0 & 4) != 0) {
        ov5_021D15F4(fieldSystem);
#if SP_DEBUG_FPS_METER
        sMeterDrawn++;
#endif
    }
}

static void FieldMap_StartRedraw(FieldSystem *fieldSystem)
{
    sRedrawLastVBlank = gSystem.vblankIsrCounter;
    sLogicRendered = FALSE;
    sOverloadHold = 0;
    sOverloadSlowCount = 0;
    sOverloadWindowStart = gSystem.vblankIsrCounter;
    SetFps60Mode(TRUE);
    sFieldRedrawTask = SysTask_Start(FieldMap_RedrawTask, fieldSystem, 0xFFFF);
    SysTask_SetTickDiv(sFieldRedrawTask, 1);
    FieldMap_MeterStart(fieldSystem);
}

static void FieldMap_Start60(FieldSystem *fieldSystem)
{
    if (sFieldRedrawTask != NULL || CommSys_IsInitialized() || gSystem.fps60 || FieldMap_InDistortionWorld(fieldSystem) == TRUE || fieldSystem->mapLoadType == MAP_LOAD_TYPE_UNDERGROUND) {
        return;
    }

    FieldMap_StartRedraw(fieldSystem);
}

void FieldMap_StartUnderground60(FieldSystem *fieldSystem)
{
    if (sFieldRedrawTask != NULL || gSystem.fps60 || fieldSystem->mapLoadType != MAP_LOAD_TYPE_UNDERGROUND || !fieldSystem->runningFieldMap) {
        return;
    }

    FieldMap_StartRedraw(fieldSystem);
}

static void FieldMap_Stop60(void)
{
    if (sFieldRedrawTask != NULL) {
        FieldMap_MeterStop();
        SysTask_Done(sFieldRedrawTask);
        sFieldRedrawTask = NULL;
        SetFps60Mode(FALSE);
        Easy3D_SetInterpolation(EASY3D_INTERP_OFF);
    }
}
#else
#define FieldMap_BeginInterpolation(fieldSystem)
#define FieldMap_EndInterpolation(fieldSystem)
#define FieldMap_Start60(fieldSystem)
#define FieldMap_Stop60()

void FieldMap_StartUnderground60(FieldSystem *fieldSystem)
{
}
#endif

static BOOL FieldMap_Init(ApplicationManager *appMan, int *state)
{
    FieldSystem *fieldSystem;
    BOOL ret = FALSE;

    fieldSystem = ApplicationManager_Args(appMan);

    switch (*state) {
    case FIELD_MAP_INIT_STATE_RESET:
        SetVBlankCallback(NULL, NULL);
        DisableHBlank();

        G2_BlendNone();
        G2S_BlendNone();

        ResetVisibleHardwareWindows(DS_SCREEN_MAIN);
        ResetVisibleHardwareWindows(DS_SCREEN_SUB);
        ov5_021D173C(fieldSystem);
        FieldMapChange_Set3DDisplay(fieldSystem);

        if (fieldSystem->mapLoadMode->loadExtOverlay) {
            Overlay_LoadByID(FS_OVERLAY_ID(overlay6), OVERLAY_LOAD_ASYNC);

            switch (FieldMap_GetExtOverlayForActiveDynMapFeatures(fieldSystem)) {
            case FIELD_EXTENSION_OVERLAY_GYM:
                Overlay_LoadByID(FS_OVERLAY_ID(gym_features), OVERLAY_LOAD_ASYNC);
                break;

            case FIELD_EXTENSION_OVERLAY_GENERIC:
                Overlay_LoadByID(FS_OVERLAY_ID(overlay7), OVERLAY_LOAD_ASYNC);
                break;

            case FIELD_EXTENSION_OVERLAY_DISTORTION_WORLD:
                Overlay_LoadByID(FS_OVERLAY_ID(overlay9), OVERLAY_LOAD_ASYNC);
                break;
            }
        }

        Heap_Create(HEAP_ID_APPLICATION, HEAP_ID_FIELD1, fieldSystem->mapLoadMode->unk_04);
        GF_ASSERT(fieldSystem->unk_04 == NULL);

        fieldSystem->unk_04 = Heap_Alloc(HEAP_ID_FIELD1, sizeof(FieldSystem_sub2));
        MI_CpuClear8(fieldSystem->unk_04, sizeof(FieldSystem_sub2));
        fieldSystem->unk_04->unk_04 = ov5_021D1A94(fieldSystem, HEAP_ID_FIELD1, 8);

        ov5_021D1414();

        VramTransfer_New(128, HEAP_ID_FIELD1);
        BillboardLists_Create(4, HEAP_ID_FIELD1);
        Easy3D_Init(HEAP_ID_FIELD1);

        ov5_021D15B4();
        ov5_021D154C();

        GXLayers_SwapDisplay();
        fieldSystem->bgConfig = BgConfig_New(HEAP_ID_FIELD1);
        BgConfig_Init(fieldSystem->bgConfig);
        FieldMessage_LoadTextPalettes(PAL_LOAD_MAIN_BG, TRUE);
        FieldSystem_RunInitScript(fieldSystem, INIT_SCRIPT_ON_LOAD);
        break;
    case FIELD_MAP_INIT_STATE_LOAD:
        InitGraphicsAndManagers(fieldSystem);
        AreaDataManager_Load(fieldSystem->areaDataManager);

        fieldSystem->mapPropManager = MapPropManager_New(HEAP_ID_FIELD1);

        SecretBase_LoadProps(fieldSystem);
        FieldSystem_InitLandManager(fieldSystem);
        ov5_021D1878(fieldSystem);
        ov5_021D1968(fieldSystem);

        if (fieldSystem->unk_04->unk_0C != NULL) {
            u16 weather = FieldOverworldState_GetWeather(SaveData_GetFieldOverworldState(fieldSystem->saveData));
            ov5_021D5F24(fieldSystem->unk_04->unk_0C, weather);
        }

        FieldBGM_PlayEffectiveForMapHeader(fieldSystem, fieldSystem->location->mapHeaderID);
        FieldSystem_RunInitScript(fieldSystem, INIT_SCRIPT_ON_RESUME);

        fieldSystem->unk_04->hBlankSystem = HBlankSystem_New(HEAP_ID_FIELD1);
        HBlankSystem_Start(fieldSystem->unk_04->hBlankSystem);
        fieldSystem->unk_04->unk_20 = ov5_021EF4BC(HEAP_ID_FIELD1, fieldSystem->unk_04->hBlankSystem);
        break;
    case FIELD_MAP_INIT_STATE_BOTTOM_SCREEN:
        FieldSystem_InitBottomScreen(fieldSystem);
        break;
    case FIELD_MAP_INIT_STATE_DONE:
        if (FieldSystem_IsBottomScreenRunningDummy(fieldSystem)) {
            fieldSystem->runningFieldMap = TRUE;
            FieldMap_Start60(fieldSystem);
            ret = TRUE;
        }
        break;
    }

    (*state)++;
    return ret;
}

static BOOL FieldMap_Main(ApplicationManager *appMan, int *param1)
{
    FieldSystem *fieldSystem = ApplicationManager_Args(appMan);

    LPROF_BEGIN(loc);
    if (FieldSystem_UpdateLocationToPlayerPosition(fieldSystem)) {
        BerryPatches_UpdateGrowthStates(fieldSystem);
        ov5_021D13B4(fieldSystem);
        FieldSystem_SendPoketchEvent(fieldSystem, POKETCH_EVENT_PLAYER_MOVED, 1);

        FieldMap_ChangeZone(fieldSystem);
    }
    LPROF_END(loc, 0);

    ov5_021D134C(fieldSystem, fieldSystem->unk_C0);

    if (fieldSystem->runningFieldMap) {
        return FALSE;
    } else {
        return TRUE;
    }
}

static BOOL FieldMap_Exit(ApplicationManager *appMan, int *param1)
{
    FieldSystem *fieldSystem = ApplicationManager_Args(appMan);
    LandDataManager_Tick(fieldSystem, fieldSystem->landDataMan);

    switch (*param1) {
    case 0:
        FieldMap_Stop60();
        DynamicMapFeatures_Free(fieldSystem);
        LandDataManager_ForgetTrackedTarget(fieldSystem->landDataMan);

        fieldSystem->location->x = PlayerAvatar_GetXPos(fieldSystem->playerAvatar);
        fieldSystem->location->z = PlayerAvatar_GetZPos(fieldSystem->playerAvatar);
        fieldSystem->location->faceDirection = PlayerAvatar_GetFacingDir(fieldSystem->playerAvatar);

        DynamicTerrainHeightManager_Free(fieldSystem->dynamicTerrainHeightMan);

        {
            GF_ASSERT(fieldSystem->mapPropAnimMan != 0);
            LandDataManager_End(fieldSystem->landDataMan);
        }

        MapPropAnimationManager_UnloadAllAnimations(fieldSystem->mapPropAnimMan);
        MapPropAnimationManager_Free(fieldSystem->mapPropAnimMan);
        MapPropOneShotAnimationManager_Free(&fieldSystem->mapPropOneShotAnimMan);
        TextureResourceManager_FreeAllSlots(fieldSystem->unk_04->unk_10);
        TextureResourceManager_Destroy(fieldSystem->unk_04->unk_10);

        fieldSystem->unk_04->unk_10 = NULL;

        sub_02061BF0(fieldSystem->mapObjMan);
        ov5_021ECC78(fieldSystem->mapObjMan);

        MapObjectMan_StopAllMovement(fieldSystem->mapObjMan);
        FieldEffectManager_Free(fieldSystem->fieldEffMan);

        MapObjectsToPreload_Free(fieldSystem->mapObjectsToPreload);
        fieldSystem->mapObjectsToPreload = NULL;
        MapPropManager_Free(fieldSystem->mapPropManager);

        (*param1)++;
        break;
    case 1:
        if (LandDataManager_HasEnded(fieldSystem->landDataMan) == TRUE) {
            AreaDataManager_Free(&fieldSystem->areaDataManager);
            LandDataManager_FreeNARCAndLoadedMapBuffers(fieldSystem->landDataMan);
            HoneyTree_FreeShakeData(&fieldSystem->unk_A8);
            FieldCamera_Delete(fieldSystem);
            AreaLightManager_Free(&fieldSystem->areaLightMan);
            Signpost_Free(fieldSystem->signpost);
            MapNamePopUp_Destroy(fieldSystem->unk_04->mapPopup);

            if (fieldSystem->unk_04->unk_0C != NULL) {
                ov5_021D5EF8(fieldSystem->unk_04->unk_0C);
            }

            ov5_021EF4F8(fieldSystem->unk_04->unk_20);
            HBlankSystem_Delete(fieldSystem->unk_04->hBlankSystem);
            BerryPatchManager_Free(fieldSystem->unk_04->berryPatchManager);
            FogManager_Free(&fieldSystem->fogMan);
            ModelAttributes_Free(&fieldSystem->areaModelAttrs);
            ov5_021D1570();
            ov5_021D1524(fieldSystem->bgConfig);
            FieldSystem_EndBottomScreen(fieldSystem);
            (*param1)++;
        }
        break;
    case 2:
        if (FieldSystem_IsBottomScreenDone(fieldSystem)) {
            ov5_021D15E8();
            BillboardLists_Delete();
            VramTransfer_Free();
            Easy3D_Shutdown();
            ov5_021D1AE4(fieldSystem->unk_04->unk_04);
            SetVBlankCallback(NULL, NULL);
            Heap_Free(fieldSystem->bgConfig);
            Heap_Free(fieldSystem->unk_04);

            fieldSystem->unk_04 = NULL;

            Heap_Destroy(HEAP_ID_FIELD1);

            if (fieldSystem->mapLoadMode->loadExtOverlay) {
                Overlay_UnloadByID(FS_OVERLAY_ID(overlay6));
                Overlay_UnloadByID(FS_OVERLAY_ID(gym_features));
                Overlay_UnloadByID(FS_OVERLAY_ID(overlay7));
                Overlay_UnloadByID(FS_OVERLAY_ID(overlay9));
            }

            if (fieldSystem->mapLoadType == MAP_LOAD_TYPE_OVERWORLD && gSystem.whichScreenIs3D != DS_SCREEN_MAIN) {
                gSystem.whichScreenIs3D = DS_SCREEN_MAIN;
                GXLayers_SwapDisplay();
            }

            return TRUE;
        }
        break;
    }

    return FALSE;
}

const ApplicationManagerTemplate gFieldMapTemplate = {
    FieldMap_Init,
    FieldMap_Main,
    FieldMap_Exit,
    0xffffffff
};

static enum FieldExtensionOverlay FieldMap_GetExtOverlayForActiveDynMapFeatures(FieldSystem *fieldSystem)
{
    PersistedMapFeatures *persistedMapFeatures = MiscSaveBlock_GetPersistedMapFeatures(FieldSystem_GetSaveData(fieldSystem));
    int id = PersistedMapFeatures_GetID(persistedMapFeatures);

    if (id == DYNAMIC_MAP_FEATURES_NONE) {
        return FIELD_EXTENSION_OVERLAY_GENERIC;
    } else if (id == DYNAMIC_MAP_FEATURES_DISTORTION_WORLD) {
        return FIELD_EXTENSION_OVERLAY_DISTORTION_WORLD;
    }

    return FIELD_EXTENSION_OVERLAY_GYM;
}

static BOOL FieldSystem_UpdateLocationToPlayerPosition(FieldSystem *fieldSystem)
{
    int x = PlayerAvatar_GetXPos(fieldSystem->playerAvatar);
    int z = PlayerAvatar_GetZPos(fieldSystem->playerAvatar);

    if ((x != fieldSystem->location->x) || (z != fieldSystem->location->z)) {
        fieldSystem->location->x = x;
        fieldSystem->location->z = z;
        return TRUE;
    } else {
        return FALSE;
    }
}

static BOOL FieldMap_ChangeZone(FieldSystem *fieldSystem)
{
    if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
        return FALSE;
    }

    int x = (PlayerAvatar_GetXPos(fieldSystem->playerAvatar) - LandDataManager_GetOffsetTileX(fieldSystem->landDataMan)) / MAP_TILES_COUNT_X;
    int y = (PlayerAvatar_GetZPos(fieldSystem->playerAvatar) - LandDataManager_GetOffsetTileZ(fieldSystem->landDataMan)) / MAP_TILES_COUNT_Z;

    enum MapHeaderID newMapHeaderID = MapMatrix_GetMapHeaderIDAtCoords(fieldSystem->mapMatrix, x, y);
    enum MapHeaderID oldMapHeaderID = fieldSystem->location->mapHeaderID;
    if (newMapHeaderID == oldMapHeaderID) {
        return FALSE;
    }

    FieldOverworldState *fieldState = SaveData_GetFieldOverworldState(fieldSystem->saveData);

    fieldSystem->location->mapHeaderID = newMapHeaderID;

    MapHeaderData_Load(fieldSystem, newMapHeaderID);
    FieldMapChange_UpdateGameData(fieldSystem, 1);

    int objEventCount = MapHeaderData_GetNumObjectEvents(fieldSystem);
    const ObjectEvent *objEventList = MapHeaderData_GetObjectEvents(fieldSystem);

    sub_0206184C(fieldSystem->mapObjMan, oldMapHeaderID, newMapHeaderID, objEventCount, objEventList);

    RadarChain_Clear(fieldSystem->chain);
    FieldBGM_TryFadeOut(fieldSystem, FieldBGM_GetEffective(fieldSystem, fieldSystem->location->mapHeaderID), 1);
    sub_0203A418(fieldSystem);

    if (fieldSystem->unk_04->unk_0C != NULL) {
        ov5_021D5F7C(
            fieldSystem->unk_04->unk_0C, FieldOverworldState_GetWeather(fieldState));
    }

    int oldMapLabelTextID = MapHeader_GetMapLabelTextID(oldMapHeaderID);
    int newMapLabelTextID = MapHeader_GetMapLabelTextID(newMapHeaderID);
    int mapLabelWindowID = MapHeader_GetMapLabelWindowID(newMapHeaderID);

    if (oldMapLabelTextID != newMapLabelTextID) {
        if (mapLabelWindowID != 0) {
            mapLabelWindowID--;
        }

        MapNamePopUp_Show(fieldSystem->unk_04->mapPopup, newMapLabelTextID, mapLabelWindowID);
    }

    return TRUE;
}

void FieldMap_ChangeZoneDistortionWorld(FieldSystem *fieldSystem, enum MapHeaderID mapHeaderID)
{
    enum MapHeaderID oldMapHeaderID = fieldSystem->location->mapHeaderID;
    FieldOverworldState *fieldState = SaveData_GetFieldOverworldState(fieldSystem->saveData);

    fieldSystem->location->mapHeaderID = mapHeaderID;

    MapHeaderData_Load(fieldSystem, mapHeaderID);
    FieldMapChange_UpdateGameDataDistortionWorld(fieldSystem, 1);

    u32 objEventCount = MapHeaderData_GetNumObjectEvents(fieldSystem);
    const ObjectEvent *objEventList = MapHeaderData_GetObjectEvents(fieldSystem);

    sub_0206184C(fieldSystem->mapObjMan, oldMapHeaderID, mapHeaderID, objEventCount, objEventList);

    FieldBGM_TryFadeOut(fieldSystem, FieldBGM_GetEffective(fieldSystem, fieldSystem->location->mapHeaderID), 1);
    sub_0203A418(fieldSystem);

    if (fieldSystem->unk_04->unk_0C != NULL) {
        ov5_021D5F7C(fieldSystem->unk_04->unk_0C, FieldOverworldState_GetWeather(fieldState));
    }
}

static void ov5_021D134C(FieldSystem *fieldSystem, u8 param1)
{
    LPROF_BEGIN(a);
    if (FieldSystem_IsRunningTask(fieldSystem) == 0) {
        sub_020559DC(fieldSystem);
    }
    LPROF_END(a, 1);

    LPROF_BEGIN(b);
    AreaLightManager_UpdateActiveTemplate(fieldSystem->areaLightMan);
    LPROF_END(b, 2);
    LPROF_BEGIN(c);
    Signpost_DoCurrentCommand(fieldSystem);
    LPROF_END(c, 3);

    LPROF_BEGIN(d);
    if ((param1 & 1) != 0) {
        TextureResourceManager_Free(fieldSystem->unk_04->unk_10);
    }
    LPROF_END(d, 4);

    LPROF_BEGIN(e);
    if ((param1 & 8) != 0) {
        MapPropAnimationManager_AdvanceAnimations(fieldSystem->mapPropAnimMan);
    }
    LPROF_END(e, 5);

    if ((param1 & 2) != 0) {
#if SP_DEBUG_PROFILE
        u64 landStart = OS_GetTick();
#endif
        LandDataManager_Tick(fieldSystem, fieldSystem->landDataMan);
#if SP_DEBUG_PROFILE
        gFrameProfile.logicParts[6] += (u32)(OS_GetTick() - landStart);
        {
            u32 landTicks = (u32)(OS_GetTick() - landStart);
            gFrameProfile.landTickTotal += landTicks;
            if (landTicks > gFrameProfile.landTickMax) {
                gFrameProfile.landTickMax = landTicks;
            }
        }
#endif

        if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
            DistWorld_TickInactiveFloor(fieldSystem);
        }
    }

    LPROF_BEGIN(r);
    if ((param1 & 4) != 0) {
        ov5_021D15F4(fieldSystem);
    }
    LPROF_END(r, 7);
}

static void ov5_021D13B4(FieldSystem *fieldSystem)
{
    if (MapHeader_IsOnMainMatrix(fieldSystem->location->mapHeaderID) == 0) {
        return;
    }

    OverworldMapHistory *mapHistory = FieldOverworldState_GetMapHistory(SaveData_GetFieldOverworldState(fieldSystem->saveData));
    int mapX = (PlayerAvatar_GetXPos(fieldSystem->playerAvatar) - LandDataManager_GetOffsetTileX(fieldSystem->landDataMan)) / MAP_TILES_COUNT_X;
    int mapZ = (PlayerAvatar_GetZPos(fieldSystem->playerAvatar) - LandDataManager_GetOffsetTileZ(fieldSystem->landDataMan)) / MAP_TILES_COUNT_Z;
    int faceDirection = PlayerAvatar_GetFacingDir(fieldSystem->playerAvatar);

    OverworldMapHistory_Push(mapHistory, mapX, mapZ, faceDirection);
}

static void ov5_021D1414(void)
{
    GXBanks v0 = {
        GX_VRAM_BG_128_C,
        GX_VRAM_BGEXTPLTT_NONE,
        GX_VRAM_SUB_BG_32_H,
        GX_VRAM_SUB_BGEXTPLTT_NONE,
        GX_VRAM_OBJ_32_FG,
        GX_VRAM_OBJEXTPLTT_NONE,
        GX_VRAM_SUB_OBJ_16_I,
        GX_VRAM_SUB_OBJEXTPLTT_NONE,
        GX_VRAM_TEX_01_AB,
        GX_VRAM_TEXPLTT_0123_E
    };

    GXLayers_SetBanks(&v0);
}

void ov5_021D1434(BgConfig *bgl)
{
    BgConfig_Init(bgl);
}

void ov5_021D143C(BgConfig *bgl)
{
    ov5_021D1524(bgl);
}

static void BgConfig_Init(BgConfig *bgl)
{
    {
        GraphicsModes v0 = {
            GX_DISPMODE_GRAPHICS,
            GX_BGMODE_0,
            GX_BGMODE_0,
            GX_BG0_AS_3D
        };

        SetAllGraphicsModes(&v0);
    }

    {
        BgTemplate v1 = {
            .x = 0,
            .y = 0,
            .bufferSize = 0x800,
            .baseTile = 0,
            .screenSize = BG_SCREEN_SIZE_256x256,
            .colorMode = GX_BG_COLORMODE_16,
            .screenBase = GX_BG_SCRBASE_0x0000,
            .charBase = GX_BG_CHARBASE_0x10000,
            .bgExtPltt = GX_BG_EXTPLTT_01,
            .priority = 3,
            .areaOver = 0,
            .mosaic = FALSE,
        };

        Bg_InitFromTemplate(bgl, BG_LAYER_MAIN_1, &v1, 0);
        Bg_ClearTilesRange(BG_LAYER_MAIN_1, 32, 0, HEAP_ID_FIELD1);
        Bg_ClearTilemap(bgl, BG_LAYER_MAIN_1);
    }

    {
        BgTemplate v2 = {
            .x = 0,
            .y = 0,
            .bufferSize = 0x800,
            .baseTile = 0,
            .screenSize = BG_SCREEN_SIZE_256x256,
            .colorMode = GX_BG_COLORMODE_16,
            .screenBase = GX_BG_SCRBASE_0x0800,
            .charBase = GX_BG_CHARBASE_0x14000,
            .bgExtPltt = GX_BG_EXTPLTT_23,
            .priority = 3,
            .areaOver = 0,
            .mosaic = FALSE,
        };

        Bg_InitFromTemplate(bgl, BG_LAYER_MAIN_2, &v2, 0);
        Bg_ClearTilesRange(BG_LAYER_MAIN_2, 32, 0, HEAP_ID_FIELD1);
        Bg_ClearTilemap(bgl, BG_LAYER_MAIN_2);
    }
    {
        BgTemplate v3 = {
            .x = 0,
            .y = 0,
            .bufferSize = 0x800,
            .baseTile = 0,
            .screenSize = BG_SCREEN_SIZE_256x256,
            .colorMode = GX_BG_COLORMODE_16,
            .screenBase = GX_BG_SCRBASE_0x1000,
            .charBase = GX_BG_CHARBASE_0x08000,
            .bgExtPltt = GX_BG_EXTPLTT_23,
            .priority = 0,
            .areaOver = 0,
            .mosaic = FALSE,
        };

        Bg_InitFromTemplate(bgl, BG_LAYER_MAIN_3, &v3, 0);
        Bg_ClearTilesRange(BG_LAYER_MAIN_3, 32, 0, HEAP_ID_FIELD1);
        Bg_ClearTilemap(bgl, BG_LAYER_MAIN_3);
    }

    {
        u16 v4 = 0x0;

        DC_FlushRange((void *)v4, 2);
        GX_LoadBGPltt(&v4, 0, 2);
    }
}

static void ov5_021D1524(BgConfig *bgl)
{
    GXLayers_EngineAToggleLayers(GX_PLANEMASK_BG0 | GX_PLANEMASK_BG1 | GX_PLANEMASK_BG2 | GX_PLANEMASK_BG3, 0);
    Bg_FreeTilemapBuffer(bgl, BG_LAYER_MAIN_1);
    Bg_FreeTilemapBuffer(bgl, BG_LAYER_MAIN_2);
    Bg_FreeTilemapBuffer(bgl, BG_LAYER_MAIN_3);
}

static void ov5_021D154C(void)
{
    NNS_G2dInitOamManagerModule();
    RenderOam_Init(0, 124, 0, 31, 0, 124, 0, 31, 4);
}

static void ov5_021D1570(void)
{
    RenderOam_Free();
}

static void FieldMap_InitModelAttributes(ModelAttributes *modelAttrs)
{
    ModelAttributes_SetPolygonMode(modelAttrs, GX_POLYGONMODE_MODULATE, FALSE);
    ModelAttributes_SetCullMode(modelAttrs, GX_CULL_BACK, FALSE);
    ModelAttributes_SetAlpha(modelAttrs, 31, FALSE);
    ModelAttributes_SetMiscAttrEnabled(modelAttrs, GX_POLYGON_ATTR_MISC_FOG, TRUE, FALSE);
    ModelAttributes_ApplyGlobal(modelAttrs, MODEL_ATTRIBUTES_LAST_BIT);
}

void ov5_021D15B4(void)
{
    {
        CharTransferTemplate v0 = {
            20, 0x8000, 0x4000, 4
        };

        CharTransfer_InitWithVramModes(&v0, GX_OBJVRAMMODE_CHAR_1D_32K, GX_OBJVRAMMODE_CHAR_1D_32K);
    }

    PlttTransfer_Init(20, HEAP_ID_FIELD1);
    CharTransfer_ClearBuffers();
    PlttTransfer_Clear();
}

void ov5_021D15E8(void)
{
    CharTransfer_Free();
    PlttTransfer_Free();
}

static void ov5_021D15F4(FieldSystem *fieldSystem)
{
    MtxFx44 v0, v1;
    FPROF_BEGIN();

    FieldMap_BeginInterpolation(fieldSystem);
    G3_ResetG3X();

    if (fieldSystem->unk_20 == 1) {
        if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
            DistWorld_UpdateCameraAngle(fieldSystem);
        }

        Camera_ComputeViewMatrixWithRoll();
    } else {
        Camera_ComputeViewMatrix();
    }

    FPROF_NEXT(0);
    PokeRadar_ClearIfAllOutOfView(fieldSystem);
    FPROF_NEXT(1);
    LandDataManager_RenderLoadedMaps(fieldSystem->landDataMan, fieldSystem->areaModelAttrs);
    FPROF_NEXT(2);

    if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
        DistWorld_RenderInactiveFloor(fieldSystem);
    }

    MapPropManager_Render2(fieldSystem->mapPropManager, fieldSystem->areaDataManager);
    FPROF_NEXT(3);

    {
        const MtxFx44 *v2;

        v2 = NNS_G3dGlbGetProjectionMtx();
        v0 = *v2;
        v1 = v0;
        v1._32 += FX_Mul(v1._22, 4 * FX32_ONE);

        NNS_G3dGlbSetProjectionMtx(&v1);
        NNS_G3dGlbFlush();
    }

    FieldEffectManager_Render(fieldSystem->fieldEffMan);
    FPROF_NEXT(4);
    BillboardLists_Draw();
    FPROF_NEXT(5);

    if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
        DistWorld_ApplyGiratinaSpritePalette(fieldSystem);
    }

    {
        NNS_G3dGlbSetProjectionMtx(&v0);
        NNS_G3dGlbFlush();
    }

    ov5_021D1B18(fieldSystem->unk_04->unk_04);
    G3_RequestSwapBuffers(GX_SORTMODE_AUTO, gBufferMode);
    FieldMap_EndInterpolation(fieldSystem);
#if SP_OVERWORLD_60FPS
    if (gSystem.logicTick) {
        sLogicRendered = TRUE;
    }
#endif
    FPROF_END(6);
}

void ov5_021D16F4(FieldSystem *fieldSystem, BOOL param1)
{
    if (param1 == 1) {
        fieldSystem->unk_C0 |= 4;
    } else {
        fieldSystem->unk_C0 &= ~4;
    }
}

void ov5_021D1718(FieldSystem *fieldSystem, BOOL param1)
{
    if (param1 == 1) {
        fieldSystem->unk_C0 |= 1;
    } else {
        fieldSystem->unk_C0 &= ~1;
    }
}

static void ov5_021D173C(FieldSystem *fieldSystem)
{
    fieldSystem->unk_C0 = (8 | 1 | 2 | 4);
}

void FieldMap_FadeScreen(const u8 fadeInOrOut)
{
    if (fadeInOrOut == FADE_TYPE_BRIGHTNESS_IN) {
        StartScreenFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_IN, FADE_TYPE_BRIGHTNESS_IN, COLOR_BLACK, 6, 1, HEAP_ID_FIELD1);
    } else if (fadeInOrOut == FADE_TYPE_BRIGHTNESS_OUT) {
        StartScreenFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_OUT, FADE_TYPE_BRIGHTNESS_OUT, COLOR_BLACK, 6, 1, HEAP_ID_FIELD1);
    } else {
        GF_ASSERT(FALSE);
    }
}

static void InitGraphicsAndManagers(FieldSystem *fieldSystem)
{
    GXLayers_EngineAToggleLayers(GX_PLANEMASK_BG0, 0);
    G3_SwapBuffers(GX_SORTMODE_AUTO, gBufferMode);

    fieldSystem->mapPropAnimMan = MapPropAnimationManager_New();
    fieldSystem->mapPropOneShotAnimMan = MapPropOneShotAnimationManager_New();

    u16 areaDataArchiveID = MapHeader_GetAreaDataArchiveID(fieldSystem->location->mapHeaderID);
    fieldSystem->areaDataManager = AreaDataManager_Alloc(areaDataArchiveID, fieldSystem->mapPropAnimMan);
    u16 preloadedMapObjectsArchiveID = MapHeader_GetPreloadedMapObjectsArchiveID(fieldSystem->location->mapHeaderID);

    GF_ASSERT(fieldSystem->mapObjectsToPreload == NULL);
    fieldSystem->mapObjectsToPreload = FetchMapObjectsToPreload(HEAP_ID_FIELD1, preloadedMapObjectsArchiveID);
}

static void FieldSystem_InitLandManager(FieldSystem *fieldSystem)
{
    fieldSystem->landDataMan = LandDataManager_New(fieldSystem->mapMatrix, fieldSystem->areaDataManager, fieldSystem->mapPropAnimMan, fieldSystem->skipMapAttributes);

    if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
        int v0 = 0, v1 = 0, v2 = 0;

        DistWorld_LoadFloorOffsets(fieldSystem->location->mapHeaderID, &v0, &v1, &v2);
        LandDataManager_DistortionWorldSetOffsets(fieldSystem->landDataMan, v0, v1, v2);
        LandDataManager_SetInDistortionWorld(fieldSystem->landDataMan, TRUE);
        LandDataManager_SetSkipMapProps(fieldSystem->landDataMan, TRUE);
    }

    fieldSystem->dynamicTerrainHeightMan = DynamicTerrainHeightManager_New(8, HEAP_ID_FIELD1);
    fieldSystem->unk_A8 = HoneyTree_ShakeDataInit();

    if (fieldSystem->mapLoadType == MAP_LOAD_TYPE_OVERWORLD) {
        LandDataManager_SetMapLoadedCallback(fieldSystem->landDataMan, ov5_021F0030, fieldSystem);
    }

    LandDataManager_InitialLoad(fieldSystem->landDataMan, fieldSystem->location->x, fieldSystem->location->z);
}

static void ov5_021D1878(FieldSystem *fieldSystem)
{
    fieldSystem->fieldEffMan = FieldEffectManager_New(fieldSystem, FIELD_EFFECT_RENDERER_COUNT, HEAP_ID_FIELD1);

    {
        int v0 = 80;

        if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
            v0 = 112;
        }

        FieldEffectManager_InitAnimManagerList(fieldSystem->fieldEffMan, v0);
    }

    ov5_021DF488(fieldSystem->fieldEffMan, HEAP_ID_FIELD1, 32, 32, 32, 32, 0x500 * (32 / 2), 0x80 * (32 / 2), 0x800 * 32);

    if ((fieldSystem->mapLoadType == MAP_LOAD_TYPE_UNDERGROUND) || (fieldSystem->mapLoadType == MAP_LOAD_TYPE_UNION)) {
        MapObjectMan_SetEndMovement(fieldSystem->mapObjMan, 0);
    }

    {
        const u32 *v1;

        if (fieldSystem->mapLoadType == MAP_LOAD_TYPE_UNDERGROUND) {
            v1 = sUndergroundFieldEffectRenderers;
        } else {
            if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
                v1 = sDistWorldFieldEffectRenderers;
            } else {
                v1 = sDefaultFieldEffectRenderers;
            }
        }

        FieldEffectManager_InitRenderers(fieldSystem->fieldEffMan, v1);
    }

    {
        int v2 = 10;

        if (fieldSystem->mapLoadType == MAP_LOAD_TYPE_UNION) {
            v2 = 5;
        }

        ov5_021ECC20(fieldSystem->mapObjMan, 32, MapObjectsToPreload_GetCount(fieldSystem->mapObjectsToPreload) + 3, MapObjectsToPreload_GetIDs(fieldSystem->mapObjectsToPreload), v2);
    }

    FieldEffect_InitRenderObject(fieldSystem->fieldEffMan);

    {
        PersistedMapFeatures *v3 = MiscSaveBlock_GetPersistedMapFeatures(FieldSystem_GetSaveData(fieldSystem));
        int v4 = PersistedMapFeatures_GetID(v3);

        PlayerAvatar_InitMapFeatures(fieldSystem->playerAvatar, v4);
    }

    sub_02061C48(fieldSystem->mapObjMan);
    CommPlayerMan_ForcePos();
    sub_02062C3C(fieldSystem->mapObjMan);
    LandDataManager_TrackTarget(PlayerAvatar_GetPos(fieldSystem->playerAvatar), fieldSystem->landDataMan);

    fieldSystem->unk_04->berryPatchManager = BerryPatchManager_New(fieldSystem, HEAP_ID_FIELD1);
}

static void ov5_021D1968(FieldSystem *fieldSystem)
{
    GXLayers_EngineAToggleLayers(GX_PLANEMASK_BG0, 1);
    GXLayers_TurnBothDispOn();
    fieldSystem->areaModelAttrs = ModelAttributes_New();
    FieldMap_InitModelAttributes(fieldSystem->areaModelAttrs);
    fieldSystem->fogMan = FogManager_New();

    {
        int v0 = FieldOverworldState_GetCameraType(SaveData_GetFieldOverworldState(fieldSystem->saveData));
        FieldCamera_Create(PlayerAvatar_GetPos(fieldSystem->playerAvatar), fieldSystem, v0, 1);
    }

    fieldSystem->areaLightMan = AreaLightManager_New(fieldSystem->areaModelAttrs, AreaDataManager_GetAreaLightArchiveID(fieldSystem->areaDataManager));

    if (FieldMap_InDistortionWorld(fieldSystem) == TRUE) {
        fieldSystem->unk_04->unk_0C = NULL;
    } else {
        fieldSystem->unk_04->unk_0C = ov5_021D5EB8(fieldSystem);
    }

    fieldSystem->unk_04->mapPopup = MapNamePopUp_Create(fieldSystem->bgConfig);
    fieldSystem->signpost = Signpost_Init(HEAP_ID_FIELD1);
    fieldSystem->unk_04->unk_10 = TextureResourceManager_Create();

    TextureResourceManager_LoadTexture(fieldSystem->unk_04->unk_10, AreaDataManager_GetMapTexture(fieldSystem->areaDataManager));
    DynamicMapFeatures_Init(fieldSystem);
    ov5_021EE7C0(fieldSystem);
    SetVBlankCallback(fieldmap, fieldSystem);
}

static MapObjectsToPreload *FetchMapObjectsToPreload(enum HeapID heapID, int memberID)
{
    int i;
    MapObjectsToPreload *result = Heap_Alloc(heapID, sizeof(*result));
    u16 *mapObjectsToPreload = NARC_AllocAtEndAndReadWholeMemberByIndexPair(NARC_INDEX_FIELDDATA__MM_LIST__MOVE_MODEL_LIST, memberID, heapID);

    for (i = 0; i < MAX_MAP_OBJECTS_TO_PRELOAD; i++) {
        result->ids[i] = MAP_OBJECT_PRELOAD_SENTINEL;
    }

    for (i = 0; i < MAX_MAP_OBJECTS_TO_PRELOAD; i++) {
        result->ids[i] = mapObjectsToPreload[i];

        if (mapObjectsToPreload[i] == MAP_OBJECT_PRELOAD_SENTINEL) {
            break;
        }
    }

    result->count = i;
    Heap_Free(mapObjectsToPreload);
    return result;
}

static const int *MapObjectsToPreload_GetIDs(const MapObjectsToPreload *mapObjectsToPreload)
{
    return mapObjectsToPreload->ids;
}

static int MapObjectsToPreload_GetCount(const MapObjectsToPreload *mapObjectsToPreload)
{
    return mapObjectsToPreload->count;
}

static void MapObjectsToPreload_Free(MapObjectsToPreload *mapObjectsToPreload)
{
    Heap_Free(mapObjectsToPreload);
}

static BOOL FieldMap_InDistortionWorld(FieldSystem *fieldSystem)
{
    PersistedMapFeatures *v0 = MiscSaveBlock_GetPersistedMapFeatures(FieldSystem_GetSaveData(fieldSystem));
    int v1 = PersistedMapFeatures_GetID(v0);

    if (v1 == DYNAMIC_MAP_FEATURES_DISTORTION_WORLD) {
        return TRUE;
    }

    return FALSE;
}
