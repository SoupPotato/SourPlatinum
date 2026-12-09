#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_top_middle.h"
#include "res/field/events/events_grand_underground_spacious_cave_top_middle.h"


    ScriptEntry GrandUndergroundSpaciousCaveTopMiddle_ExitNorth
    ScriptEntryEnd

GrandUndergroundSpaciousCaveTopMiddle_ExitNorth:
    LockAll
    ReturnToUnderground DIR_NORTH
    End

    .balign 4, 0