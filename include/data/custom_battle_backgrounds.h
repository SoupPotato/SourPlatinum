#ifndef POKEPLATINUM_DATA_CUSTOM_BATTLE_BACKGROUNDS_H
#define POKEPLATINUM_DATA_CUSTOM_BATTLE_BACKGROUNDS_H

#include "generated/battle_backgrounds.h"

#define CUSTOM_BATTLE_BACKGROUND_FIRST    (BACKGROUND_BATTLE_HALL + 1)
#define CUSTOM_BATTLE_BACKGROUND_PALETTES 342

static inline enum BattleBackground BattleBackground_Source(enum BattleBackground background)
{
    switch (background) {
    case BACKGROUND_ICY_CAVE:
        return BACKGROUND_AARON;
    default:
        return background;
    }
}

static inline int BattleBackground_TilesNarcIndex(enum BattleBackground background)
{
    return 3 + BattleBackground_Source(background);
}

static inline int BattleBackground_PaletteNarcIndex(enum BattleBackground background, int timeOffset)
{
    if (background >= CUSTOM_BATTLE_BACKGROUND_FIRST) {
        return CUSTOM_BATTLE_BACKGROUND_PALETTES + (background - CUSTOM_BATTLE_BACKGROUND_FIRST) * 4 + timeOffset;
    }

    return 172 + background * 3 + timeOffset;
}

static inline int BattleBackground_SubscreenPaletteNarcIndex(enum BattleBackground background, int vanillaIndex)
{
    if (background >= CUSTOM_BATTLE_BACKGROUND_FIRST) {
        return CUSTOM_BATTLE_BACKGROUND_PALETTES + (background - CUSTOM_BATTLE_BACKGROUND_FIRST) * 4 + 3;
    }

    return vanillaIndex;
}

#endif // POKEPLATINUM_DATA_CUSTOM_BATTLE_BACKGROUNDS_H
