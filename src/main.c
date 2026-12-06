#include "main.h"

#include <dwc.h>

#include "constants/graphics.h"
#include "constants/heap.h"
#include "constants/versions.h"

#include "assert.h"
#include "bg_window.h"
#include "brightness_controller.h"
#include "chatot_cry.h"
#include "comm_manager.h"
#include "communication_system.h"
#include "font.h"
#include "game_overlay.h"
#include "game_start.h"
#include "main.h"
#include "math_util.h"
#include "overlay_manager.h"
#include "play_time_manager.h"
#include "rtc.h"
#include "save_player.h"
#include "savedata.h"
#include "screen_fade.h"
#include "pokemon_sprite.h"
#include "sound_system.h"
#include "sprite.h"
#include "sys_task_manager.h"
#include "frame_profile.h"
#include "sourplatinum_config.h"
#include "system.h"
#include "timer.h"
#include "touch_pad.h"
#include "unk_0202419C.h"
#include "unk_02038FFC.h"
#include "unk_02039814.h"
#include "unk_02039A64.h"
#include "unk_0209A74C.h"

#define RESET_COMBO (PAD_BUTTON_START | PAD_BUTTON_SELECT | PAD_BUTTON_L | PAD_BUTTON_R)

FS_EXTERN_OVERLAY(game_start);
FS_EXTERN_OVERLAY(game_opening);

typedef struct Application {
    FSOverlayID currOverlayID;
    ApplicationManager *currApplication;
    FSOverlayID nextOverlayID;
    const ApplicationManagerTemplate *nextApplication;
    ApplicationArgs args;
} Application;

static void InitApplication(void);
static void RunApplication(void);
static void WaitFrame(void);
static void TrySystemReset(enum OSResetParameter resetParam);
static void SoftReset(enum OSResetParameter resetParam);
static void HeapCanaryFailed(int resetParam, int param1);
static void CheckHeapCanary(void);

static Application sApplication;
// This variable doesn't really makes sense. If it's set to off, the game will
// repeatedly try to restore the backlight to its saved state.
static PMBackLightSwitch sSavedBacklightState;
BOOL gIgnoreCartridgeForWake;
extern const ApplicationManagerTemplate gOpeningCutsceneAppTemplate;

#if SP_DEBUG_PROFILE
#define FRAME_PROFILE_60_TICKS 8728 // 16.67 ms at 523,656 ticks per second

FrameProfile gFrameProfile;

static u64 sProfilePassStart;
static u64 sProfileWaitTotal;
static u64 sProfileAppTotal;
static u32 sProfilePassVBlank;

static inline u16 FrameProfile_Clamp(u64 ticks)
{
    return ticks > 0xFFFF ? 0xFFFF : (u16)ticks;
}

static void FrameProfile_Begin(void)
{
    gFrameProfile.magic = FRAME_PROFILE_MAGIC;
    sProfilePassStart = OS_GetTick();
    sProfileWaitTotal = 0;
    sProfileAppTotal = 0;
    sProfilePassVBlank = gSystem.vblankIsrCounter;
}

static void FrameProfile_End(void)
{
    u64 wall = OS_GetTick() - sProfilePassStart;
    u64 busy = wall > sProfileWaitTotal ? wall - sProfileWaitTotal : 0;
    u32 expectedVBlanks = gSystem.fps60 ? 1 : 2;
    u32 pos = gFrameProfile.ringPos % FRAME_PROFILE_RING;

    gFrameProfile.busy[pos] = FrameProfile_Clamp(busy);
    gFrameProfile.app[pos] = FrameProfile_Clamp(sProfileAppTotal);
    gFrameProfile.ringPos++;
    gFrameProfile.passes++;

    if (busy > FRAME_PROFILE_60_TICKS) {
        gFrameProfile.slowPasses60++;
    }

    if (gSystem.vblankIsrCounter - sProfilePassVBlank > expectedVBlanks) {
        gFrameProfile.droppedPasses++;
    }
}

#define PROFILE_BEGIN()       FrameProfile_Begin()
#define PROFILE_END()         FrameProfile_End()
#define PROFILE_WAIT_BEGIN()  u64 profileWaitStart = OS_GetTick()
#define PROFILE_WAIT_END()    sProfileWaitTotal += OS_GetTick() - profileWaitStart
#define PROFILE_APP_BEGIN()   u64 profileAppStart = OS_GetTick()
#define PROFILE_APP_END()     sProfileAppTotal += OS_GetTick() - profileAppStart
#else
#define PROFILE_BEGIN()
#define PROFILE_END()
#define PROFILE_WAIT_BEGIN()
#define PROFILE_WAIT_END()
#define PROFILE_APP_BEGIN()
#define PROFILE_APP_END()
#endif

static u32 sLastLogicVBlank = 0;

#if SP_DEBUG_TWL_WIFI_TEST
void TwlWifiTest_Run(void);
void TwlWifiBg_Update(void);
#endif

void NitroMain(void)
{
    InitSystem();

#if SP_DEBUG_TWL_WIFI_TEST && SP_DEBUG_TWL_WIFI_TEST != 4
    TwlWifiTest_Run();
#endif

    InitVRAM();
    InitKeypadAndTouchpad();

    SetGBACartridgeVersion(VERSION_NONE);
    PM_GetBackLight(&sSavedBacklightState, NULL);
    sub_0202419C();
    InitRTC();
    InitApplication();

    Fonts_Init();
    Font_InitManager(FONT_SYSTEM, HEAP_ID_APPLICATION);
    Font_InitManager(FONT_MESSAGE, HEAP_ID_APPLICATION);
    Font_InitManager(FONT_UNOWN, HEAP_ID_APPLICATION);

    sApplication.args.unk_00 = -1;
    sApplication.args.saveData = SaveData_Init();

    SoundSystem_Init(SaveData_GetChatotCry(sApplication.args.saveData), SaveData_GetOptions(sApplication.args.saveData));
    Timer_Start();

    if (sub_02038FFC(HEAP_ID_APPLICATION) == DWC_INIT_RESULT_DESTROY_OTHER_SETTING) {
        sub_02039A64(HEAP_ID_APPLICATION, 0);
    }

    if (SaveData_BackupExists(sApplication.args.saveData) == FALSE) {
        sub_0209A74C(HEAP_ID_SYSTEM);
    } else {
        switch (OS_GetResetParameter()) {
        case RESET_CLEAN:
            sApplication.args.error = FALSE;
            EnqueueApplication(FS_OVERLAY_ID(game_opening), &gOpeningCutsceneAppTemplate);
            break;

        case RESET_ERROR:
            SetScreenColorBrightness(DS_SCREEN_MAIN, COLOR_BLACK);
            SetScreenColorBrightness(DS_SCREEN_SUB, COLOR_BLACK);
            sApplication.args.error = TRUE;
            EnqueueApplication(FS_OVERLAY_ID(game_start), &gGameStartLoadSaveAppTemplate);
            break;

        default:
            GF_ASSERT(FALSE);
        }
    }

    gSystem.showTitleScreenIntro = TRUE;
    gSystem.frameCounter = 0;

    InitRNG();
    BrightnessController_ResetAllControllers();
    PlayTime_FlagNotStarted();

    gIgnoreCartridgeForWake = FALSE;

    while (TRUE) {
        PROFILE_BEGIN();
        CheckHeapCanary();
        HandleConsoleFold();

        if (!gSystem.fps60) {
            gSystem.logicTick = TRUE;
        } else if (!gSystem.logicTick || gSystem.vblankIsrCounter - sLastLogicVBlank >= 2) {
            gSystem.logicTick = TRUE;
        } else {
            gSystem.logicTick = FALSE;
        }

        if (gSystem.logicTick) {
            sLastLogicVBlank = gSystem.vblankIsrCounter;
        }

        if (gSystem.logicTick) {
            ReadKeypadAndTouchpad();

            if ((gSystem.heldKeysRaw & RESET_COMBO) == RESET_COMBO && !gSystem.inhibitReset) {
                SoftReset(RESET_CLEAN);
            }

            if (gSystem.fps60) {
                SpriteList_ResetDrawLog();
                PokemonSpriteManager_ResetDrawLog();
            }
        }

        if (!gSystem.logicTick || CommSys_Update()) {
            CheckHeapCanary();

            if (gSystem.logicTick) {
                PROFILE_APP_BEGIN();
                RunApplication();
                PROFILE_APP_END();
#if SP_DEBUG_TWL_WIFI_TEST == 4
                TwlWifiBg_Update();
#endif
            }

#if SP_DEBUG_PROFILE
            u64 profTasksStart = OS_GetTick();
#endif
            SysTaskManager_ExecuteTasks(gSystem.mainTaskMgr);
#if SP_DEBUG_PROFILE
            if (gSystem.logicTick) {
                gFrameProfile.logicParts[8] += (u32)(OS_GetTick() - profTasksStart);
                gFrameProfile.logicPasses++;
            } else {
                gFrameProfile.logicParts[14] += (u32)(OS_GetTick() - profTasksStart);
            }
            {
                u32 t = (u32)(OS_GetTick() - profTasksStart);
                if (t > gFrameProfile.tasksMax) {
                    gFrameProfile.tasksMax = t;
                }
            }
#endif

            if (gSystem.logicTick) {
                SysTaskManager_ExecuteTasks(gSystem.printTaskMgr);
            }

            if (!gSystem.fps60 && !gSystem.frameCounter) {
                PROFILE_WAIT_BEGIN();
                OS_WaitIrq(TRUE, OS_IE_V_BLANK);
                PROFILE_WAIT_END();
                gSystem.vblankCounter++;
            }
        }

        LPROF_BEGIN(rtc);
        if (gSystem.logicTick) {
            UpdateRTC();
            PlayTime_IncrementTimer();
            sub_020241CC();

            if (!gSystem.fps60) {
                SysTaskManager_ExecuteTasks(gSystem.printTaskMgr);
            }
        } else {
            sub_020241CC();
            SysTaskManager_ExecuteTasks(gSystem.printTaskMgr);
        }
        LPROF_END(rtc, 12);

        if (!gSystem.logicTick && gSystem.vblankCallbackEveryTick) {
            SpriteList_ReplayDrawLog();
        }

        {
            PROFILE_WAIT_BEGIN();
            OS_WaitIrq(TRUE, OS_IE_V_BLANK);
            PROFILE_WAIT_END();
        }

        if (gSystem.logicTick) {
            Bg_ApplyMidOffsets();
        } else {
            Bg_ApplyFinalOffsets();
        }

        gSystem.vblankCounter++;
        gSystem.frameCounter = 0;

        if (gSystem.logicTick) {
            BrightnessController_Update();
            ExecScreenFade();
        }

#if SP_DEBUG_PROFILE
        u64 profCbStart = OS_GetTick();
#endif
        if (gSystem.vblankCallback != NULL && (gSystem.logicTick || gSystem.vblankCallbackEveryTick)) {
            gSystem.vblankCallback(gSystem.vblankCallbackData);
        }
#if SP_DEBUG_PROFILE
        gFrameProfile.logicParts[gSystem.logicTick ? 10 : 15] += (u32)(OS_GetTick() - profCbStart);
        {
            u32 t = (u32)(OS_GetTick() - profCbStart);
            if (t > gFrameProfile.cbMax) {
                gFrameProfile.cbMax = t;
            }
        }
#endif

        if (gSystem.logicTick) {
            LPROF_BEGIN(snd);
            SoundSystem_Tick();
            LPROF_END(snd, 11);
        }

#if SP_DEBUG_PROFILE
        u64 profPostStart = OS_GetTick();
#endif
        SysTaskManager_ExecuteTasks(gSystem.postVBlankTaskMgr);
#if SP_DEBUG_PROFILE
        {
            u32 t = (u32)(OS_GetTick() - profPostStart);
            if (t > gFrameProfile.postMax) {
                gFrameProfile.postMax = t;
            }
        }
#endif
        PROFILE_END();
    }
}

static void InitApplication()
{
    sApplication.currOverlayID = FS_OVERLAY_ID_NONE;
    sApplication.currApplication = NULL;
    sApplication.nextOverlayID = FS_OVERLAY_ID_NONE;
    sApplication.nextApplication = NULL;
}

static void RunApplication(void)
{
    if (sApplication.currApplication == NULL) {
        if (sApplication.nextApplication == NULL) {
            return;
        }

        if (sApplication.nextOverlayID != FS_OVERLAY_ID_NONE) {
            Overlay_LoadByID(sApplication.nextOverlayID, OVERLAY_LOAD_NORMAL);
        }

        sApplication.currOverlayID = sApplication.nextOverlayID;
        sApplication.currApplication = ApplicationManager_New(sApplication.nextApplication, &sApplication.args, HEAP_ID_SYSTEM);
        sApplication.nextOverlayID = FS_OVERLAY_ID_NONE;
        sApplication.nextApplication = NULL;
    }

    if (ApplicationManager_Exec(sApplication.currApplication)) {
        ApplicationManager_Free(sApplication.currApplication);
        sApplication.currApplication = NULL;

        if (sApplication.currOverlayID != FS_OVERLAY_ID_NONE) {
            Overlay_UnloadByID(sApplication.currOverlayID);
        }
    }
}

void EnqueueApplication(FSOverlayID overlayID, const ApplicationManagerTemplate *template)
{
    GF_ASSERT(sApplication.nextApplication == NULL);

    sApplication.nextOverlayID = overlayID;
    sApplication.nextApplication = template;
}

static void WaitFrame(void)
{
    CommSys_Update();

    OS_WaitIrq(TRUE, OS_IE_V_BLANK);

    gSystem.vblankCounter++;
    gSystem.frameCounter = 0;

    if (gSystem.vblankCallback != NULL) {
        gSystem.vblankCallback(gSystem.vblankCallbackData);
    }
}

static void TrySystemReset(enum OSResetParameter resetParam)
{
    if (CommManager_CheckResetFinished() && CARD_TryWaitBackupAsync() == TRUE) {
        OS_ResetSystem(resetParam);
    }

    WaitFrame();
}

static void CheckHeapCanary(void)
{
    int v0 = CommManager_GetResetType();

    switch (v0) {
    case 1:
        HeapCanaryFailed(1, v0);
        break;
    case 2:
        HeapCanaryFailed(0, v0);
        break;
    case 3:
        HeapCanaryFailed(1, v0);
        break;
    }
}

static void SoftReset(enum OSResetParameter resetParam)
{
    SetScreenColorBrightness(DS_SCREEN_MAIN, COLOR_WHITE);
    SetScreenColorBrightness(DS_SCREEN_SUB, COLOR_WHITE);

    if (CommManager_ExitOrReset()) {
        SaveData_SaveStateCancel(SaveData_Ptr());
    }

    while (TRUE) {
        HandleConsoleFold();
        TrySystemReset(resetParam);
    }
}

static void HeapCanaryFailed(int resetParam, int param1)
{
    int elapsed;

    if (param1 == 3) {
        NetworkError_DisplayNetworkError(HEAP_ID_SYSTEM, 3, 0);
    } else if (resetParam == RESET_CLEAN) {
        if (CommManager_IsConnectedToWifi() == TRUE) {
            NetworkError_DisplayNetworkError(HEAP_ID_SYSTEM, 6, 0);
        } else {
            NetworkError_DisplayNetworkError(HEAP_ID_SYSTEM, 2, 0);
        }
    } else {
        if (CommManager_IsConnectedToWifi() == TRUE) {
            NetworkError_DisplayNetworkError(HEAP_ID_SYSTEM, 5, 0);
        } else {
            NetworkError_DisplayNetworkError(HEAP_ID_SYSTEM, 0, 0);
        }
    }

    CommManager_ExitOrReset();
    WaitFrame();
    SoundSystem_Tick();

    elapsed = 0;

    while (TRUE) {
        HandleConsoleFold();
        ReadKeypadAndTouchpad();

        if (elapsed >= 30 && gSystem.pressedKeys & PAD_BUTTON_A) {
            break;
        }

        WaitFrame();

        if (elapsed < 30) {
            elapsed++;
        }
    }

    SoftReset(resetParam);
}

void InitRNG(void)
{
    RTCDate date;
    RTCTime time;
    GetCurrentDateTime(&date, &time);

    u32 seed = date.year + date.month * 0x100 * date.day * 0x10000 + time.hour * 0x10000 + (time.minute + time.second) * 0x1000000 + gSystem.vblankCounter;

    MTRNG_SetSeed(seed);
    LCRNG_SetSeed(seed);
}

void HandleConsoleFold(void)
{
    PMBackLightSwitch top, bottom;
    PMWakeUpTrigger trigger;

    if (PAD_DetectFold()) {
        if (gSystem.inhibitSleep == 0) {
            BeforeSleep();

            if (CTRDG_IsPulledOut() == TRUE) {
                gIgnoreCartridgeForWake = TRUE;
            }

sleep_again:
            trigger = PM_TRIGGER_COVER_OPEN | PM_TRIGGER_CARD;

            if (gSystem.gbaCartridgeVersion && !gIgnoreCartridgeForWake) {
                trigger |= PM_TRIGGER_CARTRIDGE;
            }

            PM_GoSleepMode(trigger, 0, 0);

            if (CARD_IsPulledOut()) {
                PM_ForceToPowerOff();
            } else if (PAD_DetectFold()) {
                // Woke up because the cartridge got pulled out
                gIgnoreCartridgeForWake = TRUE;
                goto sleep_again;
            }

            AfterSleep();
        } else {
            PM_GetBackLight(&top, &bottom);

            if (top == PM_BACKLIGHT_ON) {
                PM_SetBackLight(PM_LCD_ALL, PM_BACKLIGHT_OFF);
            }
        }
    } else {
        PM_GetBackLight(&top, &bottom);

        if (top == PM_BACKLIGHT_OFF) {
            PM_SetBackLight(PM_LCD_ALL, sSavedBacklightState);
        }
    }
}
