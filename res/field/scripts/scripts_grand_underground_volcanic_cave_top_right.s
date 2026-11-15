#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_volcanic_cave_top_right.h"
#include "res/field/events/events_grand_underground_volcanic_cave_top_right.h"


    ScriptEntry GrandUndergroundVolcanicCaveTopRight_ExitEast
    ScriptEntry GrandUndergroundVolcanicCaveTopRight_ExitSouth
    ScriptEntryEnd

GrandUndergroundVolcanicCaveTopRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundVolcanicCaveTopRight_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0