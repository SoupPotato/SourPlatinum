#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_middle_left.h"
#include "res/field/events/events_grand_underground_spacious_cave_middle_left.h"


    ScriptEntry GrandUndergroundSpaciousCaveMiddleLeft_ExitNorth
    ScriptEntry GrandUndergroundSpaciousCaveMiddleLeft_ExitEast
    ScriptEntryEnd

GrandUndergroundSpaciousCaveMiddleLeft_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundSpaciousCaveMiddleLeft_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0