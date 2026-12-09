#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_bottom_left.h"
#include "res/field/events/events_grand_underground_spacious_cave_bottom_left.h"


    ScriptEntry GrandUndergroundSpaciousCaveBottomLeft_ExitEast
    ScriptEntry GrandUndergroundSpaciousCaveBottomLeft_ExitSouth
    ScriptEntryEnd

GrandUndergroundSpaciousCaveBottomLeft_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundSpaciousCaveBottomLeft_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0