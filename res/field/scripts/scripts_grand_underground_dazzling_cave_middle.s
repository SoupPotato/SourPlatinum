#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_dazzling_cave_middle.h"
#include "res/field/events/events_grand_underground_dazzling_cave_middle.h"


    ScriptEntry GrandUndergroundDazzlingCaveMiddle_ExitNorth
    ScriptEntry GrandUndergroundDazzlingCaveMiddle_ExitWest
    ScriptEntryEnd

GrandUndergroundDazzlingCaveMiddle_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundDazzlingCaveMiddle_ExitWest:
    LockAll
    ReturnToUnderground DIR_WEST
    End

    .balign 4, 0