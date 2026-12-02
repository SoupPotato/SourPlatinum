#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_icy_cave_bottom_left.h"
#include "res/field/events/events_grand_underground_icy_cave_bottom_left.h"


    ScriptEntry GrandUndergroundIcyCaveBottomLeft_ExitWest
    ScriptEntry GrandUndergroundIcyCaveBottomLeft_ExitSouth
    ScriptEntryEnd

GrandUndergroundIcyCaveBottomLeft_ExitWest:
    LockAll
    ReturnToUnderground DIR_WEST
    End

GrandUndergroundIcyCaveBottomLeft_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0