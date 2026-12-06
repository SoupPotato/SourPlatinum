#include "macros/scrcmd.inc"
#include "res/text/bank/old_chateau_back_middle_west_room.h"


    ScriptEntry OldChateauBackMiddleWestRoom_TV
    ScriptEntryEnd

OldChateauBackMiddleWestRoom_TV:
    PlaySE SE_CONFIRM_sseq_3
    LockAll
    GoToIfSet FLAG_CAUGHT_OLD_CHATEAU_ROTOM, OldChateauBackMiddleWestRoom_CheckSecretKey
    GoToIfSet FLAG_DAILY_BATTLED_OLD_CHATEAU_ROTOM, OldChateauBackMiddleWestRoom_TVHasMalevolentFeel
    GetTimeOfDay VAR_RESULT
    GoToIfLt VAR_RESULT, TIMEOFDAY_NIGHT, OldChateauBackMiddleWestRoom_TVHasMalevolentFeel
    Message OldChateauBackMiddleWestRoom_Text_WantToThumpTheTV
    ShowYesNoMenu VAR_RESULT
    GoToIfEq VAR_RESULT, MENU_NO, OldChateauBackMiddleWestRoom_End
    BufferPlayerName 0
    Message OldChateauBackMiddleWestRoom_Text_PlayerThumpedTheTVSet
    CloseMessage
    PlayCry SPECIES_ROTOM
    WaitCry
    SetFlag FLAG_DAILY_BATTLED_OLD_CHATEAU_ROTOM
    StartWildBattle SPECIES_ROTOM, 20
    CheckWonBattle VAR_RESULT
    GoToIfEq VAR_RESULT, FALSE, OldChateauBackMiddleWestRoom_BlackOut
    CheckDidNotCapture VAR_RESULT
    GoToIfEq VAR_RESULT, TRUE, OldChateauBackMiddleWestRoom_RotomDisappearedIntoTV
    SetFlag FLAG_CAUGHT_OLD_CHATEAU_ROTOM
    CheckItem ITEM_SECRET_KEY, 1, VAR_RESULT
    GoToIfEq VAR_RESULT, TRUE, OldChateauBackMiddleWestRoom_UnlockRotomsRoom
OldChateauBackMiddleWestRoom_GiveSecretKey:
    Message OldChateauBackMiddleWestRoom_Text_SomethingIsOnTheGround
    SetVar VAR_0x8004, ITEM_SECRET_KEY
    SetVar VAR_0x8005, 1
    Common_GiveItemQuantity
    CloseMessage
OldChateauBackMiddleWestRoom_UnlockRotomsRoom:
    SetVar VAR_DISTRIBUTION_EVENT_ROTOM, 0x1103
    ReleaseAll
    End

OldChateauBackMiddleWestRoom_CheckSecretKey:
    CheckItem ITEM_SECRET_KEY, 1, VAR_RESULT
    GoToIfEq VAR_RESULT, FALSE, OldChateauBackMiddleWestRoom_GiveSecretKey
    SetVar VAR_DISTRIBUTION_EVENT_ROTOM, 0x1103
    GoTo OldChateauBackMiddleWestRoom_TVHasMalevolentFeel

OldChateauBackMiddleWestRoom_RotomDisappearedIntoTV:
    Message OldChateauBackMiddleWestRoom_Text_RotomDisappearedIntoTV
    WaitButton
    CloseMessage
    ReleaseAll
    End

OldChateauBackMiddleWestRoom_End:
    CloseMessage
    ReleaseAll
    End

OldChateauBackMiddleWestRoom_TVHasMalevolentFeel:
    Message OldChateauBackMiddleWestRoom_Text_TVHasMalevolentFeel
    WaitButton
    CloseMessage
    ReleaseAll
    End

OldChateauBackMiddleWestRoom_BlackOut:
    BlackOutFromBattle
    ReleaseAll
    End

    .balign 4, 0
