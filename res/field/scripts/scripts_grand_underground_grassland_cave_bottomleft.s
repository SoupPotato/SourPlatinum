#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_grassland_cave_bottomleft.h"
#include "res/field/events/events_grand_underground_grassland_cave_bottomleft.h"


    ScriptEntry GrandUndergroundGrasslandCaveBottomleft_ExitNorth
    ScriptEntry GrandUndergroundGrasslandCaveBottomleft_ExitWest
    ScriptEntryEnd

GrandUndergroundGrasslandCaveBottomleft_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundGrasslandCaveBottomleft_ExitWest:
    LockAll
    ReturnToUnderground DIR_WEST
    End

    .balign 4, 0