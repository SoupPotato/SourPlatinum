#include "macros/scrcmd.inc"
#include "res/text/bank/grand_underground_icy_cave_bottom_right.h"
#include "res/field/events/events_grand_underground_icy_cave_bottom_right.h"


    ScriptEntry GrandUndergroundIcyCaveBottomRight_ExitEast
    ScriptEntry GrandUndergroundIcyCaveBottomRight_ExitSouth
    ScriptEntryEnd

GrandUndergroundIcyCaveBottomRight_ExitEast:
    LockAll
    ReturnToUnderground DIR_EAST
    End

GrandUndergroundIcyCaveBottomRight_ExitSouth:
    LockAll
    ReturnToUnderground DIR_SOUTH
    End

    .balign 4, 0