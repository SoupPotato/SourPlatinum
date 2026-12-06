#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_grassland_cave_topleft.h"
#include "res/field/events/events_grand_underground_grassland_cave_topleft.h"


    ScriptEntry GrandUndergroundGrasslandCaveTopleft_ExitNorth
    ScriptEntry GrandUndergroundGrasslandCaveTopleft_ExitEast
    ScriptEntryEnd

GrandUndergroundGrasslandCaveTopleft_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundGrasslandCaveTopleft_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0