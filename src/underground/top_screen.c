#include "underground/top_screen.h"

#include <nitro.h>
#include <string.h>

#include "constants/charcode.h"

#include "constants/field/map_load.h"
#include "generated/vars_flags.h"

#include "field/field_system.h"
#include "underground/manager.h"
#include "underground/struct_underground_top_screen_context_decl.h"

#include "bg_window.h"
#include "comm_player_manager.h"
#include "communication_system.h"
#include "field_map_change.h"
#include "field_message.h"
#include "graphics.h"
#include "gx_layers.h"
#include "heap.h"
#include "map_object_move.h"
#include "math_util.h"
#include "narc.h"
#include "player_avatar.h"
#include "render_window.h"
#include "screen_fade.h"
#include "sound_playback.h"
#include "sprite.h"
#include "sprite_resource.h"
#include "sprite_transfer.h"
#include "sprite_util.h"
#include "string_gf.h"
#include "sys_task_extensions.h"
#include "sys_task_manager.h"
#include "system.h"
#include "text.h"
#include "vars_flags.h"

#include "res/graphics/trap_effects/trap_effects.naix"
#include "res/graphics/underground_top_screen/underground_top_screen.naix"

#define MAX_QUEUE_SIZE 32

#define MAP_MIN_X (TILE_WIDTH_PIXELS * 7 + 4)
#define MAP_MIN_Y (TILE_HEIGHT_PIXELS + 1)

#define MAP_WIDTH  (TILE_WIDTH_PIXELS * 17 + 2)
#define MAP_HEIGHT (TILE_HEIGHT_PIXELS * 16)

#define TEMP_STRING_SIZE 80

#define UG_TOP_SCREEN_RESOURCE_ID 1000

#define MAP_TILE_COUNT    832
#define MAP_PALETTE_COUNT 10

#define ZOOM_VIEW_X        8
#define ZOOM_VIEW_Y        0
#define ZOOM_VIEW_WIDTH    240
#define ZOOM_VIEW_HEIGHT   144
#define ZOOM_MAP_TILES     60
#define ZOOM_MAP_PIXELS    (ZOOM_MAP_TILES * TILE_WIDTH_PIXELS)
#define ZOOM_TOGGLE_BUTTON PAD_BUTTON_R

#define ZOOM_INDICATOR_X      25
#define ZOOM_INDICATOR_Y      0
#define ZOOM_INDICATOR_WIDTH  7
#define ZOOM_INDICATOR_HEIGHT 4

static const u16 sZoomInIndicator[ZOOM_INDICATOR_WIDTH * ZOOM_INDICATOR_HEIGHT] = {
    0x0000, 0x5168, 0x5169, 0x516A, 0x516B, 0x0000, 0x0000,
    0x0000, 0x516C, 0x516D, 0x516E, 0x516F, 0x0000, 0x0000,
    0x5170, 0x5171, 0x5172, 0x5173, 0x5174, 0x5175, 0x5176,
    0x5177, 0x5178, 0x5179, 0x517A, 0x517B, 0x517C, 0x517D,
};

static const u16 sZoomOutIndicator[ZOOM_INDICATOR_WIDTH * ZOOM_INDICATOR_HEIGHT] = {
    0x0000, 0x5168, 0x5169, 0x516A, 0x516B, 0x0000, 0x0000,
    0x0000, 0x516C, 0x516D, 0x516E, 0x516F, 0x0000, 0x0000,
    0x517E, 0x517F, 0x5180, 0x5181, 0x5182, 0x5183, 0x5184,
    0x5185, 0x5186, 0x5187, 0x5188, 0x5189, 0x518A, 0x518B,
};

enum TopScreenState {
    TOP_SCREEN_STATE_INIT = 0,
    TOP_SCREEN_STATE_INIT_SPRITES,
    TOP_SCREEN_STATE_FRAME_DELAY,
    TOP_SCREEN_STATE_TOGGLE_LAYERS,
    TOP_SCREEN_STATE_FRAME_DELAY_2,
    TOP_SCREEN_STATE_MAIN,
    TOP_SCREEN_STATE_FINISH_AFTER_TEXT,
    TOP_SCREEN_STATE_CLEANUP,
    TOP_SCREEN_STATE_EXIT,
};

enum MessageState {
    MESSAGE_STATE_FETCH_AND_PRINT = 0,
    MESSAGE_STATE_WAIT_FOR_PRINTER,
    MESSAGE_STATE_WAIT_FOR_NEW_MESSAGE,
};

typedef struct MessageQueue {
    String *queuedLines[MAX_QUEUE_SIZE];
    String *tempString;
    String *tempStringLines[2];
    int endIndex;
    int currentIndex;
    charcode_t tempStringChars[TEMP_STRING_SIZE];
} MessageQueue;

typedef struct PlayerMarkerData {
    int x;
    int z;
    int lifetime;
} PlayerMarkerData;

typedef struct OtherMarkerData {
    int x;
    int z;
    int animID;
    int prevAnimID;
} OtherMarkerData;

struct UndergroundTopScreenContext_t {
    int state;
    CoordinatesInt playerCoords[MAX_CONNECTED_PLAYERS];
    PlayerMarkerData playerMarkers[MAX_CONNECTED_PLAYERS];
    OtherMarkerData otherMarkers[MAX_RADAR_BLIPS + 1];
    FieldSystem *parent;
    BgConfig *bgConfig;
    SpriteList *spriteList;
    G2dRenderer g2dRenderer;
    SpriteResourceCollection *spriteResourceCollection[MAX_SPRITE_RESOURCE_GEN4];
    SpriteResource *spriteResources[MAX_SPRITE_RESOURCE_GEN4];
    SpriteResourcesHeader resourceData;
    Sprite *playerMarkerSprites[MAX_CONNECTED_PLAYERS];
    Sprite *otherMarkerSprites[MAX_RADAR_BLIPS + 1];
    Window window;
    int printerID;
    int messageState;
    int messageTimer;
    MessageQueue messageQueue;
    u16 *zoomMap;
    BOOL zoomed;
    int scrollX;
    int scrollZ;
    int zoomTileX;
    int zoomTileZ;
    BOOL inHideaway;
    BOOL keepBrightness;
    BOOL endRequested;
};

static int positionsDummy[MAX_CONNECTED_PLAYERS][2];

static void UndergroundTopScreen_InitBackgrounds(BgConfig *bgConfig, Window *window, BOOL keepBrightness);
static void UndergroundMap_FetchHideawayPosition(UndergroundTopScreenContext *ctx);
static void UndergroundMap_InitSpriteResources(UndergroundTopScreenContext *ctx);
static void UndergroundMap_FetchPlayerPositions(PlayerAvatar *const playerAvatar, CoordinatesInt playerCoords[], PlayerMarkerData markerData[]);
static void UndergroundMap_InitPlayerPositions(CoordinatesInt playerCoords[], PlayerMarkerData markerData[]);
static void UndergroundMap_DrawPlayerMarkers(UndergroundTopScreenContext *ctx, PlayerMarkerData markerData[], Sprite *sprites[]);
static void UndergroundTopScreen_FreeBackgrounds(BgConfig *bgConfig);
static void UndergroundTopScreen_HandleMessageQueue(BgConfig *unused, Window *window, int *printerID, int *state, int *timer, MessageQueue *queue);
static void MessageQueue_Init(MessageQueue *queue);
static void MessageQueue_Free(MessageQueue *queue);
static BOOL MessageQueue_TryEnqueue(MessageQueue *queue, String *message);
static String *MessageQueue_Dequeue(MessageQueue *queue);
static BOOL MessageQueue_IsEmpty(MessageQueue *queue);
static void UndergroundMap_DrawRadarAndBaseMarkers(UndergroundTopScreenContext *ctx, OtherMarkerData markerData[], Sprite *sprites[]);
static void UndergroundMap_SetZoom(UndergroundTopScreenContext *ctx, BOOL zoomed);
static void UndergroundMap_ShowZoom(UndergroundTopScreenContext *ctx, BOOL zoomed);
static BOOL UndergroundMap_CanShowZoom(void);
static void UndergroundMap_UpdateZoom(UndergroundTopScreenContext *ctx);
static BOOL UndergroundMap_GetMarkerPosition(UndergroundTopScreenContext *ctx, int x, int z, VecFx32 *pos);
static void UndergroundMap_FetchRadarAndBaseInfo(OtherMarkerData markerData[]);

static UndergroundTopScreenContext *sUnused;

static void UndergroundTopScreen_Task(SysTask *sysTask, void *data)
{
    UndergroundTopScreenContext *ctx = data;
    BgConfig *bgConfig = ctx->bgConfig;

    sUnused = ctx;

    switch (ctx->state) {
    case TOP_SCREEN_STATE_INIT:
        UndergroundTopScreen_InitBackgrounds(bgConfig, &ctx->window, ctx->keepBrightness);
        UndergroundMap_InitPlayerPositions(ctx->playerCoords, ctx->playerMarkers);
        MessageQueue_Init(&ctx->messageQueue);
        ctx->zoomMap = NARC_AllocAndReadWholeMemberByIndexPair(NARC_INDEX_DATA__UNDERG_RADAR, zoom_map_bin, HEAP_ID_FIELD1);
        ctx->zoomed = FALSE;
        ctx->scrollX = 0;
        ctx->scrollZ = 0;
        ctx->state++;
        break;
    case TOP_SCREEN_STATE_INIT_SPRITES:
        UndergroundMap_InitSpriteResources(ctx);
        SpriteResourcesHeader_Init(
            &ctx->resourceData,
            UG_TOP_SCREEN_RESOURCE_ID,
            UG_TOP_SCREEN_RESOURCE_ID,
            UG_TOP_SCREEN_RESOURCE_ID,
            UG_TOP_SCREEN_RESOURCE_ID,
            -1,
            -1,
            FALSE,
            0,
            ctx->spriteResourceCollection[SPRITE_RESOURCE_CHAR],
            ctx->spriteResourceCollection[SPRITE_RESOURCE_PLTT],
            ctx->spriteResourceCollection[SPRITE_RESOURCE_CELL],
            ctx->spriteResourceCollection[SPRITE_RESOURCE_ANIM],
            NULL,
            NULL);

        AffineSpriteListTemplate template;

        template.list = ctx->spriteList;
        template.resourceData = &ctx->resourceData;
        template.position.x = FX32_CONST(32);
        template.position.y = FX32_CONST(96) + (HW_LCD_HEIGHT << FX32_SHIFT);
        template.position.z = 0;
        template.affineScale.x = FX32_ONE;
        template.affineScale.y = FX32_ONE;
        template.affineScale.z = FX32_ONE;
        template.affineZRotation = 0;
        template.priority = 0;
        template.vramType = NNS_G2D_VRAM_TYPE_2DSUB;
        template.heapID = HEAP_ID_FIELD1;

        for (int netID = 0; netID < MAX_CONNECTED_PLAYERS; netID++) {
            ctx->playerMarkerSprites[netID] = SpriteList_AddAffine(&template);
            Sprite_SetAnimateFlag(ctx->playerMarkerSprites[netID], TRUE);
            Sprite_SetDrawFlag(ctx->playerMarkerSprites[netID], FALSE);

            // 0 refers to the current player here, not the host
            // the relevant indices are swapped in UndergroundMap_FetchPlayerPositions below
            if (netID == 0) {
                Sprite_SetAnim(ctx->playerMarkerSprites[netID], MARKER_ANIM_CURRENT_PLAYER);
            }
        }

        for (int i = 0; i < MAX_RADAR_BLIPS + 1; i++) {
            ctx->otherMarkerSprites[i] = SpriteList_AddAffine(&template);
            Sprite_SetAnimateFlag(ctx->otherMarkerSprites[i], TRUE);
            Sprite_SetDrawFlag(ctx->otherMarkerSprites[i], FALSE);
            Sprite_SetAnim(ctx->otherMarkerSprites[i], MARKER_ANIM_PINK_DOT_UNUSED); // overwritten before it can be displayed
            ctx->otherMarkers[i].prevAnimID = 0;
        }

        GXLayers_EngineBToggleLayers(GX_PLANEMASK_OBJ, TRUE);
        ctx->state++;
        break;
    case TOP_SCREEN_STATE_FRAME_DELAY:
        ctx->state++;
        break;
    case TOP_SCREEN_STATE_TOGGLE_LAYERS:
        GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG3, TRUE);
        GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG2, FALSE);
        GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG1, FALSE);
        GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG0, TRUE);
        Bg_MaskPalette(BG_LAYER_SUB_0, 0);

        if (ctx->inHideaway) {
            UndergroundMap_FetchHideawayPosition(ctx);
        } else {
            UndergroundMap_FetchPlayerPositions(ctx->parent->playerAvatar, ctx->playerCoords, ctx->playerMarkers);
        }

        UndergroundMap_SetZoom(ctx, ctx->parent->ugMapZoomed);
        ctx->state++;
        break;
    case TOP_SCREEN_STATE_FRAME_DELAY_2:
        ctx->state++;
        break;
    case TOP_SCREEN_STATE_MAIN:
        if (ctx->endRequested) {
            ctx->state = TOP_SCREEN_STATE_FINISH_AFTER_TEXT;
            break;
        }

        if (ctx->inHideaway) {
            UndergroundMap_FetchHideawayPosition(ctx);
        } else {
            UndergroundMap_FetchPlayerPositions(ctx->parent->playerAvatar, ctx->playerCoords, ctx->playerMarkers);
        }

        if (JOY_NEW(ZOOM_TOGGLE_BUTTON)) {
            Sound_PlayEffect(SEQ_SE_DP_DECIDE_sseq);
            UndergroundMap_SetZoom(ctx, !ctx->parent->ugMapZoomed);
        }

        BOOL showZoom = ctx->parent->ugMapZoomed && UndergroundMap_CanShowZoom();

        if (showZoom != ctx->zoomed) {
            UndergroundMap_ShowZoom(ctx, showZoom);
        } else if (showZoom && !IsSubScreenWindowFadeActive()) {
            ApplySubScreenWindowSplit();
        }

        UndergroundMap_UpdateZoom(ctx);
        UndergroundMap_DrawPlayerMarkers(ctx, ctx->playerMarkers, ctx->playerMarkerSprites);

        if (!ctx->inHideaway) {
            UndergroundMap_FetchRadarAndBaseInfo(ctx->otherMarkers);
            UndergroundMap_DrawRadarAndBaseMarkers(ctx, ctx->otherMarkers, ctx->otherMarkerSprites);
            UndergroundTopScreen_HandleMessageQueue(ctx->bgConfig, &ctx->window, &ctx->printerID, &ctx->messageState, &ctx->messageTimer, &ctx->messageQueue);
        }

        SpriteList_Update(ctx->spriteList);
        break;
    case TOP_SCREEN_STATE_FINISH_AFTER_TEXT:
        SpriteList_Update(ctx->spriteList);

        if (FieldMessage_FinishedPrinting(ctx->printerID) && !IsSubScreenWindowFadeActive()) {
            ctx->state++;
        }
        break;
    case TOP_SCREEN_STATE_CLEANUP:
        SpriteTransfer_ResetCharTransfer(ctx->spriteResources[SPRITE_RESOURCE_CHAR]);
        SpriteTransfer_ResetPlttTransfer(ctx->spriteResources[SPRITE_RESOURCE_PLTT]);

        for (int resourceType = SPRITE_RESOURCE_CHAR; resourceType < MAX_SPRITE_RESOURCE_GEN4; resourceType++) {
            SpriteResourceCollection_Delete(ctx->spriteResourceCollection[resourceType]);
        }

        SpriteList_Delete(ctx->spriteList);
        Window_EraseMessageBox(&ctx->window, FALSE);
        Window_Remove(&ctx->window);
        Bg_FreeTilemapBuffer(bgConfig, BG_LAYER_SUB_3);

        ClearSubScreenWindowSplit();
        GXS_SetVisibleWnd(GX_WNDMASK_NONE);
        UndergroundTopScreen_FreeBackgrounds(bgConfig);
        MessageQueue_Free(&ctx->messageQueue);
        Heap_Free(ctx->zoomMap);

        ctx->state++;
        break;
    case TOP_SCREEN_STATE_EXIT:
        ctx->parent->ugTopScreenCtx = NULL;
        SysTask_FinishAndFreeParam(sysTask);
        break;
    }
}

static void UndergroundMap_InitPlayerPositions(CoordinatesInt playerCoords[], PlayerMarkerData markerData[])
{
    for (int netID = 0; netID < MAX_CONNECTED_PLAYERS; netID++) {
        playerCoords[netID].x = 0;
        playerCoords[netID].z = 0;
        markerData[netID].x = 0;
        markerData[netID].z = 0;
        markerData[netID].lifetime = 0;

        positionsDummy[netID][0] = LCRNG_Next() % 500 + 50;
        positionsDummy[netID][1] = LCRNG_Next() % 500 + 50;
    }
}

static void UndergroundMap_FetchPlayerPositions(PlayerAvatar *const playerAvatar, CoordinatesInt playerCoords[], PlayerMarkerData markerData[])
{
    for (int netID = 0; netID < MAX_CONNECTED_PLAYERS; netID++) {
        playerCoords[netID].x = CommPlayer_GetXIfActive(netID);
        playerCoords[netID].z = CommPlayer_GetZIfActive(netID);
    }

    if (CommSys_IsInitialized()) {
        if (!CommSys_IsPlayerConnected(CommSys_CurNetId())) {
            playerCoords[0].x = PlayerAvatar_GetXPos(playerAvatar);
            playerCoords[0].z = PlayerAvatar_GetZPos(playerAvatar);
        } else {
            int xTemp = playerCoords[0].x;
            int zTemp = playerCoords[0].z;
            playerCoords[0].x = playerCoords[CommSys_CurNetId()].x;
            playerCoords[0].z = playerCoords[CommSys_CurNetId()].z;
            playerCoords[CommSys_CurNetId()].x = xTemp;
            playerCoords[CommSys_CurNetId()].z = zTemp;
        }
    }

    for (int netID = 0; netID < MAX_CONNECTED_PLAYERS; netID++) {
        if (!UndergroundMan_AreCoordinatesInSecretBase(playerCoords[netID].x, playerCoords[netID].z)) {
            markerData[netID].x = playerCoords[netID].x - UNDERGROUND_MAIN_AREA_START_X;
            markerData[netID].z = playerCoords[netID].z - UNDERGROUND_MAIN_AREA_START_Z;
            markerData[netID].lifetime = 60;
        } else {
            if (markerData[netID].lifetime != 0) {
                if (markerData[netID].x >= 0) {
                    markerData[netID].lifetime--;
                }
            }
        }
    }
}

static void UndergroundMap_FetchHideawayPosition(UndergroundTopScreenContext *ctx)
{
    VarsFlags *varsFlags = SaveData_GetVarsFlags(ctx->parent->saveData);

    for (int netID = 0; netID < MAX_CONNECTED_PLAYERS; netID++) {
        ctx->playerCoords[netID].x = 0;
        ctx->playerCoords[netID].z = 0;
        ctx->playerMarkers[netID].lifetime = 0;
    }

    int x = *VarsFlags_GetVarAddress(varsFlags, VAR_HIDEAWAY_RETURN_X);
    int z = *VarsFlags_GetVarAddress(varsFlags, VAR_HIDEAWAY_RETURN_Z);
    int dir = *VarsFlags_GetVarAddress(varsFlags, VAR_HIDEAWAY_RETURN_DIR);
    const HideawayEntrance *entrance = FieldMapChange_GetHideawayEntrance(x - MapObject_GetDxFromDir(dir), z - MapObject_GetDzFromDir(dir));

    if (entrance != NULL) {
        FieldMapChange_GetHideawayMapPosition(entrance, &x, &z);
    }

    ctx->playerCoords[0].x = x;
    ctx->playerCoords[0].z = z;
    ctx->playerMarkers[0].x = ctx->playerCoords[0].x - UNDERGROUND_MAIN_AREA_START_X;
    ctx->playerMarkers[0].z = ctx->playerCoords[0].z - UNDERGROUND_MAIN_AREA_START_Z;
    ctx->playerMarkers[0].lifetime = 60;
}

static void UndergroundMap_SetZoom(UndergroundTopScreenContext *ctx, BOOL zoomed)
{
    ctx->parent->ugMapZoomed = zoomed;
    UndergroundMap_ShowZoom(ctx, zoomed && UndergroundMap_CanShowZoom());
    Bg_LoadToTilemapRect(ctx->bgConfig, BG_LAYER_SUB_3, zoomed ? sZoomOutIndicator : sZoomInIndicator, ZOOM_INDICATOR_X, ZOOM_INDICATOR_Y, ZOOM_INDICATOR_WIDTH, ZOOM_INDICATOR_HEIGHT);
    Bg_CopyTilemapBufferToVRAM(ctx->bgConfig, BG_LAYER_SUB_3);
}

static BOOL UndergroundMap_CanShowZoom(void)
{
    return !IsSubScreenWindowFadeActive() || IsSubScreenCircleFadeActive();
}

static void UndergroundMap_ShowZoom(UndergroundTopScreenContext *ctx, BOOL zoomed)
{
    if (zoomed) {
        ctx->zoomTileX = -1;
        ctx->zoomTileZ = -1;
        ctx->zoomed = TRUE;
        UndergroundMap_UpdateZoom(ctx);
        SetSubScreenWindowSplit(ZOOM_VIEW_X, ZOOM_VIEW_Y, ZOOM_VIEW_X + ZOOM_VIEW_WIDTH, ZOOM_VIEW_Y + ZOOM_VIEW_HEIGHT, GX_WND_PLANEMASK_BG1 | GX_WND_PLANEMASK_BG3 | GX_WND_PLANEMASK_OBJ, GX_WND_PLANEMASK_BG0 | GX_WND_PLANEMASK_BG3 | GX_WND_PLANEMASK_OBJ);

        if (!IsSubScreenWindowFadeActive()) {
            ApplySubScreenWindowSplit();
        }

        GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG1, TRUE);
    } else {
        ClearSubScreenWindowSplit();

        if (!IsSubScreenWindowFadeActive()) {
            GXS_SetVisibleWnd(GX_WNDMASK_NONE);
        }

        GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG1, FALSE);
        ctx->zoomed = FALSE;
    }
}

static void UndergroundMap_UpdateZoom(UndergroundTopScreenContext *ctx)
{
    if (!ctx->zoomed) {
        return;
    }

    int scrollX = ctx->playerCoords[0].x - ZOOM_VIEW_WIDTH / 2;
    int scrollZ = ctx->playerCoords[0].z - ZOOM_VIEW_HEIGHT / 2;

    if (scrollX > ZOOM_MAP_PIXELS - ZOOM_VIEW_WIDTH) {
        scrollX = ZOOM_MAP_PIXELS - ZOOM_VIEW_WIDTH;
    }

    if (scrollX < UNDERGROUND_MAIN_AREA_START_X) {
        scrollX = UNDERGROUND_MAIN_AREA_START_X;
    }

    if (scrollZ > ZOOM_MAP_PIXELS - ZOOM_VIEW_HEIGHT) {
        scrollZ = ZOOM_MAP_PIXELS - ZOOM_VIEW_HEIGHT;
    }

    if (scrollZ < UNDERGROUND_MAIN_AREA_START_Z) {
        scrollZ = UNDERGROUND_MAIN_AREA_START_Z;
    }

    ctx->scrollX = scrollX;
    ctx->scrollZ = scrollZ;

    int tileX = scrollX / TILE_WIDTH_PIXELS;
    int tileZ = scrollZ / TILE_HEIGHT_PIXELS;

    if (tileX != ctx->zoomTileX || tileZ != ctx->zoomTileZ) {
        u16 *buffer = Bg_GetTilemapBuffer(ctx->bgConfig, BG_LAYER_SUB_1);

        for (int row = 0; row <= ZOOM_VIEW_HEIGHT / TILE_HEIGHT_PIXELS; row++) {
            int mapZ = tileZ + row;

            for (int col = 0; col <= ZOOM_VIEW_WIDTH / TILE_WIDTH_PIXELS; col++) {
                int mapX = tileX + col;
                u16 tile = 0;

                if (mapX < ZOOM_MAP_TILES && mapZ < ZOOM_MAP_TILES) {
                    tile = ctx->zoomMap[mapZ * ZOOM_MAP_TILES + mapX];
                }

                buffer[(mapZ % 32) * 32 + (mapX % 32)] = tile;
            }
        }

        Bg_CopyTilemapBufferToVRAM(ctx->bgConfig, BG_LAYER_SUB_1);
        ctx->zoomTileX = tileX;
        ctx->zoomTileZ = tileZ;
    }

    Bg_SetOffset(ctx->bgConfig, BG_LAYER_SUB_1, BG_OFFSET_UPDATE_SET_X, scrollX - ZOOM_VIEW_X);
    Bg_SetOffset(ctx->bgConfig, BG_LAYER_SUB_1, BG_OFFSET_UPDATE_SET_Y, scrollZ - ZOOM_VIEW_Y);
}

static BOOL UndergroundMap_GetMarkerPosition(UndergroundTopScreenContext *ctx, int x, int z, VecFx32 *pos)
{
    int screenX, screenY;

    if (ctx->zoomed) {
        screenX = ZOOM_VIEW_X + x + UNDERGROUND_MAIN_AREA_START_X - ctx->scrollX;
        screenY = ZOOM_VIEW_Y + z + UNDERGROUND_MAIN_AREA_START_Z - ctx->scrollZ;

        if (screenX < ZOOM_VIEW_X || screenX >= ZOOM_VIEW_X + ZOOM_VIEW_WIDTH || screenY < ZOOM_VIEW_Y || screenY >= ZOOM_VIEW_Y + ZOOM_VIEW_HEIGHT) {
            return FALSE;
        }
    } else {
        screenX = MAP_MIN_X + x * MAP_WIDTH / (UNDERGROUND_MAIN_AREA_WIDTH + 1);
        screenY = MAP_MIN_Y + z * MAP_HEIGHT / (UNDERGROUND_MAIN_AREA_DEPTH + 1);
    }

    pos->x = screenX * FX32_ONE;
    pos->y = screenY * FX32_ONE + (HW_LCD_HEIGHT << FX32_SHIFT);
    pos->z = FX32_ONE;

    return TRUE;
}

static void UndergroundMap_DrawPlayerMarkers(UndergroundTopScreenContext *ctx, PlayerMarkerData markerData[], Sprite *sprites[])
{
    for (int netID = 0; netID < MAX_CONNECTED_PLAYERS; netID++) {
        VecFx32 pos;

        if (markerData[netID].lifetime != 0 && UndergroundMap_GetMarkerPosition(ctx, markerData[netID].x, markerData[netID].z, &pos)) {
            Sprite_SetPosition(sprites[netID], &pos);
            Sprite_SetDrawFlag(sprites[netID], TRUE);
        } else {
            Sprite_SetDrawFlag(sprites[netID], FALSE);
        }
    }
}

static void UndergroundMap_FetchRadarAndBaseInfo(OtherMarkerData markerData[])
{
    for (int i = 0; i < MAX_RADAR_BLIPS + 1; i++) {
        int x = UndergroundMan_GetRadarItemXCoord(i);
        int z = UndergroundMan_GetRadarItemZCoord(i);
        int animID = UndergroundMan_GetRadarItemAnimID(i);

        if (!UndergroundMan_AreCoordinatesInSecretBase(x, z)) {
            markerData[i].x = x - UNDERGROUND_MAIN_AREA_START_X;
            markerData[i].z = z - UNDERGROUND_MAIN_AREA_START_Z;
            markerData[i].animID = animID;
        } else {
            markerData[i].x = 0;
            markerData[i].z = 0;
            markerData[i].animID = 0;
        }
    }
}

static void UndergroundMap_DrawRadarAndBaseMarkers(UndergroundTopScreenContext *ctx, OtherMarkerData markerData[], Sprite *sprites[])
{
    for (int i = 0; i < MAX_RADAR_BLIPS + 1; i++) {
        VecFx32 pos;

        if (markerData[i].x != 0 && UndergroundMap_GetMarkerPosition(ctx, markerData[i].x, markerData[i].z, &pos)) {
            Sprite_SetPosition(sprites[i], &pos);

            if (markerData[i].animID != markerData[i].prevAnimID && markerData[i].animID != 0) {
                Sprite_SetAnim(sprites[i], markerData[i].animID);
            }

            Sprite_SetDrawFlag(sprites[i], markerData[i].animID != 0);
            markerData[i].prevAnimID = markerData[i].animID;
        } else {
            Sprite_SetDrawFlag(sprites[i], FALSE);

            if (markerData[i].x == 0 || markerData[i].animID == 0) {
                markerData[i].prevAnimID = 0;
            }
        }
    }
}

UndergroundTopScreenContext *UndergroundTopScreen_StartTask(FieldSystem *fieldSystem)
{
    SysTask *sysTask = SysTask_StartAndAllocateParam(UndergroundTopScreen_Task, sizeof(UndergroundTopScreenContext), 4, HEAP_ID_FIELD1);
    UndergroundTopScreenContext *ctx = SysTask_GetParam(sysTask);

    ctx->parent = fieldSystem;
    ctx->bgConfig = fieldSystem->bgConfig;
    ctx->inHideaway = fieldSystem->mapLoadType != MAP_LOAD_TYPE_UNDERGROUND;
    ctx->keepBrightness = ctx->inHideaway;

    return ctx;
}

UndergroundTopScreenContext *UndergroundTopScreen_StartTaskKeepBrightness(FieldSystem *fieldSystem)
{
    UndergroundTopScreenContext *ctx = UndergroundTopScreen_StartTask(fieldSystem);

    ctx->keepBrightness = TRUE;
    return ctx;
}

void UndergroundTopScreen_Detach(UndergroundTopScreenContext *ctx)
{
    ctx->inHideaway = TRUE;

    if (ctx->state < TOP_SCREEN_STATE_FRAME_DELAY) {
        return;
    }

    for (int i = 0; i < MAX_RADAR_BLIPS + 1; i++) {
        Sprite_SetDrawFlag(ctx->otherMarkerSprites[i], FALSE);
    }

    for (int netID = 1; netID < MAX_CONNECTED_PLAYERS; netID++) {
        Sprite_SetDrawFlag(ctx->playerMarkerSprites[netID], FALSE);
    }
}

void UndergroundTopScreen_Attach(UndergroundTopScreenContext *ctx)
{
    ctx->inHideaway = FALSE;
}

BOOL UndergroundTopScreen_IsReady(UndergroundTopScreenContext *ctx)
{
    return ctx->state >= TOP_SCREEN_STATE_MAIN;
}

void UndergroundTopScreen_EndTask(UndergroundTopScreenContext *ctx)
{
    ctx->endRequested = TRUE;
}

static void UndergroundTopScreen_FreeBackgrounds(BgConfig *bgConfig)
{
    Bg_FreeTilemapBuffer(bgConfig, BG_LAYER_SUB_0);
    Bg_FreeTilemapBuffer(bgConfig, BG_LAYER_SUB_1);
}

static void UndergroundTopScreen_InitBackgrounds(BgConfig *bgConfig, Window *window, BOOL keepBrightness)
{
    if (!keepBrightness) {
        SetScreenColorBrightness(DS_SCREEN_SUB, COLOR_BLACK);
    }

    UndergroundTopScreen_FreeBackgrounds(bgConfig);

    BgTemplate sub0Template = {
        .x = 0,
        .y = 0,
        .bufferSize = 0x800,
        .baseTile = 0,
        .screenSize = BG_SCREEN_SIZE_256x256,
        .colorMode = GX_BG_COLORMODE_16,
        .screenBase = GX_BG_SCRBASE_0x7000,
        .charBase = GX_BG_CHARBASE_0x00000,
        .bgExtPltt = GX_BG_EXTPLTT_01,
        .priority = 1,
        .areaOver = 0,
        .mosaic = FALSE,
    };

    Bg_InitFromTemplate(bgConfig, BG_LAYER_SUB_0, &sub0Template, BG_TYPE_STATIC);
    GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG0, FALSE);

    BgTemplate sub1Template = {
        .x = 0,
        .y = 0,
        .bufferSize = 0x800,
        .baseTile = 0,
        .screenSize = BG_SCREEN_SIZE_256x256,
        .colorMode = GX_BG_COLORMODE_16,
        .screenBase = GX_BG_SCRBASE_0x7800,
        .charBase = GX_BG_CHARBASE_0x00000,
        .bgExtPltt = GX_BG_EXTPLTT_01,
        .priority = 2,
        .areaOver = 0,
        .mosaic = FALSE,
    };

    Bg_InitFromTemplate(bgConfig, BG_LAYER_SUB_1, &sub1Template, BG_TYPE_STATIC);
    GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG1, FALSE);

    BgTemplate sub3Template = {
        .x = 0,
        .y = 0,
        .bufferSize = 0x800,
        .baseTile = 0,
        .screenSize = BG_SCREEN_SIZE_256x256,
        .colorMode = GX_BG_COLORMODE_16,
        .screenBase = GX_BG_SCRBASE_0x6800,
        .charBase = GX_BG_CHARBASE_0x00000,
        .bgExtPltt = GX_BG_EXTPLTT_01,
        .priority = 0,
        .areaOver = 0,
        .mosaic = FALSE,
    };

    Bg_InitFromTemplate(bgConfig, BG_LAYER_SUB_3, &sub3Template, BG_TYPE_STATIC);
    GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG3, FALSE);
    Bg_ClearTilemap(bgConfig, BG_LAYER_SUB_3);

    NARC *narc = NARC_ctor(NARC_INDEX_DATA__UNDERG_RADAR, HEAP_ID_FIELD1);

    Graphics_LoadPaletteFromOpenNARC(narc, background_tiles_NCLR, PAL_LOAD_SUB_BG, 0, PALETTE_SIZE_BYTES * MAP_PALETTE_COUNT, HEAP_ID_FIELD1);
    Graphics_LoadTilesToBgLayerFromOpenNARC(narc, background_tiles_NCGR, bgConfig, BG_LAYER_SUB_0, 0, MAP_TILE_COUNT * TILE_SIZE_4BPP, FALSE, HEAP_ID_FIELD1);
    Graphics_LoadTilemapToBgLayerFromOpenNARC(narc, background_NSCR, bgConfig, BG_LAYER_SUB_0, 0, SCREEN_WIDTH_TILES * SCREEN_HEIGHT_TILES * sizeof(u16), FALSE, HEAP_ID_FIELD1);

    NARC_dtor(narc);

    FieldMessage_LoadTextPalettes(PAL_LOAD_SUB_BG, FALSE);
    Bg_ClearTilesRange(BG_LAYER_SUB_3, TILE_SIZE_4BPP, 0, HEAP_ID_FIELD1);
    FieldMessage_AddWindow(bgConfig, window, BG_LAYER_SUB_3);
    Window_FillTilemap(window, 0);
    Graphics_LoadPalette(NARC_INDEX_DATA__UG_TRAP, text_window_NCLR, PAL_LOAD_SUB_BG, PLTT_OFFSET(10), PALETTE_SIZE_BYTES * 4, HEAP_ID_FIELD1);

    if (!keepBrightness) {
        ResetScreenMasterBrightness(DS_SCREEN_SUB);
    }
}

static void UndergroundMap_InitSpriteResources(UndergroundTopScreenContext *ctx)
{
    ctx->spriteList = SpriteList_InitRendering(MAX_CONNECTED_PLAYERS + MAX_RADAR_BLIPS + 1, &ctx->g2dRenderer, HEAP_ID_FIELD1);
    SetMainScreenViewRect(&ctx->g2dRenderer, 0, -FX32_CONST(HW_LCD_HEIGHT * 4));

    for (int resourceType = SPRITE_RESOURCE_CHAR; resourceType < MAX_SPRITE_RESOURCE_GEN4; resourceType++) {
        ctx->spriteResourceCollection[resourceType] = SpriteResourceCollection_New(1, resourceType, HEAP_ID_FIELD1);
    }

    NARC *narc = NARC_ctor(NARC_INDEX_DATA__UNDERG_RADAR, HEAP_ID_FIELD1);

    ctx->spriteResources[SPRITE_RESOURCE_CHAR] = SpriteResourceCollection_AddTilesFrom(ctx->spriteResourceCollection[SPRITE_RESOURCE_CHAR], narc, map_markers_NCGR, FALSE, 1000, NNS_G2D_VRAM_TYPE_2DSUB, HEAP_ID_FIELD1);
    ctx->spriteResources[SPRITE_RESOURCE_PLTT] = SpriteResourceCollection_AddPaletteFrom(ctx->spriteResourceCollection[SPRITE_RESOURCE_PLTT], narc, map_markers_NCLR, FALSE, 1000, NNS_G2D_VRAM_TYPE_2DSUB, 2, HEAP_ID_FIELD1);
    ctx->spriteResources[SPRITE_RESOURCE_CELL] = SpriteResourceCollection_AddFrom(ctx->spriteResourceCollection[SPRITE_RESOURCE_CELL], narc, map_markers_cell_NCER, FALSE, 1000, SPRITE_RESOURCE_CELL, HEAP_ID_FIELD1);
    ctx->spriteResources[SPRITE_RESOURCE_ANIM] = SpriteResourceCollection_AddFrom(ctx->spriteResourceCollection[SPRITE_RESOURCE_ANIM], narc, map_markers_anim_NANR, FALSE, 1000, SPRITE_RESOURCE_ANIM, HEAP_ID_FIELD1);

    NARC_dtor(narc);

    SpriteTransfer_RequestCharAtEnd(ctx->spriteResources[SPRITE_RESOURCE_CHAR]);
    SpriteTransfer_RequestPlttFreeSpace(ctx->spriteResources[SPRITE_RESOURCE_PLTT]);
}

static void UndergroundTopScreen_HandleMessageQueue(BgConfig *unused, Window *window, int *printerID, int *state, int *timer, MessageQueue *queue)
{
    while (UndergroundMan_GetQueuedMessage(queue->tempString)) {
        MessageQueue_TryEnqueue(queue, queue->tempString);
    }

    switch (*state) {
    case MESSAGE_STATE_FETCH_AND_PRINT:
        String *message;
        if ((message = MessageQueue_Dequeue(queue)) != NULL) {
            *printerID = Text_AddPrinterWithParams(window, FONT_MESSAGE, message, 0, 16, TEXT_SPEED_FAST, NULL);
            *state = MESSAGE_STATE_WAIT_FOR_PRINTER;
        }
        break;
    case MESSAGE_STATE_WAIT_FOR_PRINTER:
        if (FieldMessage_FinishedPrinting(*printerID)) {
            *state = MESSAGE_STATE_WAIT_FOR_NEW_MESSAGE;
            *timer = 0;
        }
        break;
    case MESSAGE_STATE_WAIT_FOR_NEW_MESSAGE:
        if (!MessageQueue_IsEmpty(queue)) {
            Window_Scroll(window, SCROLL_DIRECTION_UP, 2, 0);
            Window_CopyToVRAM(window);

            if (++(*timer) >= 8) {
                *timer = 0;
                *state = MESSAGE_STATE_FETCH_AND_PRINT;
            }
        }
        break;
    }
}

static void MessageQueue_Init(MessageQueue *queue)
{
    for (int i = 0; i < MAX_QUEUE_SIZE; i++) {
        queue->queuedLines[i] = String_Init(50 * 2, HEAP_ID_FIELD1);
    }

    queue->endIndex = 0;
    queue->currentIndex = 0;
    queue->tempString = String_Init(50 * 2, HEAP_ID_FIELD1);

    for (int i = 0; i < SNELEMS(queue->tempStringLines); i++) {
        queue->tempStringLines[i] = String_Init(TEMP_STRING_SIZE, HEAP_ID_FIELD1);
    }
}

static void MessageQueue_Free(MessageQueue *queue)
{
    for (int i = 0; i < MAX_QUEUE_SIZE; i++) {
        String_Free(queue->queuedLines[i]);
    }

    String_Free(queue->tempString);

    for (int i = 0; i < SNELEMS(queue->tempStringLines); i++) {
        String_Free(queue->tempStringLines[i]);
    }
}

static int MessageQueue_SplitMessage(MessageQueue *queue, String *message)
{
    String_ToChars(message, queue->tempStringChars, TEMP_STRING_SIZE);

    int newlineCount = 0;
    int i = 0;
    int newlineIndex;

    while (queue->tempStringChars[i] != CHAR_EOS) {
        if (queue->tempStringChars[i] == CHAR_CR) {
            newlineCount++;
            newlineIndex = i;
        }

        i++;
    }

    GF_ASSERT(newlineCount < SNELEMS(queue->tempStringLines));

    if (newlineCount == 0) {
        String_Copy(queue->tempStringLines[0], message);
        return 1;
    } else {
        queue->tempStringChars[newlineIndex] = CHAR_EOS;
        String_CopyChars(queue->tempStringLines[0], queue->tempStringChars);
        String_CopyChars(queue->tempStringLines[1], &queue->tempStringChars[newlineIndex + 1]);
        return 2;
    }
}

static BOOL MessageQueue_TryEnqueue(MessageQueue *queue, String *message)
{
    int lineCount = MessageQueue_SplitMessage(queue, message);
    int index = queue->endIndex;

    for (int i = 0; i < lineCount; i++) {
        if (++index == MAX_QUEUE_SIZE) {
            index = 0;
        }

        if (index == queue->currentIndex) {
            return FALSE;
        }
    }

    for (int i = 0; i < lineCount; i++) {
        String_Copy(queue->queuedLines[queue->endIndex], queue->tempStringLines[i]);
        queue->endIndex++;

        if (queue->endIndex == MAX_QUEUE_SIZE) {
            queue->endIndex = 0;
        }
    }

    return TRUE;
}

static String *MessageQueue_Dequeue(MessageQueue *queue)
{
    if (queue->endIndex != queue->currentIndex) {
        int index = queue->currentIndex;

        if (++queue->currentIndex == MAX_QUEUE_SIZE) {
            queue->currentIndex = 0;
        }

        return queue->queuedLines[index];
    }

    return NULL;
}

static BOOL MessageQueue_IsEmpty(MessageQueue *queue)
{
    return queue->endIndex == queue->currentIndex;
}
