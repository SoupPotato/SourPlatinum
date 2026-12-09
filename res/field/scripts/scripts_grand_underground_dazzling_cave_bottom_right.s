#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_dazzling_cave_bottom_right.h"
#include "res/field/events/events_grand_underground_dazzling_cave_bottom_right.h"


    ScriptEntry GrandUndergroundDazzlingCaveBottomRight_ExitNorth
    ScriptEntryEnd

GrandUndergroundDazzlingCaveBottomRight_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

    .balign 4, 0