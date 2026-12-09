#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_bottom_middle.h"
#include "res/field/events/events_grand_underground_spacious_cave_bottom_middle.h"


    ScriptEntry GrandUndergroundSpaciousCaveBottomMiddle_ExitEast
    ScriptEntry GrandUndergroundSpaciousCaveBottomMiddle_ExitSouth
    ScriptEntryEnd

GrandUndergroundSpaciousCaveBottomMiddle_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundSpaciousCaveBottomMiddle_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0