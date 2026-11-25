#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_icy_cave_top_left.h"
#include "res/field/events/events_grand_underground_icy_cave_top_left.h"


    ScriptEntry GrandUndergroundIcyCaveTopLeft_ExitEast
    ScriptEntry GrandUndergroundIcyCaveTopLeft_ExitSouth
    ScriptEntryEnd

GrandUndergroundIcyCaveTopLeft_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundIcyCaveTopLeft_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0