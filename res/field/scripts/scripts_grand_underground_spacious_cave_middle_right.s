#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_middle_right.h"
#include "res/field/events/events_grand_underground_spacious_cave_middle_right.h"


    ScriptEntry GrandUndergroundSpaciousCaveMiddleRight_ExitNorth
    ScriptEntry GrandUndergroundSpaciousCaveMiddleRight_ExitEast
    ScriptEntryEnd

GrandUndergroundSpaciousCaveMiddleRight_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundSpaciousCaveMiddleRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0