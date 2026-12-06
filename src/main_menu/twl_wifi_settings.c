#include "main_menu/twl_wifi_settings.h"

#include <nitro.h>
#include <string.h>

#include "constants/charcode.h"
#include "constants/graphics.h"

#include "applications/title_screen.h"
#include "main_menu/application_template.h"
#include "main_menu/main_menu_util.h"

#include "bg_window.h"
#include "font.h"
#include "graphics.h"
#include "gx_layers.h"
#include "heap.h"
#include "main.h"
#include "overlay_manager.h"
#include "render_window.h"
#include "screen_fade.h"
#include "sound.h"
#include "sound_playback.h"
#include "string_gf.h"
#include "system.h"
#include "text.h"
#include "twl_wifi.h"

FS_EXTERN_OVERLAY(game_opening);

#define FRAME_TILE     1
#define FRAME_PLTT     2
#define WIN_BASE_TILE  (FRAME_TILE + STANDARD_WINDOW_TILE_COUNT)
#define TEXT_PLTT      0

#define CLEAR_TILE_BYTES 0x8000
#define LINE_HEIGHT    16
#define LIST_ROWS      11
#define MAX_APS        TWLWIFI_MAX_AP
#define MAX_LIST_ITEMS (MAX_APS + 2 + TWLWIFI_SYS_AP_COUNT)
#define STR_SIZE       128

#define KEY_COLS     10
#define KEY_ROWS     4
#define KEY_CELL_W   24
#define KEY_CELL_H   22
#define KEY_SPECIALS 4
#define KEY_SPECIAL_W 60
#define KEY_SPECIAL_Y (KEY_ROWS * KEY_CELL_H + 6)
#define KEYS_WIN_X   1
#define KEYS_WIN_Y   7
#define KEY_PAGES    3

#define COLOR_NORMAL   TEXT_COLOR(1, 2, 15)
#define COLOR_SELECTED TEXT_COLOR(1, 15, 2)
#define COLOR_DIM      TEXT_COLOR(2, 15, 15)

#define BACKDROP_COLOR GX_RGB(3, 8, 12)

enum SettingsMode {
    MODE_FADE_IN = 0,
    MODE_STARTING,
    MODE_LIST,
    MODE_KEYBOARD,
    MODE_CALC_PMK,
    MODE_CONNECTING,
    MODE_RESULT,
    MODE_MESSAGE,
    MODE_FADE_OUT,
    MODE_EXIT,
};

enum ListItemType {
    LIST_ITEM_SAVED = 0,
    LIST_ITEM_AP,
    LIST_ITEM_SYSTEM,
    LIST_ITEM_SERVER,
};

enum SpecialKey {
    SPECIAL_PAGE = 0,
    SPECIAL_SPACE,
    SPECIAL_DELETE,
    SPECIAL_OK,
};

typedef struct ListItem {
    u8 type;
    u8 apIndex;
} ListItem;

typedef struct TwlWifiSettingsApp {
    BgConfig *bgConfig;
    Window titleWindow;
    Window infoWindow;
    Window helpWindow;
    Window listWindow;
    Window inputWindow;
    Window keysWindow;
    BOOL listWindowActive;
    BOOL keyboardWindowsActive;
    String *str;
    enum SettingsMode mode;
    enum SettingsMode afterMessage;
    TwlWifiSettings saved;
    BOOL hasSaved;
    u8 server;
    TwlWifiAp aps[MAX_APS];
    int apCount;
    ListItem items[MAX_LIST_ITEMS];
    int itemCount;
    int cursor;
    int scroll;
    int refreshTimer;
    TwlWifiAp target;
    BOOL targetUsesSaved;
    BOOL targetIsSystem;
    u8 pmk[32];
    char pass[TWL_WIFI_PASS_MAX + 1];
    int passLen;
    int keyPage;
    int keyRow;
    int keyCol;
    int frames;
} TwlWifiSettingsApp;

static const char *const sKeyPages[KEY_PAGES][KEY_ROWS] = {
    { "1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._@" },
    { "1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._@" },
    { "!?$%&*()+=", "#~:;/,'\"<>", "-_@.      ", "          " },
};

static const char *const sPageNames[KEY_PAGES] = { "ABC", "#+=", "abc" };
static const char *const sSpecialNames[KEY_SPECIALS] = { NULL, "Space", "Del", "OK" };

static charcode_t AsciiToCharcode(u8 c)
{
    static const struct {
        u8 ascii;
        u16 code;
    } sSymbols[] = {
        { ' ', 0x01DE },
        { '!', 0x01AB },
        { '?', 0x01AC },
        { ',', 0x01AD },
        { '.', 0x01AE },
        { '/', 0x01B1 },
        { '(', 0x01B9 },
        { ')', 0x01BA },
        { '+', 0x01BD },
        { '-', 0x01BE },
        { '*', 0x01BF },
        { '#', 0x01C0 },
        { '=', 0x01C1 },
        { '&', 0x01C2 },
        { '~', 0x01C3 },
        { ':', 0x01C4 },
        { ';', 0x01C5 },
        { '@', 0x01D0 },
        { '%', 0x01D2 },
        { '_', 0x01E9 },
        { '$', 0x01A8 },
        { '\'', 0x01B3 },
        { '"', 0x01B5 },
        { '<', 0x01B7 },
        { '>', 0x01B8 },
    };

    if (c >= '0' && c <= '9') {
        return 0x0121 + (c - '0');
    }

    if (c >= 'A' && c <= 'Z') {
        return 0x012B + (c - 'A');
    }

    if (c >= 'a' && c <= 'z') {
        return 0x0145 + (c - 'a');
    }

    for (int i = 0; i < NELEMS(sSymbols); i++) {
        if (sSymbols[i].ascii == c) {
            return sSymbols[i].code;
        }
    }

    return 0x01AC;
}

static void Str_Clear(String *str)
{
    String_Clear(str);
}

static void Str_AddChars(String *str, const u8 *chars, int len)
{
    for (int i = 0; i < len; i++) {
        String_AppendChar(str, AsciiToCharcode(chars[i]));
    }
}

static void Str_AddSsid(String *str, const u8 *ssid, int len)
{
    int shown = len / 2;

    if (shown < 2) {
        shown = 2;
    }

    if (shown > 10) {
        shown = 10;
    }

    if (shown >= len) {
        shown = len > 1 ? len - 1 : len;
    }

    Str_AddChars(str, ssid, shown);

    if (shown < len) {
        String_AppendChar(str, 0x01AF);
    }
}

static void Str_AddMasked(String *str, int len)
{
    for (int i = 0; i < len; i++) {
        String_AppendChar(str, 0x01BF);
    }
}

static void Str_Add(String *str, const char *text)
{
    while (*text) {
        if (*text == '\n') {
            String_AppendChar(str, CHAR_CR);
        } else {
            String_AppendChar(str, AsciiToCharcode((u8)*text));
        }

        text++;
    }
}

static void Str_AddNumber(String *str, u32 value)
{
    char buf[11];
    int pos = 10;

    buf[10] = 0;

    do {
        buf[--pos] = (char)('0' + value % 10);
        value /= 10;
    } while (value != 0 && pos > 0);

    Str_Add(str, buf + pos);
}

static void Str_AddIp(String *str, const u8 *ip)
{
    for (int i = 0; i < 4; i++) {
        if (i != 0) {
            Str_Add(str, ".");
        }

        Str_AddNumber(str, ip[i]);
    }
}

static void PrintAt(Window *window, String *str, int x, int y, TextColor color)
{
    Text_AddPrinterWithParamsAndColor(window, FONT_SYSTEM, str, x, y, TEXT_SPEED_NO_TRANSFER, color, NULL);
}

static void SetWindowText(TwlWifiSettingsApp *app, Window *window, const char *text)
{
    Window_FillTilemap(window, 15);
    Str_Clear(app->str);
    Str_Add(app->str, text);
    PrintAt(window, app->str, 4, 0, COLOR_NORMAL);
    Window_CopyToVRAM(window);
}

static void SetInfoString(TwlWifiSettingsApp *app)
{
    Window_FillTilemap(&app->infoWindow, 15);
    PrintAt(&app->infoWindow, app->str, 4, 0, COLOR_NORMAL);
    Window_CopyToVRAM(&app->infoWindow);
}

static void SetInfo(TwlWifiSettingsApp *app, const char *text)
{
    Str_Clear(app->str);
    Str_Add(app->str, text);
    SetInfoString(app);
}

static void SetHelp(TwlWifiSettingsApp *app, const char *text)
{
    SetWindowText(app, &app->helpWindow, text);
}

static void VBlankCallback(void *data)
{
    Bg_RunScheduledUpdates((BgConfig *)data);
    OS_SetIrqCheckFlag(OS_IE_V_BLANK);
}

static void InitGraphics(TwlWifiSettingsApp *app)
{
    GXBanks vramBanks = {
        GX_VRAM_BG_128_A,
        GX_VRAM_BGEXTPLTT_NONE,
        GX_VRAM_SUB_BG_128_C,
        GX_VRAM_SUB_BGEXTPLTT_NONE,
        GX_VRAM_OBJ_64_E,
        GX_VRAM_OBJEXTPLTT_NONE,
        GX_VRAM_SUB_OBJ_16_I,
        GX_VRAM_SUB_OBJEXTPLTT_NONE,
        GX_VRAM_TEX_0_B,
        GX_VRAM_TEXPLTT_01_FG
    };
    GraphicsModes graphicsModes = {
        GX_DISPMODE_GRAPHICS,
        GX_BGMODE_0,
        GX_BGMODE_0,
        GX_BG0_AS_2D
    };

    GXLayers_SetBanks(&vramBanks);
    SetAllGraphicsModes(&graphicsModes);
    GXLayers_DisableEngineALayers();
    GXLayers_DisableEngineBLayers();

    MainMenuUtil_InitBGLayer(app->bgConfig, BG_LAYER_MAIN_0, BG_SCREEN_SIZE_256x256, GX_BG_SCRBASE_0xf000 * 0x800, GX_BG_CHARBASE_0x00000 * 0x4000);
    Bg_ClearTilesRange(BG_LAYER_MAIN_0, CLEAR_TILE_BYTES, 0, HEAP_ID_MAIN_MENU);
    MainMenuUtil_InitBGLayer(app->bgConfig, BG_LAYER_SUB_0, BG_SCREEN_SIZE_256x256, GX_BG_SCRBASE_0xf000 * 0x800, GX_BG_CHARBASE_0x00000 * 0x4000);
    Bg_ClearTilesRange(BG_LAYER_SUB_0, CLEAR_TILE_BYTES, 0, HEAP_ID_MAIN_MENU);
    Bg_CopyTilemapBufferToVRAM(app->bgConfig, BG_LAYER_MAIN_0);
    Bg_CopyTilemapBufferToVRAM(app->bgConfig, BG_LAYER_SUB_0);

    Text_ResetAllPrinters();
    Font_LoadTextPalette(PAL_LOAD_MAIN_BG, PLTT_OFFSET(TEXT_PLTT), HEAP_ID_MAIN_MENU);
    Font_LoadTextPalette(PAL_LOAD_SUB_BG, PLTT_OFFSET(TEXT_PLTT), HEAP_ID_MAIN_MENU);
    LoadStandardWindowGraphics(app->bgConfig, BG_LAYER_MAIN_0, FRAME_TILE, FRAME_PLTT, STANDARD_WINDOW_SYSTEM, HEAP_ID_MAIN_MENU);
    LoadStandardWindowGraphics(app->bgConfig, BG_LAYER_SUB_0, FRAME_TILE, FRAME_PLTT, STANDARD_WINDOW_SYSTEM, HEAP_ID_MAIN_MENU);

    *HW_BG_A_PLTT_COLOR(0, 0) = BACKDROP_COLOR;
    *HW_BG_B_PLTT_COLOR(0, 0) = BACKDROP_COLOR;

    Window_Add(app->bgConfig, &app->titleWindow, BG_LAYER_MAIN_0, 1, 1, 30, 2, TEXT_PLTT, WIN_BASE_TILE);
    Window_Add(app->bgConfig, &app->infoWindow, BG_LAYER_MAIN_0, 1, 5, 30, 12, TEXT_PLTT, WIN_BASE_TILE + 60);
    Window_Add(app->bgConfig, &app->helpWindow, BG_LAYER_MAIN_0, 1, 19, 30, 4, TEXT_PLTT, WIN_BASE_TILE + 60 + 360);

    Window_DrawStandardFrame(&app->titleWindow, TRUE, FRAME_TILE, FRAME_PLTT);
    Window_DrawStandardFrame(&app->infoWindow, TRUE, FRAME_TILE, FRAME_PLTT);
    Window_DrawStandardFrame(&app->helpWindow, TRUE, FRAME_TILE, FRAME_PLTT);

    SetWindowText(app, &app->titleWindow, "Wi-Fi Connection Settings");
    SetInfo(app, "Starting the DSi wireless module...");
    SetHelp(app, "B: Cancel");

    GXLayers_EngineAToggleLayers(GX_PLANEMASK_BG0, TRUE);
    GXLayers_EngineBToggleLayers(GX_PLANEMASK_BG0, TRUE);
}

static void ClearSubScreen(TwlWifiSettingsApp *app)
{
    if (app->listWindowActive) {
        Window_Remove(&app->listWindow);
        app->listWindowActive = FALSE;
    }

    if (app->keyboardWindowsActive) {
        Window_Remove(&app->inputWindow);
        Window_Remove(&app->keysWindow);
        app->keyboardWindowsActive = FALSE;
    }

    Bg_ClearTilemap(app->bgConfig, BG_LAYER_SUB_0);
    Bg_CopyTilemapBufferToVRAM(app->bgConfig, BG_LAYER_SUB_0);
}

static int SignalBars(s16 rssi)
{
    if (rssi >= -60) {
        return 3;
    }

    if (rssi >= -75) {
        return 2;
    }

    return 1;
}

static const char *SecurityName(u8 security)
{
    switch (security) {
    case TWLWIFI_SEC_OPEN:
        return "Open";
    case TWLWIFI_SEC_WEP:
        return "WEP";
    case TWLWIFI_SEC_WPA:
        return "WPA";
    default:
        return "WPA2";
    }
}

static const TwlWifiSysAp *GetSysAp(int slot)
{
    const TwlWifiStatus *status = TwlWifi_GetStatus();

    if (status == NULL || !status->sysRead) {
        return NULL;
    }

    return &status->sysAps[slot];
}

static BOOL SysApUsable(int slot)
{
    const TwlWifiSysAp *ap = GetSysAp(slot);

    if (ap == NULL) {
        return FALSE;
    }

    return ap->status != 0xFF && ap->ssidLen > 0 && ap->ssidLen <= 32 && ap->crcOk == (TWLWIFI_SYS_AP_CRC1_OK | TWLWIFI_SYS_AP_CRC2_OK);
}

static void BuildList(TwlWifiSettingsApp *app)
{
    app->itemCount = 0;

    app->items[app->itemCount].type = LIST_ITEM_SERVER;
    app->items[app->itemCount].apIndex = 0;
    app->itemCount++;

    if (app->hasSaved) {
        app->items[app->itemCount].type = LIST_ITEM_SAVED;
        app->items[app->itemCount].apIndex = 0;
        app->itemCount++;
    }

    for (int i = 0; i < TWLWIFI_SYS_AP_COUNT; i++) {
        if (SysApUsable(i)) {
            app->items[app->itemCount].type = LIST_ITEM_SYSTEM;
            app->items[app->itemCount].apIndex = (u8)i;
            app->itemCount++;
        }
    }

    for (int i = 0; i < app->apCount && app->itemCount < MAX_LIST_ITEMS; i++) {
        app->items[app->itemCount].type = LIST_ITEM_AP;
        app->items[app->itemCount].apIndex = (u8)i;
        app->itemCount++;
    }

    if (app->cursor >= app->itemCount) {
        app->cursor = app->itemCount > 0 ? app->itemCount - 1 : 0;
    }

    if (app->cursor < app->scroll) {
        app->scroll = app->cursor;
    }

    if (app->cursor >= app->scroll + LIST_ROWS) {
        app->scroll = app->cursor - LIST_ROWS + 1;
    }
}

static void Str_AddServerName(String *str, u8 server)
{
    switch (server) {
    case TWL_WIFI_SERVER_WIIMMFI:
        Str_Add(str, "Wiimmfi");
        break;
    case TWL_WIFI_SERVER_CONSOLE_DNS:
        Str_Add(str, "Console DNS settings");
        break;
    default:
        Str_Add(str, "Pok");
        String_AppendChar(str, CHAR_e_ACUTE);
        Str_Add(str, "mon Classic Network");
        break;
    }
}

static void SaveServer(TwlWifiSettingsApp *app)
{
    if (!app->hasSaved) {
        MI_CpuClear8(&app->saved, sizeof(app->saved));
    }

    app->saved.server = app->server;
    TwlWifiSettings_Save(&app->saved);
}

static void DrawList(TwlWifiSettingsApp *app)
{
    Window *window = &app->listWindow;

    Window_FillTilemap(window, 15);

    if (app->itemCount == 0) {
        Str_Clear(app->str);
        Str_Add(app->str, "Searching...");
        PrintAt(window, app->str, 16, 0, COLOR_DIM);
    }

    for (int row = 0; row < LIST_ROWS; row++) {
        int index = app->scroll + row;
        const ListItem *item;
        int y = row * LINE_HEIGHT;

        if (index >= app->itemCount) {
            break;
        }

        item = &app->items[index];

        if (index == app->cursor) {
            Window_FillRectWithColor(window, 2, 0, y, 240, LINE_HEIGHT);
            String_Clear(app->str);
            String_AppendChar(app->str, 0x011E);
            PrintAt(window, app->str, 2, y, COLOR_SELECTED);
        }

        Str_Clear(app->str);

        if (item->type == LIST_ITEM_SERVER) {
            Str_Add(app->str, "Server: ");
            Str_AddServerName(app->str, app->server);
            PrintAt(window, app->str, 14, y, index == app->cursor ? COLOR_SELECTED : COLOR_NORMAL);
        } else if (item->type == LIST_ITEM_SAVED) {
            Str_Add(app->str, "Saved: ");
            Str_AddSsid(app->str, app->saved.ssid, app->saved.ssidLen);
            PrintAt(window, app->str, 14, y, index == app->cursor ? COLOR_SELECTED : COLOR_NORMAL);
        } else if (item->type == LIST_ITEM_SYSTEM) {
            const TwlWifiSysAp *sys = GetSysAp(item->apIndex);

            Str_Add(app->str, "System ");
            Str_AddNumber(app->str, item->apIndex + 4);
            Str_Add(app->str, ": ");
            Str_AddSsid(app->str, sys->ssid, sys->ssidLen);
            PrintAt(window, app->str, 14, y, index == app->cursor ? COLOR_SELECTED : COLOR_NORMAL);
        } else {
            const TwlWifiAp *ap = &app->aps[item->apIndex];
            int bars = SignalBars(ap->rssi);

            Str_AddSsid(app->str, ap->ssid, ap->ssidLen);
            PrintAt(window, app->str, 14, y, index == app->cursor ? COLOR_SELECTED : COLOR_NORMAL);

            Str_Clear(app->str);
            Str_Add(app->str, SecurityName(ap->security));
            PrintAt(window, app->str, 176, y, index == app->cursor ? COLOR_SELECTED : COLOR_DIM);

            Str_Clear(app->str);

            for (int b = 0; b < 3; b++) {
                String_AppendChar(app->str, b < bars ? 0x01CC : 0x01B0);
            }

            PrintAt(window, app->str, 212, y, index == app->cursor ? COLOR_SELECTED : COLOR_NORMAL);
        }
    }

    Window_CopyToVRAM(window);
}

static void RefreshAps(TwlWifiSettingsApp *app)
{
    app->apCount = TwlWifi_GetApList(app->aps, MAX_APS);
    BuildList(app);
}

static void EnterList(TwlWifiSettingsApp *app)
{
    ClearSubScreen(app);

    Window_Add(app->bgConfig, &app->listWindow, BG_LAYER_SUB_0, 1, 1, 30, 22, TEXT_PLTT, WIN_BASE_TILE);
    Window_DrawStandardFrame(&app->listWindow, TRUE, FRAME_TILE, FRAME_PLTT);
    app->listWindowActive = TRUE;

    Str_Clear(app->str);
    Str_Add(app->str, "Select an access point to connect to.\n\n\"System\" entries use the Internet\nsettings saved on this DSi/3DS system.");
    SetInfoString(app);
    SetHelp(app, app->hasSaved ? "A: Select  B: Cancel  X: Forget access point\nY: Search for access point" : "A: Select  B: Cancel\nY: Search for access point");

    RefreshAps(app);
    DrawList(app);
    app->refreshTimer = 0;
    app->mode = MODE_LIST;
}

static void ShowMessage(TwlWifiSettingsApp *app, enum SettingsMode next)
{
    SetInfoString(app);
    SetHelp(app, "A: OK");
    app->afterMessage = next;
    app->mode = MODE_MESSAGE;
}

static const char *KeyPageRow(int page, int row)
{
    return sKeyPages[page][row];
}

static void DrawKeyCell(TwlWifiSettingsApp *app, int row, int col, BOOL selected)
{
    Window *window = &app->keysWindow;
    int x, y, w;
    TextColor color = selected ? COLOR_SELECTED : COLOR_NORMAL;

    if (row < KEY_ROWS) {
        char c = KeyPageRow(app->keyPage, row)[col];

        x = col * KEY_CELL_W;
        y = row * KEY_CELL_H;
        w = KEY_CELL_W;

        Window_FillRectWithColor(window, selected ? 2 : 15, x + 1, y + 1, w - 2, KEY_CELL_H - 2);

        if (c != ' ') {
            Str_Clear(app->str);
            String_AppendChar(app->str, AsciiToCharcode((u8)c));
            PrintAt(window, app->str, x + (w - (int)Font_CalcStringWidth(FONT_SYSTEM, app->str, 0)) / 2, y + 3, color);
        }
    } else {
        const char *name = col == SPECIAL_PAGE ? sPageNames[app->keyPage] : sSpecialNames[col];

        x = col * KEY_SPECIAL_W;
        y = KEY_SPECIAL_Y;
        w = KEY_SPECIAL_W;

        Window_FillRectWithColor(window, selected ? 2 : 15, x + 1, y + 1, w - 2, KEY_CELL_H - 2);
        Str_Clear(app->str);
        Str_Add(app->str, name);
        PrintAt(window, app->str, x + (w - (int)Font_CalcStringWidth(FONT_SYSTEM, app->str, 0)) / 2, y + 3, color);
    }
}

static void DrawKeys(TwlWifiSettingsApp *app)
{
    Window_FillTilemap(&app->keysWindow, 15);

    for (int row = 0; row < KEY_ROWS; row++) {
        for (int col = 0; col < KEY_COLS; col++) {
            DrawKeyCell(app, row, col, row == app->keyRow && col == app->keyCol);
        }
    }

    for (int col = 0; col < KEY_SPECIALS; col++) {
        DrawKeyCell(app, KEY_ROWS, col, app->keyRow == KEY_ROWS && col == app->keyCol);
    }

    Window_CopyToVRAM(&app->keysWindow);
}

static void DrawInput(TwlWifiSettingsApp *app)
{
    int start = app->passLen > 34 ? app->passLen - 34 : 0;

    Window_FillTilemap(&app->inputWindow, 15);

    Str_Clear(app->str);
    Str_Add(app->str, "Password (");
    Str_AddNumber(app->str, app->passLen);
    Str_Add(app->str, ")");
    PrintAt(&app->inputWindow, app->str, 4, 0, COLOR_DIM);

    Str_Clear(app->str);
    Str_AddMasked(app->str, app->passLen - start);
    String_AppendChar(app->str, 0x01E9);
    PrintAt(&app->inputWindow, app->str, 4, LINE_HEIGHT, COLOR_NORMAL);

    Window_CopyToVRAM(&app->inputWindow);
}

static void EnterKeyboard(TwlWifiSettingsApp *app)
{
    ClearSubScreen(app);

    Window_Add(app->bgConfig, &app->inputWindow, BG_LAYER_SUB_0, 1, 1, 30, 4, TEXT_PLTT, WIN_BASE_TILE);
    Window_Add(app->bgConfig, &app->keysWindow, BG_LAYER_SUB_0, KEYS_WIN_X, KEYS_WIN_Y, 30, 16, TEXT_PLTT, WIN_BASE_TILE + 120);
    Window_DrawStandardFrame(&app->inputWindow, TRUE, FRAME_TILE, FRAME_PLTT);
    Window_DrawStandardFrame(&app->keysWindow, TRUE, FRAME_TILE, FRAME_PLTT);
    app->keyboardWindowsActive = TRUE;

    Str_Clear(app->str);
    Str_Add(app->str, "Enter the password for\n");
    Str_AddSsid(app->str, app->target.ssid, app->target.ssidLen);
    Str_Add(app->str, "\n\nPasswords are 8 to 63 characters long.");
    SetInfoString(app);
    SetHelp(app, "A: Type  B: Delete  START: OK\nL/R: Change letters");

    app->passLen = 0;
    app->pass[0] = 0;
    app->keyPage = 0;
    app->keyRow = 1;
    app->keyCol = 0;

    DrawInput(app);
    DrawKeys(app);
    app->mode = MODE_KEYBOARD;
}

static void StartConnect(TwlWifiSettingsApp *app)
{
    ClearSubScreen(app);

    Str_Clear(app->str);
    Str_Add(app->str, "Connecting to\n");
    Str_AddSsid(app->str, app->target.ssid, app->target.ssidLen);
    Str_Add(app->str, "...\n\nPlease wait.");
    SetInfoString(app);
    SetHelp(app, "");

    app->frames = 0;

    if (app->target.security == TWLWIFI_SEC_OPEN) {
        TwlWifi_Connect(&app->target, NULL);
        app->mode = MODE_CONNECTING;
    } else if (app->targetUsesSaved) {
        TwlWifi_Connect(&app->target, app->pmk);
        app->mode = MODE_CONNECTING;
    } else {
        app->mode = MODE_CALC_PMK;
    }
}

static BOOL FindSavedAp(TwlWifiSettingsApp *app)
{
    for (int i = 0; i < app->apCount; i++) {
        if (app->aps[i].ssidLen == app->saved.ssidLen && memcmp(app->aps[i].ssid, app->saved.ssid, app->saved.ssidLen) == 0) {
            app->target = app->aps[i];
            return TRUE;
        }
    }

    return FALSE;
}

static void SelectListItem(TwlWifiSettingsApp *app)
{
    const ListItem *item;

    if (app->itemCount == 0) {
        return;
    }

    item = &app->items[app->cursor];
    Sound_PlayEffect(SE_CONFIRM_sseq_3);

    if (item->type == LIST_ITEM_SERVER) {
        app->server = (u8)((app->server + 1) % TWL_WIFI_SERVER_COUNT);
        SaveServer(app);
        DrawList(app);
        return;
    }

    if (item->type == LIST_ITEM_SAVED) {
        if (!FindSavedAp(app)) {
            Str_Clear(app->str);
            Str_Add(app->str, "The saved access point\n");
            Str_AddSsid(app->str, app->saved.ssid, app->saved.ssidLen);
            Str_Add(app->str, "\nwas not found. Try searching again.");
            ShowMessage(app, MODE_LIST);
            return;
        }

        MI_CpuCopy8(app->saved.pmk, app->pmk, sizeof(app->pmk));
        app->targetUsesSaved = TRUE;
        app->targetIsSystem = FALSE;
        StartConnect(app);
        return;
    }

    if (item->type == LIST_ITEM_SYSTEM) {
        const TwlWifiSysAp *sys = GetSysAp(item->apIndex);
        BOOL found = FALSE;

        for (int i = 0; i < app->apCount; i++) {
            if (app->aps[i].ssidLen == sys->ssidLen && memcmp(app->aps[i].ssid, sys->ssid, sys->ssidLen) == 0) {
                app->target = app->aps[i];
                found = TRUE;
                break;
            }
        }

        if (!found) {
            Str_Clear(app->str);
            Str_Add(app->str, "The access point\n");
            Str_AddSsid(app->str, sys->ssid, sys->ssidLen);
            Str_Add(app->str, "\nwas not found. Try searching again.");
            ShowMessage(app, MODE_LIST);
            return;
        }

        if (sys->wepMode != 0 || app->target.security == TWLWIFI_SEC_WEP) {
            Str_Clear(app->str);
            Str_Add(app->str, "WEP access points are not supported.\nPlease use WPA or WPA2.");
            ShowMessage(app, MODE_LIST);
            return;
        }

        app->targetIsSystem = TRUE;
        app->targetUsesSaved = TRUE;
        MI_CpuCopy8(sys->pmk, app->pmk, sizeof(app->pmk));
        StartConnect(app);
        return;
    }

    app->target = app->aps[item->apIndex];
    app->targetUsesSaved = FALSE;
    app->targetIsSystem = FALSE;

    if (app->target.security == TWLWIFI_SEC_WEP) {
        Str_Clear(app->str);
        Str_Add(app->str, "WEP access points are not supported.\nPlease use WPA or WPA2.");
        ShowMessage(app, MODE_LIST);
        return;
    }

    if (app->target.security == TWLWIFI_SEC_OPEN) {
        StartConnect(app);
        return;
    }

    EnterKeyboard(app);
}

static void UpdateList(TwlWifiSettingsApp *app)
{
    int prevCursor = app->cursor;
    BOOL redraw = FALSE;

    if (JOY_REPEAT(PAD_KEY_UP) && app->cursor > 0) {
        app->cursor--;
    } else if (JOY_REPEAT(PAD_KEY_DOWN) && app->cursor + 1 < app->itemCount) {
        app->cursor++;
    }

    if (app->cursor != prevCursor) {
        Sound_PlayEffect(SE_CONFIRM_sseq_3);
        BuildList(app);
        redraw = TRUE;
    }

    if (JOY_NEW(PAD_BUTTON_A)) {
        SelectListItem(app);
        return;
    }

    if (JOY_NEW(PAD_BUTTON_B)) {
        Sound_PlayEffect(SE_CONFIRM_sseq_3);
        app->mode = MODE_FADE_OUT;
        StartScreenFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_OUT, FADE_TYPE_BRIGHTNESS_OUT, COLOR_BLACK, 6, 1, HEAP_ID_MAIN_MENU);
        return;
    }

    if (JOY_NEW(PAD_BUTTON_Y)) {
        Sound_PlayEffect(SE_CONFIRM_sseq_3);
        TwlWifi_Scan();
        app->apCount = 0;
        app->cursor = 0;
        app->scroll = 0;
        BuildList(app);
        redraw = TRUE;
    }

    if (JOY_NEW(PAD_BUTTON_X) && app->hasSaved) {
        Sound_PlayEffect(SE_CONFIRM_sseq_3);
        MI_CpuClear8(&app->saved, sizeof(app->saved));
        app->saved.server = app->server;
        TwlWifiSettings_Save(&app->saved);
        app->hasSaved = FALSE;
        Str_Clear(app->str);
        Str_Add(app->str, "The saved access point was forgotten.");
        ShowMessage(app, MODE_LIST);
        return;
    }

    if (++app->refreshTimer >= 30) {
        app->refreshTimer = 0;
        RefreshAps(app);
        redraw = TRUE;
    }

    if (redraw) {
        DrawList(app);
    }
}

static void KeyboardType(TwlWifiSettingsApp *app, char c)
{
    if (app->passLen >= TWL_WIFI_PASS_MAX) {
        return;
    }

    app->pass[app->passLen++] = c;
    app->pass[app->passLen] = 0;
    Sound_PlayEffect(SEQ_SE_DP_NAMEIN_01_sseq);
    DrawInput(app);
}

static void KeyboardDelete(TwlWifiSettingsApp *app)
{
    if (app->passLen == 0) {
        Sound_PlayEffect(SE_CONFIRM_sseq_3);
        EnterList(app);
        return;
    }

    app->pass[--app->passLen] = 0;
    Sound_PlayEffect(SE_CONFIRM_sseq_3);
    DrawInput(app);
}

static void KeyboardConfirm(TwlWifiSettingsApp *app)
{
    if (app->passLen < TWL_WIFI_PASS_MIN) {
        Sound_PlayEffect(SEQ_SE_DP_BOX03_sseq);
        return;
    }

    Sound_PlayEffect(SE_CONFIRM_sseq_3);
    StartConnect(app);
}

static void KeyboardChangePage(TwlWifiSettingsApp *app, int dir)
{
    app->keyPage = (app->keyPage + KEY_PAGES + dir) % KEY_PAGES;
    Sound_PlayEffect(SE_CONFIRM_sseq_3);
    DrawKeys(app);
}

static void KeyboardPress(TwlWifiSettingsApp *app, int row, int col)
{
    if (row < KEY_ROWS) {
        char c = KeyPageRow(app->keyPage, row)[col];

        if (c != ' ') {
            KeyboardType(app, c);
        }

        return;
    }

    switch (col) {
    case SPECIAL_PAGE:
        KeyboardChangePage(app, 1);
        break;
    case SPECIAL_SPACE:
        KeyboardType(app, ' ');
        break;
    case SPECIAL_DELETE:
        KeyboardDelete(app);
        break;
    case SPECIAL_OK:
        KeyboardConfirm(app);
        break;
    }
}

static BOOL KeyboardTouch(TwlWifiSettingsApp *app, int *row, int *col)
{
    int x, y;

    if (!gSystem.touchPressed) {
        return FALSE;
    }

    x = gSystem.touchX - KEYS_WIN_X * 8;
    y = gSystem.touchY - KEYS_WIN_Y * 8;

    if (x < 0 || x >= KEY_COLS * KEY_CELL_W || y < 0) {
        return FALSE;
    }

    if (y < KEY_ROWS * KEY_CELL_H) {
        *row = y / KEY_CELL_H;
        *col = x / KEY_CELL_W;
        return TRUE;
    }

    if (y >= KEY_SPECIAL_Y && y < KEY_SPECIAL_Y + KEY_CELL_H) {
        *row = KEY_ROWS;
        *col = x / KEY_SPECIAL_W;
        return *col < KEY_SPECIALS;
    }

    return FALSE;
}

static void KeyboardMoveCursor(TwlWifiSettingsApp *app, int row, int col)
{
    if (row == app->keyRow && col == app->keyCol) {
        return;
    }

    DrawKeyCell(app, app->keyRow, app->keyCol, FALSE);
    app->keyRow = row;
    app->keyCol = col;
    DrawKeyCell(app, app->keyRow, app->keyCol, TRUE);
    Window_CopyToVRAM(&app->keysWindow);
}

static void UpdateKeyboard(TwlWifiSettingsApp *app)
{
    int row = app->keyRow;
    int col = app->keyCol;
    int touchRow, touchCol;

    if (KeyboardTouch(app, &touchRow, &touchCol)) {
        KeyboardMoveCursor(app, touchRow, touchCol);
        KeyboardPress(app, touchRow, touchCol);
        return;
    }

    if (JOY_REPEAT(PAD_KEY_LEFT)) {
        int count = row < KEY_ROWS ? KEY_COLS : KEY_SPECIALS;
        col = (col + count - 1) % count;
    } else if (JOY_REPEAT(PAD_KEY_RIGHT)) {
        int count = row < KEY_ROWS ? KEY_COLS : KEY_SPECIALS;
        col = (col + 1) % count;
    } else if (JOY_REPEAT(PAD_KEY_UP)) {
        if (row == KEY_ROWS) {
            col = col * KEY_SPECIAL_W / KEY_CELL_W + 1;
        }

        row = (row + KEY_ROWS) % (KEY_ROWS + 1);
    } else if (JOY_REPEAT(PAD_KEY_DOWN)) {
        row = (row + 1) % (KEY_ROWS + 1);

        if (row == KEY_ROWS) {
            col = col * KEY_CELL_W / KEY_SPECIAL_W;
        } else if (row == 0 && app->keyRow == KEY_ROWS) {
            col = col * KEY_SPECIAL_W / KEY_CELL_W + 1;
        }
    }

    if (col >= (row < KEY_ROWS ? KEY_COLS : KEY_SPECIALS)) {
        col = (row < KEY_ROWS ? KEY_COLS : KEY_SPECIALS) - 1;
    }

    if (row != app->keyRow || col != app->keyCol) {
        Sound_PlayEffect(SE_CONFIRM_sseq_3);
        KeyboardMoveCursor(app, row, col);
        return;
    }

    if (JOY_NEW(PAD_BUTTON_A)) {
        KeyboardPress(app, row, col);
    } else if (JOY_NEW(PAD_BUTTON_B)) {
        KeyboardDelete(app);
    } else if (JOY_NEW(PAD_BUTTON_START)) {
        KeyboardConfirm(app);
    } else if (JOY_NEW(PAD_BUTTON_R)) {
        KeyboardChangePage(app, 1);
    } else if (JOY_NEW(PAD_BUTTON_L)) {
        KeyboardChangePage(app, -1);
    }
}

static void ShowResult(TwlWifiSettingsApp *app, BOOL success)
{
    enum TwlWifiState state = TwlWifi_GetState();

    Str_Clear(app->str);

    if (success) {
        const TwlWifiIpConfig *ip = TwlWifi_GetIpConfig();

        if (!app->targetUsesSaved && !app->targetIsSystem) {
            MI_CpuClear8(&app->saved, sizeof(app->saved));
            app->saved.valid = 1;
            app->saved.security = app->target.security;
            app->saved.ssidLen = app->target.ssidLen;
            MI_CpuCopy8(app->target.ssid, app->saved.ssid, app->target.ssidLen);
            MI_CpuCopy8(app->pmk, app->saved.pmk, sizeof(app->pmk));

            if (app->target.security == TWLWIFI_SEC_OPEN) {
                MI_CpuClear8(app->saved.pmk, sizeof(app->saved.pmk));
            }

            app->saved.server = app->server;
            app->hasSaved = TwlWifiSettings_Save(&app->saved);
        }

        Sound_PlayEffect(SEQ_SE_DP_PC_LOGIN_sseq);
        Str_Add(app->str, "Connected to\n");
        Str_AddSsid(app->str, app->target.ssid, app->target.ssidLen);
        Str_Add(app->str, "\nIP address: ");
        Str_AddIp(app->str, ip->ip);
        Str_Add(app->str, "\nGateway: ");
        Str_AddIp(app->str, ip->gateway);
        Str_Add(app->str, "\nDNS: ");
        Str_AddIp(app->str, ip->dns[0]);

        if (!app->targetUsesSaved && !app->targetIsSystem) {
            Str_Add(app->str, app->hasSaved ? "\nThe settings have been saved." : "\nThe settings could not be saved.");
        }

        if (app->targetIsSystem) {
            Str_Add(app->str, "\nUsing the system Wi-Fi settings.");
        }
    } else if (state == TWL_WIFI_STATE_FAILED_DHCP) {
        Sound_PlayEffect(SEQ_SE_DP_BOX03_sseq);
        Str_Add(app->str, "Connected, but no IP address was\nreceived from the access point.\nPlease try again.");
    } else {
        Sound_PlayEffect(SEQ_SE_DP_BOX03_sseq);
        Str_Add(app->str, "Could not connect to the access point.\nCheck the password and try again.\n\nError code: ");
        Str_AddNumber(app->str, TwlWifi_GetDisconnectReason());
    }

    MI_CpuClear8(app->pass, sizeof(app->pass));
    app->passLen = 0;

    SetInfoString(app);
    SetHelp(app, "A: OK");
    app->mode = MODE_RESULT;
}

static BOOL TwlWifiSettings_Init(ApplicationManager *appMan, int *state)
{
    TwlWifiSettingsApp *app;

    Heap_Create(HEAP_ID_APPLICATION, HEAP_ID_MAIN_MENU, HEAP_SIZE_MAIN_MENU);

    app = ApplicationManager_NewData(appMan, sizeof(TwlWifiSettingsApp), HEAP_ID_MAIN_MENU);
    memset(app, 0, sizeof(TwlWifiSettingsApp));

    SetScreenColorBrightness(DS_SCREEN_MAIN, COLOR_BLACK);
    SetScreenColorBrightness(DS_SCREEN_SUB, COLOR_BLACK);

    app->bgConfig = BgConfig_New(HEAP_ID_MAIN_MENU);
    app->str = String_Init(STR_SIZE * 2, HEAP_ID_MAIN_MENU);
    app->hasSaved = TwlWifiSettings_Load(&app->saved);
    app->server = (u8)TwlWifiSettings_LoadServer();

    if (app->hasSaved && app->saved.ssidLen == 0) {
        app->hasSaved = FALSE;
    }

    InitGraphics(app);
    SetVBlankCallback(VBlankCallback, app->bgConfig);
    Sound_SetSceneAndPlayBGM(SOUND_SCENE_11, SEQ_WIFILOBBY_sseq, 1);

    if (!TwlWifi_Start(HEAP_ID_MAIN_MENU)) {
        SetInfo(app, "The DSi wireless module is not available.\nSet the game to run in DSi mode.");
    }

    StartScreenFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_IN, FADE_TYPE_BRIGHTNESS_IN, COLOR_BLACK, 6, 1, HEAP_ID_MAIN_MENU);
    app->mode = MODE_FADE_IN;

    return TRUE;
}

static BOOL TwlWifiSettings_Main(ApplicationManager *appMan, int *state)
{
    TwlWifiSettingsApp *app = ApplicationManager_Data(appMan);
    enum TwlWifiState wifiState;

    TwlWifi_Update();
    wifiState = TwlWifi_GetState();

    switch (app->mode) {
    case MODE_FADE_IN:
        if (IsScreenFadeDone()) {
            app->mode = MODE_STARTING;
        }
        break;
    case MODE_STARTING:
        if (wifiState == TWL_WIFI_STATE_SCANNING) {
            EnterList(app);
        } else if (wifiState == TWL_WIFI_STATE_FAILED_INIT || wifiState == TWL_WIFI_STATE_OFF) {
            if (wifiState == TWL_WIFI_STATE_FAILED_INIT) {
                SetInfo(app, "The DSi wireless module could not be\nstarted.");
            }

            if (JOY_NEW(PAD_BUTTON_B | PAD_BUTTON_A)) {
                app->mode = MODE_FADE_OUT;
                StartScreenFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_OUT, FADE_TYPE_BRIGHTNESS_OUT, COLOR_BLACK, 6, 1, HEAP_ID_MAIN_MENU);
            }
        } else if (JOY_NEW(PAD_BUTTON_B)) {
            app->mode = MODE_FADE_OUT;
            StartScreenFade(FADE_BOTH_SCREENS, FADE_TYPE_BRIGHTNESS_OUT, FADE_TYPE_BRIGHTNESS_OUT, COLOR_BLACK, 6, 1, HEAP_ID_MAIN_MENU);
        }
        break;
    case MODE_LIST:
        UpdateList(app);
        break;
    case MODE_KEYBOARD:
        UpdateKeyboard(app);
        break;
    case MODE_CALC_PMK:
        if (++app->frames >= 2) {
            u8 computed[32];

            TwlWifi_CalcPmk((const u8 *)app->pass, app->passLen, app->target.ssid, app->target.ssidLen, computed);

            MI_CpuCopy8(computed, app->pmk, sizeof(computed));
            MI_CpuClear8(computed, sizeof(computed));
            TwlWifi_Connect(&app->target, app->pmk);
            app->mode = MODE_CONNECTING;
        }
        break;
    case MODE_CONNECTING:
        if (wifiState == TWL_WIFI_STATE_CONNECTED) {
            ShowResult(app, TRUE);
        } else if (wifiState == TWL_WIFI_STATE_FAILED_ASSOC || wifiState == TWL_WIFI_STATE_FAILED_DHCP) {
            ShowResult(app, FALSE);
        }
        break;
    case MODE_RESULT:
        if (JOY_NEW(PAD_BUTTON_A | PAD_BUTTON_B)) {
            Sound_PlayEffect(SE_CONFIRM_sseq_3);
            TwlWifi_Scan();
            app->cursor = 0;
            app->scroll = 0;
            EnterList(app);
        }
        break;
    case MODE_MESSAGE:
        if (JOY_NEW(PAD_BUTTON_A | PAD_BUTTON_B)) {
            Sound_PlayEffect(SE_CONFIRM_sseq_3);

            if (app->afterMessage == MODE_LIST) {
                EnterList(app);
            } else {
                app->mode = app->afterMessage;
            }
        }
        break;
    case MODE_FADE_OUT:
        if (IsScreenFadeDone()) {
            app->mode = MODE_EXIT;
        }
        break;
    case MODE_EXIT:
        return TRUE;
    }

    return FALSE;
}

static BOOL TwlWifiSettings_Exit(ApplicationManager *appMan, int *state)
{
    TwlWifiSettingsApp *app = ApplicationManager_Data(appMan);

    TwlWifi_Stop();
    SetVBlankCallback(NULL, NULL);
    Sound_StopBGM(SEQ_WIFILOBBY_sseq, 0);

    ClearSubScreen(app);
    Window_Remove(&app->titleWindow);
    Window_Remove(&app->infoWindow);
    Window_Remove(&app->helpWindow);
    Bg_FreeTilemapBuffer(app->bgConfig, BG_LAYER_MAIN_0);
    Bg_FreeTilemapBuffer(app->bgConfig, BG_LAYER_SUB_0);
    Heap_Free(app->bgConfig);
    String_Free(app->str);

    MI_CpuClear8(app->pass, sizeof(app->pass));
    MI_CpuClear8(app->pmk, sizeof(app->pmk));

    ApplicationManager_FreeData(appMan);
    Heap_Destroy(HEAP_ID_MAIN_MENU);

    EnqueueApplication(FS_OVERLAY_ID(game_opening), &gTitleScreenAppTemplate);

    return TRUE;
}

const ApplicationManagerTemplate gTwlWifiSettingsAppTemplate = {
    TwlWifiSettings_Init,
    TwlWifiSettings_Main,
    TwlWifiSettings_Exit,
    FS_OVERLAY_ID_NONE
};
