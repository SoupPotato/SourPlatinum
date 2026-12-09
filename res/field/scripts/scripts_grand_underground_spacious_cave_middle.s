#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_middle.h"
#include "res/field/events/events_grand_underground_spacious_cave_middle.h"


    ScriptEntry GrandUndergroundSpaciousCaveMiddle_ExitNorth
    ScriptEntry GrandUndergroundSpaciousCaveMiddle_ExitEast
    ScriptEntryEnd

GrandUndergroundSpaciousCaveMiddle_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundSpaciousCaveMiddle_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0