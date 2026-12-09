#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_bottom_right.h"
#include "res/field/events/events_grand_underground_spacious_cave_bottom_right.h"


    ScriptEntry GrandUndergroundSpaciousCaveBottomRight_ExitNorth
    ScriptEntry GrandUndergroundSpaciousCaveBottomRight_ExitEast
    ScriptEntryEnd

GrandUndergroundSpaciousCaveBottomRight_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundSpaciousCaveBottomRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0