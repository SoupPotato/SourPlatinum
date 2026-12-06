#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_volcanic_cave_bottom_right.h"
#include "res/field/events/events_grand_underground_volcanic_cave_bottom_right.h"


    ScriptEntry GrandUndergroundVolcanicCaveBottomRight_ExitWest
    ScriptEntry GrandUndergroundVolcanicCaveBottomRight_ExitSouth
    ScriptEntryEnd

GrandUndergroundVolcanicCaveBottomRight_ExitWest:
    LockAll
    ReturnToUnderground DIR_WEST
    End

GrandUndergroundVolcanicCaveBottomRight_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0