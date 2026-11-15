#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_grassland_cave_bottomright.h"
#include "res/field/events/events_grand_underground_grassland_cave_bottomright.h"


    ScriptEntry GrandUndergroundGrasslandCaveBottomright_ExitSouth
    ScriptEntryEnd

GrandUndergroundGrasslandCaveBottomright_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0