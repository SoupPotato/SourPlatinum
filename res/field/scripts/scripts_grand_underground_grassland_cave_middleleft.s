#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_grassland_cave_middleleft.h"
#include "res/field/events/events_grand_underground_grassland_cave_middleleft.h"


    ScriptEntry GrandUndergroundGrasslandCaveMiddleleft_ExitNorth
    ScriptEntry GrandUndergroundGrasslandCaveMiddleleft_ExitWest
    ScriptEntryEnd

GrandUndergroundGrasslandCaveMiddleleft_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundGrasslandCaveMiddleleft_ExitWest:
    LockAll
    ReturnToUnderground DIR_WEST
    End

    .balign 4, 0