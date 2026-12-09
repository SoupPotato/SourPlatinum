#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_top_left.h"
#include "res/field/events/events_grand_underground_spacious_cave_top_left.h"


    ScriptEntry GrandUndergroundSpaciousCaveTopLeft_ExitNorth
    ScriptEntry GrandUndergroundSpaciousCaveTopLeft_ExitEast
    ScriptEntryEnd

GrandUndergroundSpaciousCaveTopLeft_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

GrandUndergroundSpaciousCaveTopLeft_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0