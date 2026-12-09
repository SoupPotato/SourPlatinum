#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_spacious_cave_far_top_left.h"
#include "res/field/events/events_grand_underground_spacious_cave_far_top_left.h"


    ScriptEntry GrandUndergroundSpaciousCaveFarTopLeft_ExitEast
    ScriptEntryEnd

GrandUndergroundSpaciousCaveFarTopLeft_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

    .balign 4, 0