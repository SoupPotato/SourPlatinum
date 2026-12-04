#include <nitro.h>

#define TWL_SYSTEM_AREA 0x02FFF000
#define NTR_SYSTEM_AREA 0x027FF000

static void CopyWords(u32 start, u32 end)
{
    vu32 *src = (vu32 *)(TWL_SYSTEM_AREA + start);
    vu32 *dst = (vu32 *)(NTR_SYSTEM_AREA + start);

    for (u32 i = 0; i < (end - start) / 4; i++) {
        dst[i] = src[i];
    }
}

void NitroStartUp(void)
{
    if (*(vu32 *)(NTR_SYSTEM_AREA + 0xE0C) != 0) {
        return;
    }

    DC_StoreAll();
    OS_DisableProtectionUnit();

    if (*(vu32 *)(TWL_SYSTEM_AREA + 0xE0C) != 0) {
        u32 cardId = *(vu32 *)(TWL_SYSTEM_AREA + 0xC00);

        CopyWords(0xA80, 0xC00);
        CopyWords(0xC40, 0xD80);
        CopyWords(0xE00, 0xF60);

        *(vu32 *)(NTR_SYSTEM_AREA + 0x800) = cardId;
        *(vu32 *)(NTR_SYSTEM_AREA + 0x804) = cardId;
        *(vu32 *)(NTR_SYSTEM_AREA + 0xC00) = cardId;
        *(vu32 *)(NTR_SYSTEM_AREA + 0xC04) = cardId;
    }

    OS_EnableProtectionUnit();
    DC_InvalidateRange((void *)(NTR_SYSTEM_AREA + 0x800), 0x780);
}
