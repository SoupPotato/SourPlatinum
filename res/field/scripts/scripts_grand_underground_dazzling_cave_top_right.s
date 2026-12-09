#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_dazzling_cave_top_right.h"
#include "res/field/events/events_grand_underground_dazzling_cave_top_right.h"


    ScriptEntry GrandUndergroundDazzlingCaveTopRight_ExitWest
    ScriptEntry GrandUndergroundDazzlingCaveTopRight_ExitEast
    ScriptEntryEnd

GrandUndergroundDazzlingCaveTopRight_ExitWest:
    LockAll
    ReturnToUnderground DIR_WEST
    End

GrandUndergroundDazzlingCaveTopRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0