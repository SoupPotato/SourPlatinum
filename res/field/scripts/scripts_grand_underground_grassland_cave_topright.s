#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_grassland_cave_topright.h"
#include "res/field/events/events_grand_underground_grassland_cave_topright.h"


    ScriptEntry GrandUndergroundGrasslandCaveTopright_ExitNorth
    ScriptEntry GrandUndergroundGrasslandCaveTopright_ExitEast
    ScriptEntryEnd

GrandUndergroundGrasslandCaveTopright_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundGrasslandCaveTopright_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0