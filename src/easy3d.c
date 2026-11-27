#include "easy3d.h"

#include <nitro.h>
#include <nnsys.h>
#include <string.h>

#include "constants/graphics.h"

#include "frame_profile.h"
#include "g3d_pipeline.h"
#include "gx_layers.h"
#include "sourplatinum_config.h"
#include "system.h"

static void Easy3D_SetupEngine(void);

void Easy3D_LoadModelFromPath(const u8 heapID, const char *path, NNSG3dResMdl **outModel, NNSG3dResFileHeader **outResource)
{
    *outResource = ReadFileToHeap(heapID, path);
    NNS_G3D_NULL_ASSERT(*outResource);

    NNSG3dResTex *texture = NNS_G3dGetTex(*outResource);
    if (texture != NULL && Easy3D_IsTextureUploadedToVRAM(texture) == FALSE) {
        DC_FlushRange(*outResource, (*outResource)->fileSize);
        NNS_G3dResDefaultSetup(*outResource);
    }

    *outModel = NNS_G3dGetMdlByIdx(NNS_G3dGetMdlSet(*outResource), 0);
}

void Easy3D_LoadModelFromResource(NNSG3dResMdl **outModel, NNSG3dResFileHeader **resource)
{
    NNSG3dResTex *texture = NNS_G3dGetTex(*resource);

    if (texture != NULL && Easy3D_IsTextureUploadedToVRAM(texture) == FALSE) {
        DC_FlushRange(*resource, (*resource)->fileSize);
        NNS_G3dResDefaultSetup(*resource);
    }

    *outModel = NNS_G3dGetMdlByIdx(NNS_G3dGetMdlSet(*resource), 0);
}

void Easy3D_InitRenderObjFromPath(const u8 heapID, const char *path, NNSG3dRenderObj *obj, NNSG3dResMdl **outModel, NNSG3dResFileHeader **outResource)
{
    Easy3D_LoadModelFromPath(heapID, path, outModel, outResource);
    NNS_G3dRenderObjInit(obj, *outModel);
}

void Easy3D_InitRenderObjFromResource(NNSG3dRenderObj *renderObj, NNSG3dResMdl **model, NNSG3dResFileHeader **resource)
{
    Easy3D_LoadModelFromResource(model, resource);
    GF_ASSERT(model);
    NNS_G3dRenderObjInit(renderObj, *model);
}

BOOL Easy3D_IsTextureUploadedToVRAM(NNSG3dResTex *texture)
{
    return (texture->texInfo.flag & NNS_G3D_RESTEX_LOADED)
        || (texture->tex4x4Info.flag & NNS_G3D_RESTEX4x4_LOADED);
}

static BOOL sViewCullingEnabled = FALSE;

#if SP_OVERWORLD_60FPS
#define INTERP_SLOTS     256
#define INTERP_COUNTERS  64
#define INTERP_MAX_STEP  (24 * FX32_ONE)

typedef struct {
    u32 key;
    u32 generation;
    VecFx32 pos;
} InterpSlot;

typedef struct {
    const void *obj;
    u32 generation;
    u32 count;
} InterpCounter;

static InterpSlot sInterpSlots[INTERP_SLOTS];
static InterpCounter sInterpCounters[INTERP_COUNTERS];
static u32 sInterpGeneration = 1;
static u32 sInterpDrawGeneration = 1;
static int sInterpMode = EASY3D_INTERP_OFF;

void Easy3D_SetInterpolation(int mode)
{
    if (mode == EASY3D_INTERP_RECORD) {
        sInterpGeneration++;
    }

    sInterpDrawGeneration++;

    sInterpMode = mode;
}

BOOL Easy3D_IsInterpolatedFrame(void)
{
    return sInterpMode == EASY3D_INTERP_APPLY;
}

static u32 Easy3D_NextOrdinal(const void *obj)
{
    u32 index = (((u32)obj >> 4) ^ ((u32)obj >> 10)) % INTERP_COUNTERS;

    for (int i = 0; i < 4; i++) {
        InterpCounter *counter = &sInterpCounters[(index + i) % INTERP_COUNTERS];

        if (counter->generation != sInterpDrawGeneration || counter->obj == obj) {
            if (counter->generation != sInterpDrawGeneration || counter->obj != obj) {
                counter->obj = obj;
                counter->generation = sInterpDrawGeneration;
                counter->count = 0;
            }

            return counter->count++;
        }
    }

    return 15;
}

static const VecFx32 *Easy3D_InterpolatePosition(const void *obj, const VecFx32 *pos, VecFx32 *scratch)
{
    if (sInterpMode == EASY3D_INTERP_OFF) {
        return pos;
    }

    u32 key = (u32)obj + (Easy3D_NextOrdinal(obj) << 24);
    u32 index = ((key >> 4) ^ (key >> 12) ^ (key >> 20)) % INTERP_SLOTS;

    if (sInterpMode == EASY3D_INTERP_RECORD) {
        InterpSlot *slot = &sInterpSlots[index];

        for (int i = 0; i < 8; i++) {
            InterpSlot *candidate = &sInterpSlots[(index + i) % INTERP_SLOTS];

            if (candidate->key == key || candidate->generation != sInterpGeneration) {
                slot = candidate;
                break;
            }
        }

        slot->key = key;
        slot->generation = sInterpGeneration;
        slot->pos = *pos;
        return pos;
    }

    for (int i = 0; i < 8; i++) {
        const InterpSlot *slot = &sInterpSlots[(index + i) % INTERP_SLOTS];

        if (slot->key == key && slot->generation == sInterpGeneration) {
            fx32 dx = pos->x - slot->pos.x;
            fx32 dy = pos->y - slot->pos.y;
            fx32 dz = pos->z - slot->pos.z;

            if (dx > -INTERP_MAX_STEP && dx < INTERP_MAX_STEP && dy > -INTERP_MAX_STEP && dy < INTERP_MAX_STEP && dz > -INTERP_MAX_STEP && dz < INTERP_MAX_STEP) {
                scratch->x = slot->pos.x + (dx >> 1);
                scratch->y = slot->pos.y + (dy >> 1);
                scratch->z = slot->pos.z + (dz >> 1);
                return scratch;
            }

            return pos;
        }
    }

    return pos;
}
#else
void Easy3D_SetInterpolation(int mode)
{
}

BOOL Easy3D_IsInterpolatedFrame(void)
{
    return FALSE;
}

#define Easy3D_InterpolatePosition(obj, pos, scratch) (pos)
#endif

void Easy3D_SetViewCulling(BOOL enabled)
{
    sViewCullingEnabled = enabled;
}

BOOL Easy3D_IsSphereVisible(const VecFx32 *center, fx32 radius)
{
    if (FPROF_NO_CULL()) {
        return TRUE;
    }

    const MtxFx43 *camera = NNS_G3dGlbGetCameraMtx();
    const MtxFx44 *proj = NNS_G3dGlbGetProjectionMtx();
    VecFx32 view;

    MTX_MultVec43(center, camera, &view);

    if (view.z > -radius) {
        return TRUE;
    }

    fx32 clipX = FX_Mul(view.x, proj->_00) + FX_Mul(view.y, proj->_10) + FX_Mul(view.z, proj->_20) + proj->_30;
    fx32 clipY = FX_Mul(view.x, proj->_01) + FX_Mul(view.y, proj->_11) + FX_Mul(view.z, proj->_21) + proj->_31;
    fx32 clipW = FX_Mul(view.x, proj->_03) + FX_Mul(view.y, proj->_13) + FX_Mul(view.z, proj->_23) + proj->_33;

    if (clipW <= 0) {
        return TRUE;
    }

    fx32 scaleX = proj->_00 < 0 ? -proj->_00 : proj->_00;
    fx32 scaleY = proj->_11 < 0 ? -proj->_11 : proj->_11;
    fx32 marginX = clipW + (clipW >> 2) + FX_Mul(radius, scaleX);
    fx32 marginY = clipW + (clipW >> 2) + FX_Mul(radius, scaleY);

    return clipX >= -marginX && clipX <= marginX && clipY >= -marginY && clipY <= marginY;
}

static BOOL Easy3D_IsRenderObjVisible(const NNSG3dRenderObj *renderObj, const VecFx32 *pos, const VecFx32 *scale)
{
    const NNSG3dResMdlInfo *info = NNS_G3dGetMdlInfo(renderObj->resMdl);
    fx32 w = FX_Mul(info->boxW, info->boxPosScale);
    fx32 h = FX_Mul(info->boxH, info->boxPosScale);
    fx32 d = FX_Mul(info->boxD, info->boxPosScale);

    if (w <= 0 || h <= 0 || d <= 0) {
        return TRUE;
    }

    fx32 cx = FX_Mul(info->boxX, info->boxPosScale) + (w >> 1);
    fx32 cy = FX_Mul(info->boxY, info->boxPosScale) + (h >> 1);
    fx32 cz = FX_Mul(info->boxZ, info->boxPosScale) + (d >> 1);
    fx32 radius = (cx < 0 ? -cx : cx) + (cy < 0 ? -cy : cy) + (cz < 0 ? -cz : cz) + ((w + h + d) >> 1);
    fx32 maxScale = scale->x;

    if (scale->y > maxScale) {
        maxScale = scale->y;
    }

    if (scale->z > maxScale) {
        maxScale = scale->z;
    }

    if (maxScale < FX32_ONE) {
        maxScale = FX32_ONE;
    }

    return Easy3D_IsSphereVisible(pos, FX_Mul(radius, maxScale) + 4 * FX32_ONE);
}

void Easy3D_DrawRenderObj(NNSG3dRenderObj *renderObj, const VecFx32 *inPos, const MtxFx33 *rot, const VecFx32 *scale)
{
    VecFx32 interpolated;
    const VecFx32 *pos = Easy3D_InterpolatePosition(renderObj, inPos, &interpolated);
#if SP_DEBUG_PROFILE
    u64 t0 = OS_GetTick();
#endif
    if (sViewCullingEnabled) {
#if SP_DEBUG_PROFILE
        gFrameProfile.drawTested++;
#endif
        BOOL visible = Easy3D_IsRenderObjVisible(renderObj, pos, scale);
#if SP_DEBUG_PROFILE
        gFrameProfile.testTicks += (u32)(OS_GetTick() - t0);
#endif
        if (!visible) {
#if SP_DEBUG_PROFILE
            gFrameProfile.drawCulled++;
#endif
            return;
        }
    }

    NNS_G3dGlbSetBaseTrans(pos);
    NNS_G3dGlbSetBaseRot(rot);
    NNS_G3dGlbSetBaseScale(scale);
    NNS_G3dGlbFlush();
    NNS_G3dDraw(renderObj);
#if SP_DEBUG_PROFILE
    if (sViewCullingEnabled) {
        gFrameProfile.drawTicks += (u32)(OS_GetTick() - t0);
    }
#endif
}

void Easy3D_ComputeFacingCamera(const VecFx32 *pos, const MtxFx33 *rot, const VecFx32 *scale, fx32 *outMtx, fx32 *outScale)
{
    VecFx32 trans;

    outScale[0] = scale->x < 0 ? -scale->x : scale->x;
    outScale[1] = scale->y < 0 ? -scale->y : scale->y;
    outScale[2] = scale->z < 0 ? -scale->z : scale->z;

    if (rot->_00 != FX32_ONE || rot->_11 != FX32_ONE || rot->_22 != FX32_ONE || rot->_01 != 0 || rot->_02 != 0 || rot->_10 != 0 || rot->_12 != 0 || rot->_20 != 0 || rot->_21 != 0) {
        outScale[0] = FX_Mul(outScale[0], VEC_Mag((const VecFx32 *)&rot->_00));
        outScale[1] = FX_Mul(outScale[1], VEC_Mag((const VecFx32 *)&rot->_10));
        outScale[2] = FX_Mul(outScale[2], VEC_Mag((const VecFx32 *)&rot->_20));
    }

    MTX_MultVec43(pos, NNS_G3dGlbGetCameraMtx(), &trans);

    outMtx[0] = FX32_ONE;
    outMtx[1] = 0;
    outMtx[2] = 0;
    outMtx[3] = 0;
    outMtx[4] = FX32_ONE;
    outMtx[5] = 0;
    outMtx[6] = 0;
    outMtx[7] = 0;
    outMtx[8] = FX32_ONE;
    outMtx[9] = trans.x;
    outMtx[10] = trans.y;
    outMtx[11] = trans.z;
}

static const u32 sMatColorMasks[8] = {
    0x00000000,
    0x00007FFF,
    0x7FFF0000,
    0x7FFF7FFF,
    0x00008000,
    0x0000FFFF,
    0x7FFF8000,
    0x7FFFFFFF,
};

BOOL Easy3D_CanDrawFacingCamera(const NNSG3dResMdl *model)
{
    if (model->info.numMat != 1 || model->info.numShp != 1 || model->info.numNode != 1) {
        return FALSE;
    }

    const NNSG3dResMatData *mat = NNS_G3dGetMatDataByIdx(NNS_G3dGetMat(model), 0);

    return !(mat->flag & NNS_G3D_MATFLAG_TEXMTX_USE);
}

void Easy3D_DrawFacingCamera(NNSG3dRenderObj *renderObj, const VecFx32 *inPos, const MtxFx33 *rot, const VecFx32 *scale)
{
    const NNSG3dResMdl *model = renderObj->resMdl;
    const NNSG3dResMatData *mat = NNS_G3dGetMatDataByIdx(NNS_G3dGetMat(model), 0);
    u32 colorMask0 = sMatColorMasks[(mat->flag >> 6) & 7];
    u32 colorMask1 = sMatColorMasks[(mat->flag >> 9) & 7];
    u32 polyAttr = (NNS_G3dGlb.prmPolygonAttr & ~mat->polyAttrMask) | (mat->polyAttr & mat->polyAttrMask);

    if (mat->flag & NNS_G3D_MATFLAG_WIREFRAME) {
        polyAttr &= ~REG_G3_POLYGON_ATTR_ALPHA_MASK;
    }

    if (!(polyAttr & REG_G3_POLYGON_ATTR_ALPHA_MASK)) {
        return;
    }

    VecFx32 interpolated;
    const VecFx32 *pos = Easy3D_InterpolatePosition(renderObj, inPos, &interpolated);
    u32 mode = GX_MTXMODE_POSITION_VECTOR;
    fx32 mtx[12];
    fx32 viewScale[3];
    u32 cmd[7];

    Easy3D_ComputeFacingCamera(pos, rot, scale, mtx, viewScale);

    cmd[0] = GX_PACK_OP(G3OP_DIF_AMB, G3OP_SPE_EMI, G3OP_POLYGON_ATTR, G3OP_NOP);
    cmd[1] = (NNS_G3dGlb.prmMatColor0 & ~colorMask0) | (mat->diffAmb & colorMask0);
    cmd[2] = (NNS_G3dGlb.prmMatColor1 & ~colorMask1) | (mat->specEmi & colorMask1);
    cmd[3] = polyAttr;
    cmd[4] = GX_PACK_OP(G3OP_TEXIMAGE_PARAM, G3OP_TEXPLTT_BASE, G3OP_NOP, G3OP_NOP);
    cmd[5] = mat->texImageParam;
    cmd[6] = mat->texPlttBase;

    NNS_G3dGeBufferOP_N(G3OP_MTX_MODE, &mode, G3OP_MTX_MODE_NPARAMS);
    NNS_G3dGeBufferOP_N(G3OP_MTX_LOAD_4x3, (u32 *)mtx, G3OP_MTX_LOAD_4x3_NPARAMS);
    NNS_G3dGeBufferOP_N(G3OP_MTX_SCALE, (u32 *)viewScale, G3OP_MTX_SCALE_NPARAMS);
    NNS_G3dGeBufferData_N(cmd, 7);
    NNS_G3dDraw1Mat1Shp(model, 0, 0, FALSE);
}

void Easy3D_DrawRenderObjSimple(NNSG3dRenderObj *renderObj, const VecFx32 *inPos, const MtxFx33 *rot, const VecFx32 *scale)
{
    VecFx32 interpolated;
    const VecFx32 *pos = Easy3D_InterpolatePosition(renderObj, inPos, &interpolated);

    if (sViewCullingEnabled && !Easy3D_IsRenderObjVisible(renderObj, pos, scale)) {
        return;
    }

    NNS_G3dGlbSetBaseTrans(pos);
    NNS_G3dGlbSetBaseRot(rot);
    NNS_G3dGlbSetBaseScale(scale);
    NNS_G3dGlbFlush();
    NNS_G3dDraw1Mat1Shp(renderObj->resMdl, 0, 0, TRUE);
    NNS_G3dGeFlushBuffer();
}

static G3DPipelineBuffers *sPipelineBuffers = NULL;

void Easy3D_Init(const u8 heapID)
{
    sPipelineBuffers = G3DPipeline_Init(heapID, TEXTURE_VRAM_SIZE_256K, PALETTE_VRAM_SIZE_64K, Easy3D_SetupEngine);
}

static void Easy3D_SetupEngine(void)
{
    GXLayers_EngineAToggleLayers(GX_PLANEMASK_BG0, TRUE);

    G2_SetBG0Priority(1);
    G3X_SetShading(GX_SHADING_TOON);
    G3X_AntiAlias(TRUE);
    G3X_AlphaTest(FALSE, 0);
    G3X_AlphaBlend(TRUE);
    G3X_EdgeMarking(FALSE);
    G3X_SetFog(FALSE, GX_FOGBLEND_COLOR_ALPHA, GX_FOGSLOPE_0x8000, 0);
    G3X_SetClearColor(GX_RGB(0, 0, 0), 0, G3X_DEPTH_MAX, 63, FALSE);
    G3_ViewPort(0, 0, HW_LCD_WIDTH - 1, HW_LCD_HEIGHT - 1);
}

void Easy3D_Shutdown(void)
{
    G3DPipelineBuffers_Free(sPipelineBuffers);
}

BOOL Easy3D_BindTextureToResource(void *resource, NNSG3dResTex *texture)
{
    NNSG3dResMdlSet *modelSet = NNS_G3dGetMdlSet((NNSG3dResFileHeader *)resource);
    NNS_G3D_NULL_ASSERT(modelSet);

    if (texture) {
        BOOL v1 = NNS_G3dBindMdlSet(modelSet, texture);
        return TRUE;
    }

    return FALSE;
}

BOOL Easy3D_UploadTextureToVRAM(NNSG3dResTex *texture)
{
    if (texture == NULL) {
        return FALSE;
    }

    texture->texInfo.vramKey = 0;

    u32 texRequiredSize, tex4x4RequiredSize, paletteRequiredSize;
    BOOL texOk = TRUE;
    BOOL tex4x4Ok = TRUE;
    BOOL paletteOk = TRUE;
    NNSG3dTexKey texKey;
    NNSG3dTexKey tex4x4Key;
    NNSG3dPlttKey paletteKey;

    if (texture) {
        texRequiredSize = NNS_G3dTexGetRequiredSize(texture);
        tex4x4RequiredSize = NNS_G3dTex4x4GetRequiredSize(texture);
        paletteRequiredSize = NNS_G3dPlttGetRequiredSize(texture);

        if (texRequiredSize > 0) {
            texKey = NNS_GfdAllocTexVram(texRequiredSize, FALSE, 0);

            if (texKey == NNS_GFD_ALLOC_ERROR_TEXKEY) {
                texOk = FALSE;
            }
        } else {
            texKey = 0;
        }

        if (tex4x4RequiredSize > 0) {
            tex4x4Key = NNS_GfdAllocTexVram(tex4x4RequiredSize, TRUE, 0);

            if (tex4x4Key == NNS_GFD_ALLOC_ERROR_TEXKEY) {
                tex4x4Ok = FALSE;
            }
        } else {
            tex4x4Key = 0;
        }

        if (paletteRequiredSize > 0) {
            paletteKey = NNS_GfdAllocPlttVram(paletteRequiredSize, texture->tex4x4Info.flag & NNS_G3D_RESPLTT_USEPLTT4, 0);

            if (paletteKey == NNS_GFD_ALLOC_ERROR_PLTTKEY) {
                paletteOk = FALSE;
            }
        } else {
            paletteKey = 0;
        }

        if (!texOk) {
            int result = NNS_GfdFreeTexVram(texKey);
            GF_ASSERT(!result);

            return FALSE;
        }

        if (!tex4x4Ok) {
            int result = NNS_GfdFreeTexVram(tex4x4Key);
            GF_ASSERT(!result);

            return FALSE;
        }

        if (!paletteOk) {
            int result = NNS_GfdFreePlttVram(paletteKey);
            GF_ASSERT(!result);

            return FALSE;
        }

        NNS_G3dTexSetTexKey(texture, texKey, tex4x4Key);
        NNS_G3dPlttSetPlttKey(texture, paletteKey);

        DC_FlushRange(texture, texture->header.size);

        NNS_G3dTexLoad(texture, TRUE);
        NNS_G3dPlttLoad(texture, TRUE);
    }

    return TRUE;
}
