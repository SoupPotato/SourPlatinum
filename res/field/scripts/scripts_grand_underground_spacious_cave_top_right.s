#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_top_right.h"
#include "res/field/events/events_grand_underground_spacious_cave_top_right.h"


    ScriptEntry GrandUndergroundSpaciousCaveTopRight_ExitEast
    ScriptEntry GrandUndergroundSpaciousCaveTopRight_ExitSouth
    ScriptEntryEnd

GrandUndergroundSpaciousCaveTopRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundSpaciousCaveTopRight_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0