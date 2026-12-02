#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_icy_cave_top_right.h"
#include "res/field/events/events_grand_underground_icy_cave_top_right.h"


    ScriptEntry GrandUndergroundIcyCaveTopRight_ExitEast
    ScriptEntry GrandUndergroundIcyCaveTopRight_ExitSouth
    ScriptEntryEnd

GrandUndergroundIcyCaveTopRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundIcyCaveTopRight_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0