#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_volcanic_cave_top_left.h"
#include "res/field/events/events_grand_underground_volcanic_cave_top_left.h"


    ScriptEntry GrandUndergroundVolcanicCaveTopLeft_ExitSouth
    ScriptEntryEnd

GrandUndergroundVolcanicCaveTopLeft_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0