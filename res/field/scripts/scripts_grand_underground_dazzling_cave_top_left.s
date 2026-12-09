#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_dazzling_cave_top_left.h"
#include "res/field/events/events_grand_underground_dazzling_cave_top_left.h"


    ScriptEntry GrandUndergroundDazzlingCaveTopLeft_ExitNorth
    ScriptEntryEnd

GrandUndergroundDazzlingCaveTopLeft_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

    .balign 4, 0