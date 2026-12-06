#include "macros/scrcmd.inc"
#include "res/text/bank/valley_windworks_outside.h"
#include "res/field/events/events_valley_windworks_outside.h"


    ScriptEntry ValleyWindworksOutside_OnTransition
    ScriptEntry ValleyWindworksOutside_OnLoad
    ScriptEntry ValleyWindworksOutside_GruntM
    ScriptEntry ValleyWindworksOutside_Door
    ScriptEntry ValleyWindworksOutside_SignboardValleyWindworks
    ScriptEntry ValleyWindworksOutside_Drifloon
    ScriptEntry ValleyWindworksOutside_OnResume
    ScriptEntry ValleyWindworksOutside_OnFrame_Looker
    ScriptEntry ValleyWindworksOutside_HoneyTree
    ScriptEntryEnd

ValleyWindworksOutside_OnResume:
    End

ValleyWindworksOutside_OnTransition:
    CallIfEq VAR_VALLEY_WINDWORKS_TEAM_GALACTIC_STATE, 2, ValleyWindworksOutside_IncreaseTeamGalacticValleyWindworksState
    CallIfSet FLAG_UNLOCKED_VALLEY_WINDWORKS_DOOR, ValleyWindworksOutside_RemoveBgEventDoor
    CallIfUnset FLAG_UNLOCKED_VALLEY_WINDWORKS_DOOR, ValleyWindworksOutside_RemoveWarpValleyWindworksBuilding
    GoToIfLt VAR_VALLEY_WINDWORKS_STATE, 2, ValleyWindworksOutside_HideDrifloon
    GoToIfSet FLAG_DAILY_WON_AGAINST_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON, ValleyWindworksOutside_HideDrifloon
    GetDayOfWeek VAR_MAP_LOCAL_0x00
    GoToIfNe VAR_MAP_LOCAL_0x00, DAY_OF_WEEK_FRIDAY, ValleyWindworksOutside_HideDrifloon
    GoTo ValleyWindworksOutside_ShowDrifloon

ValleyWindworksOutside_ShowDrifloon:
    ClearFlag FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    End

ValleyWindworksOutside_HideDrifloon:
    SetFlag FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    End

ValleyWindworksOutside_IncreaseTeamGalacticValleyWindworksState:
    SetVar VAR_VALLEY_WINDWORKS_TEAM_GALACTIC_STATE, 3
    Return

ValleyWindworksOutside_OnLoad:
    CallIfSet FLAG_UNLOCKED_VALLEY_WINDWORKS_DOOR, ValleyWindworksOutside_RemoveBgEventDoor
    CallIfUnset FLAG_UNLOCKED_VALLEY_WINDWORKS_DOOR, ValleyWindworksOutside_RemoveWarpValleyWindworksBuilding
    GoToIfSet FLAG_MAP_LOCAL_REMOVE_OBJECT, ValleyWindworksOutside_RemoveDrifloon
    GoToIfSet FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON, ValleyWindworksOutside_OnLoadEnd
    GetDayOfWeek VAR_MAP_LOCAL_0x00
    GoToIfNe VAR_MAP_LOCAL_0x00, DAY_OF_WEEK_FRIDAY, ValleyWindworksOutside_RemoveDrifloonNotFriday
ValleyWindworksOutside_OnLoadEnd:
    End

ValleyWindworksOutside_RemoveDrifloon:
    SetFlag FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    RemoveObject LOCALID_DRIFLOON
    ClearFlag FLAG_MAP_LOCAL_REMOVE_OBJECT
    End

ValleyWindworksOutside_RemoveDrifloonNotFriday:
    SetFlag FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    RemoveObject LOCALID_DRIFLOON
    End

ValleyWindworksOutside_RemoveBgEventDoor:
    SetBgEventPos 1, 243, 650
    Return

ValleyWindworksOutside_RemoveWarpValleyWindworksBuilding:
    SetWarpEventPos 0, 243, 650
    Return

ValleyWindworksOutside_GruntM:
    PlaySE SE_CONFIRM_sseq_3
    LockAll
    FacePlayer
    Message ValleyWindworksOutside_Text_BattleMeForIt
    CloseMessage
    StartTrainerBattle TRAINER_GALACTIC_GRUNT_VALLEY_WINDWORKS_1
    CheckWonBattle VAR_RESULT
    GoToIfEq VAR_RESULT, FALSE, ValleyWindworksOutside_BlackOutGrunt
    Message ValleyWindworksOutside_Text_GettingOwnedBySomeKid
    CloseMessage
    ApplyMovement LOCALID_GRUNT_M, ValleyWindworksOutside_Movement_GruntMWalkOnSpotNorth
    WaitMovement
    LoadDoorAnimation 7, 20, 19, 14, ANIMATION_TAG_DOOR_1
    PlayDoorOpenAnimation ANIMATION_TAG_DOOR_1
    WaitForAnimation ANIMATION_TAG_DOOR_1
    ApplyMovement LOCALID_GRUNT_M, ValleyWindworksOutside_Movement_GruntMEnterBuilding
    WaitMovement
    PlayDoorCloseAnimation ANIMATION_TAG_DOOR_1
    WaitForAnimation ANIMATION_TAG_DOOR_1
    UnloadAnimation ANIMATION_TAG_DOOR_1
    Message ValleyWindworksOutside_Text_Kerchunk
    RemoveObject LOCALID_GRUNT_M
    CloseMessage
    ReleaseAll
    End

ValleyWindworksOutside_BlackOutGrunt:
    BlackOutFromBattle
    ReleaseAll
    End

    .balign 4, 0
ValleyWindworksOutside_Movement_GruntMWalkOnSpotNorth:
    WalkOnSpotNormalNorth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_GruntMEnterBuilding:
    WalkNormalNorth
    SetInvisible
    EndMovement

ValleyWindworksOutside_Door:
    PlaySE SE_CONFIRM_sseq_3
    LockAll
    GoToIfSet FLAG_OBTAINED_FLOAROMA_MEADOW_WORKS_KEY, ValleyWindworksOutside_AskOpenDoor
    Message ValleyWindworksOutside_Text_ItsLockedFromInside
    WaitButton
    CloseMessage
    ReleaseAll
    End

ValleyWindworksOutside_AskOpenDoor:
    BufferItemName 0, ITEM_WORKS_KEY
    Message ValleyWindworksOutside_Text_UseTheWorksKey
    ShowYesNoMenu VAR_RESULT
    GoToIfEq VAR_RESULT, MENU_NO, ValleyWindworksOutside_AskOpenDoorEnd
    SetFlag FLAG_UNLOCKED_VALLEY_WINDWORKS_DOOR
    Call ValleyWindworksOutside_RemoveBgEventDoor
    SetWarpEventPos 0, 243, 654
    Message ValleyWindworksOutside_Text_KerchunkTheDoorOpened
    WaitButton
    CloseMessage
    ReleaseAll
    End

ValleyWindworksOutside_AskOpenDoorEnd:
    CloseMessage
    ReleaseAll
    End

ValleyWindworksOutside_SignboardValleyWindworks:
    ShowLandmarkSign ValleyWindworksOutside_Text_SignValleyWindworks
    End

ValleyWindworksOutside_Drifloon:
    PlaySE SE_CONFIRM_sseq_3
    LockAll
    FacePlayer
    PlayCry SPECIES_DRIFLOON
    Message ValleyWindworksOutside_Text_DrifloonCry
    CloseMessage
    WaitCry
    SetFlag FLAG_MAP_LOCAL_REMOVE_OBJECT
    StartLegendaryBattle SPECIES_DRIFLOON, 15
    ClearFlag FLAG_MAP_LOCAL_REMOVE_OBJECT
    CheckWonBattle VAR_RESULT
    GoToIfEq VAR_RESULT, FALSE, ValleyWindworksOutside_BlackOutDrifloon
    SetFlag FLAG_DAILY_WON_AGAINST_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    ReleaseAll
    End

ValleyWindworksOutside_BlackOutDrifloon:
    BlackOutFromBattle
    ReleaseAll
    End

ValleyWindworksOutside_OnFrame_Looker:
    LockAll
    ApplyMovement LOCALID_LOOKER, ValleyWindworksOutside_Movement_LookerNoticeAndWalkToPlayer
    ApplyMovement LOCALID_PLAYER, ValleyWindworksOutside_Movement_PlayerFaceLookerWest
    WaitMovement
    Message ValleyWindworksOutside_Text_IShallInvestigateInside
    CloseMessage
    ApplyMovement LOCALID_PLAYER, ValleyWindworksOutside_Movement_PlayerMoveAwayFromDoor
    ApplyMovement LOCALID_LOOKER, ValleyWindworksOutside_Movement_LookerWalkToDoor
    WaitMovement
    LoadDoorAnimation 7, 20, 19, 14, ANIMATION_TAG_DOOR_1
    PlayDoorOpenAnimation ANIMATION_TAG_DOOR_1
    WaitForAnimation ANIMATION_TAG_DOOR_1
    ApplyMovement LOCALID_LOOKER, ValleyWindworksOutside_Movement_LookerEnterBuilding
    WaitMovement
    PlayDoorCloseAnimation ANIMATION_TAG_DOOR_1
    WaitForAnimation ANIMATION_TAG_DOOR_1
    UnloadAnimation ANIMATION_TAG_DOOR_1
    GetDayOfWeek VAR_RESULT
    GoToIfEq VAR_RESULT, DAY_OF_WEEK_FRIDAY, ValleyWindworksOutside_DrifloonFloatsIn
ValleyWindworksOutside_WaitForLooker:
    WaitTime 120, VAR_RESULT
ValleyWindworksOutside_LookerComesOut:
    LoadDoorAnimation 7, 20, 19, 14, ANIMATION_TAG_DOOR_1
    PlayDoorOpenAnimation ANIMATION_TAG_DOOR_1
    WaitForAnimation ANIMATION_TAG_DOOR_1
    ApplyMovement LOCALID_LOOKER, ValleyWindworksOutside_Movement_LookerExitBuilding
    WaitMovement
    PlayDoorCloseAnimation ANIMATION_TAG_DOOR_1
    WaitForAnimation ANIMATION_TAG_DOOR_1
    UnloadAnimation ANIMATION_TAG_DOOR_1
    ApplyMovement LOCALID_LOOKER, ValleyWindworksOutside_Movement_LookerWalkOnSpotSouth
    WaitMovement
    Message ValleyWindworksOutside_Text_HideoutIsInEternaCity
    CloseMessage
    ApplyMovement LOCALID_PLAYER, ValleyWindworksOutside_Movement_PlayerWatchLookerLeave
    ApplyMovement LOCALID_LOOKER, ValleyWindworksOutside_Movement_LookerLeave
    WaitMovement
    RemoveObject LOCALID_LOOKER
    SetVar VAR_VALLEY_WINDWORKS_LOOKER_STATE, 2
    ReleaseAll
    End

ValleyWindworksOutside_DrifloonFloatsIn:
    GoToIfUnset FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON, ValleyWindworksOutside_WaitForLooker
    SetObjectEventPos LOCALID_DRIFLOON, 233, 661
    ClearFlag FLAG_HIDE_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    ClearFlag FLAG_DAILY_WON_AGAINST_VALLEY_WINDWORKS_OUTSIDE_DRIFLOON
    AddObject LOCALID_DRIFLOON
    ApplyMovement LOCALID_DRIFLOON, ValleyWindworksOutside_Movement_DrifloonFloatIn
    WaitMovement
    SetObjectEventPos LOCALID_DRIFLOON, 241, 660
    WaitTime 30, VAR_RESULT
    GoTo ValleyWindworksOutside_LookerComesOut

    .balign 4, 0
ValleyWindworksOutside_Movement_DrifloonFloatIn:
    WalkSlowEast 4
    WalkSlowNorth
    WalkSlowEast 4
    Delay8
    FaceSouth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_PlayerFaceLookerWest:
    Delay8 5
    Delay4
    WalkOnSpotNormalWest
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_PlayerMoveAwayFromDoor:
    WalkNormalSouth
    WalkOnSpotNormalNorth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_PlayerWatchLookerLeave:
    Delay8
    WalkOnSpotNormalWest
    WalkOnSpotNormalSouth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_LookerNoticeAndWalkToPlayer:
    EmoteExclamationMark
    Delay8
    WalkFastNorth 4
    WalkOnSpotFastEast
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_LookerWalkToDoor:
    Delay8
    Delay4
    WalkNormalEast
    WalkOnSpotNormalNorth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_LookerEnterBuilding:
    WalkNormalNorth
    SetInvisible
    FaceSouth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_LookerExitBuilding:
    SetVisible
    WalkFastSouth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_LookerWalkOnSpotSouth:
    WalkOnSpotFastSouth
    EndMovement

    .balign 4, 0
ValleyWindworksOutside_Movement_LookerLeave:
    WalkFastWest
    WalkFastSouth
    WalkFastSouth 6
    WalkFastWest 9
    EndMovement

ValleyWindworksOutside_HoneyTree:
    PlaySE SE_CONFIRM_sseq_3
    LockAll
    CheckItem ITEM_HONEY, 1, VAR_RESULT
    GoToIfEq VAR_RESULT, FALSE, ValleyWindworksOutside_HoneyTreeNoHoney
    Message ValleyWindworksOutside_Text_HoneyTreeSlatherBark
    ShowYesNoMenu VAR_RESULT
    GoToIfEq VAR_RESULT, MENU_NO, ValleyWindworksOutside_HoneyTreeDeclined
    RemoveItem ITEM_HONEY, 1, VAR_RESULT
    Message ValleyWindworksOutside_Text_HoneyTreeBarkSlathered
    WaitButton
    CloseMessage
    WaitTime 30, VAR_RESULT
    Call ValleyWindworksOutside_HoneyTreePickSpecies
    PlayCry VAR_0x8004
    WaitCry
    StartLegendaryBattle VAR_0x8004, 12
    ClearFlag FLAG_MAP_LOCAL_REMOVE_OBJECT
    CheckWonBattle VAR_RESULT
    GoToIfEq VAR_RESULT, FALSE, ValleyWindworksOutside_HoneyTreeBlackOut
    ReleaseAll
    End

ValleyWindworksOutside_HoneyTreeNoHoney:
    Message ValleyWindworksOutside_Text_HoneyTreeSweetScent
    WaitButton
    CloseMessage
    ReleaseAll
    End

ValleyWindworksOutside_HoneyTreeDeclined:
    CloseMessage
    ReleaseAll
    End

ValleyWindworksOutside_HoneyTreePickSpecies:
    GetRandom VAR_RESULT, 13
    SetVar VAR_0x8004, SPECIES_COMBEE
    GoToIfEq VAR_RESULT, 0, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_COMBEE
    GoToIfEq VAR_RESULT, 1, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_COMBEE
    GoToIfEq VAR_RESULT, 2, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_WURMPLE
    GoToIfEq VAR_RESULT, 3, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_WURMPLE
    GoToIfEq VAR_RESULT, 4, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_BURMY
    GoToIfEq VAR_RESULT, 5, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_BURMY
    GoToIfEq VAR_RESULT, 6, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_CHERUBI
    GoToIfEq VAR_RESULT, 7, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_CHERUBI
    GoToIfEq VAR_RESULT, 8, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_AIPOM
    GoToIfEq VAR_RESULT, 9, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_AIPOM
    GoToIfEq VAR_RESULT, 10, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_HERACROSS
    GoToIfEq VAR_RESULT, 11, ValleyWindworksOutside_HoneyTreePickSpeciesEnd
    SetVar VAR_0x8004, SPECIES_MUNCHLAX
    Return

ValleyWindworksOutside_HoneyTreeBlackOut:
    BlackOutFromBattle
    ReleaseAll
    End

ValleyWindworksOutside_HoneyTreePickSpeciesEnd:
    Return
