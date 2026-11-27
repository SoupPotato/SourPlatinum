#ifndef POKEPLATINUM_FRAME_PROFILE_H
#define POKEPLATINUM_FRAME_PROFILE_H

#include <nitro.h>

#include "sourplatinum_config.h"

#if SP_DEBUG_PROFILE
#define FRAME_PROFILE_RING     256
#define FRAME_PROFILE_MAGIC    0x504F5246
#define FRAME_PROFILE_SECTIONS 8

typedef struct FrameProfile {
    u32 magic;
    u32 passes;
    u32 slowPasses60;
    u32 droppedPasses;
    u32 ringPos;
    u16 busy[FRAME_PROFILE_RING];
    u16 app[FRAME_PROFILE_RING];
    u32 sections[FRAME_PROFILE_SECTIONS];
    u32 noCull;
    u32 fxFunc[16];
    u32 fxTicks[16];
    u32 fxCalls[16];
    u32 drawCulled;
    u32 drawTested;
    u32 testTicks;
    u32 drawTicks;
    u32 landTickMax;
    u32 landTickTotal;
    u32 appMax;
    u32 tasksMax;
    u32 cbMax;
    u32 printMax;
    u32 postMax;
    u32 taskWorstTicks;
    u32 taskWorstFn;
    u32 subtaskMax[8];
    u32 propBoxTicks;
    u32 propApplyTicks;
    u32 propDrawTicks;
    u32 propCount;
    u32 logicParts[16];
    u32 taskFn[24];
    u32 taskTicks[24];
    u32 logicPasses;
} FrameProfile;

extern FrameProfile gFrameProfile;

#define FPROF_BEGIN()  u64 fprofStart = OS_GetTick()
#define FPROF_END(idx) gFrameProfile.sections[idx] += (u32)(OS_GetTick() - fprofStart)
#define FPROF_COUNT(idx) (gFrameProfile.sections[idx]++)
#define LPROF_BEGIN(name) u64 lprof_##name = OS_GetTick()
#define LPROF_END(name, idx) gFrameProfile.logicParts[idx] += (u32)(OS_GetTick() - lprof_##name)
#define FPROF_NO_CULL() (gFrameProfile.noCull & 1)
#define FPROF_SKIP_PROPS() (gFrameProfile.noCull & 2)
#define FPROF_SKIP_MODELS() (gFrameProfile.noCull & 4)
#define FPROF_NEXT(idx) \
    do {                \
        FPROF_END(idx); \
        fprofStart = OS_GetTick(); \
    } while (0)
#else
#define FPROF_BEGIN()
#define FPROF_END(idx)
#define FPROF_COUNT(idx)
#define LPROF_BEGIN(name)
#define LPROF_END(name, idx)
#define FPROF_NO_CULL() 0
#define FPROF_SKIP_PROPS() 0
#define FPROF_SKIP_MODELS() 0
#define FPROF_NEXT(idx)
#endif

#endif
