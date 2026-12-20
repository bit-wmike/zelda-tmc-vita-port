/*
 * Vita UI layer: options & cheat menu, map/status overlay, touch handling.
 *
 * Runs on the game thread at frame boundaries (TmcVita_OnInputPolled), so
 * cheats and menu actions may touch game state directly. While the menu or
 * the overlay is open the game is frozen (TmcVita_ShouldFreeze) and audio is
 * paused by the shared VBlank loop.
 */
#include "tmc_platform.h"
#include "tmc_gfx.h"
#include "tmc_diag.h"

#include "port_debug_actions.h"
#include "port_debug_query.h"
#include "port_dump_state.h"
#include "port_reborn.h"
#include "port_runtime_config.h"
#include "port_second_screen.h"
#include "port_second_screen_state.h"

#include "main.h"
#include "player.h"
#include "save.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- externs from the rest of the Vita layer ---- */
extern uint32_t TmcVita_RawKeysHeld(void);
extern int TmcVita_FrameWidth(void);
extern int TmcVita_FrameHeight(void);
extern double Port_PPU_3DS_CurrentFps(void);
extern bool Platform3DS_TurboHeld(void);
extern void Platform3DS_SetTurboMultiplier(unsigned m);
extern void TmcVita_RequestQuit(void);
extern void DoSoftReset(void);
extern u32 WriteSaveFile(u32 index, SaveFile* saveFile);
extern void UpdateGlobalProgress(void);
extern bool Port_DumpState3DS_Write(const char* dumpDirectory);
extern PortDumpStateResult Port_DumpState3DS_LoadLatest(void);
extern void Port_SecondScreen_OnTap(int x, int y, int longPress);
extern int Port_SecondScreenTheme_Ready(void);
extern void Port_Audio_SetMasterVolume(float volume);
extern void Port_PPU_SetColorCorrection(bool enabled);
extern bool Port_Config_VitaRearTouch(void);
extern void Port_Config_SetVitaRearTouch(bool on);
extern bool Port_Config_VitaHintSeen(void);
extern void Port_Config_SetVitaHintSeen(void);
extern void Port_Config_SetVitaDisplayStyle(int style);
extern bool Port_Config_VitaFullView(void);
extern void Port_Config_SetVitaFullView(bool on);
extern bool Port_Config_VitaHalfRate(void);
extern void Port_Config_SetVitaHalfRate(bool on);
extern int Port_Config_Get3DSDisplayStyle(void);
extern int Port_DebugAction_AreaIsWarpable(unsigned char area);
extern void Port_SecondScreen_CycleTab(void);
extern bool Port_Config_AutosaveEnabled(void);
extern void Port_Config_SetAutosaveEnabled(bool enabled);

/* ======================================================================
 * State
 * ====================================================================== */
enum { UI_NONE, UI_MENU, UI_OVERLAY };
static int sMode = UI_NONE;
static bool sClosing; /* wait for all buttons released before resuming */

static char sToast[96];
static uint64_t sToastUntil;

static bool sCheatHearts, sCheatRupees, sCheatAmmo, sCheatNoclip;
static int sWarpChoice;
static uint32_t sOverlay[544 * 960];
static uint32_t sOverlayTick;
/* The overlay is a full 960x544 software paint (~25 ms on the Vita). It is
 * repainted at once after any input and otherwise every third frame (its
 * small animations); the frames in between show the cached picture, so the
 * screen keeps 60 FPS. The game frame below it is not rendered at all. */
static unsigned sOverlayAge = 99;
static bool sOverlayRepainted;
static bool sOverlayForce = true;

/* touch tracking */
static bool sTouchWasActive;
static bool sDragging; /* overlay map drag in progress */
static int sDragLastX, sDragLastY;
extern void Port_SecondScreen_MapPan(float dx, float dy);
extern void Port_SecondScreen_MapZoom(int dir);
/* Host test hook: one drag step of (dx, dy) finger pixels on the map. */
void TmcVitaUi_TestOverlayDrag(int dx, int dy) { Port_SecondScreen_MapPan((float)-dx, (float)-dy); }
static int sTouchStartX, sTouchStartY, sTouchX, sTouchY;
static uint64_t sTouchStartUs;
static bool sTouchMoved;

static void ToastFor(const char* text, uint64_t us) {
    TmcDiag_Logf("[ui] %s\n", text);
    snprintf(sToast, sizeof(sToast), "%s", text);
    sToastUntil = TmcSys_TimeUs() + us;
}
static void Toast(const char* text) { ToastFor(text, 2000000u); }

static bool InGame(void) { return gMain.task == TASK_GAME; }

/* ======================================================================
 * Menu model
 * ====================================================================== */
typedef enum { IT_TOGGLE, IT_CHOICE, IT_ACTION, IT_SLIDER } ItemType;

typedef struct MenuItem {
    ItemType type;
    const char* label;
    const char* help;
    int (*get)(void);                       /* toggle/choice/slider value */
    void (*set)(int value);                 /* toggle/choice/slider */
    void (*action)(void);                   /* IT_ACTION; on IT_CHOICE: Kreuz runs it */
    const char* const* choices;             /* IT_CHOICE labels */
    int min, max, step;                     /* IT_CHOICE count via max, IT_SLIDER range;
                                               IT_ACTION: step 1 = needs a second press */
    bool needsGame;                         /* only in gameplay */
} MenuItem;

typedef struct MenuTab {
    const char* title;
    const MenuItem* items;
    int count;
} MenuTab;

/* ---- getters / setters ---- */
/* Bildstil: index 0 (plain bilinear, "Weich") was dropped; slot 0 is unused. */
static const char* const kStyleNames[] = { "Scharf", "Scharf", "Pixelgenau" };
static int GetStyle(void) { return Port_Config_Get3DSDisplayStyle() == 2 ? 2 : 1; }
static void SetStyle(int v) { Port_Config_SetVitaDisplayStyle(v == 2 ? 2 : 1); }
/* One choice for the view: Weitsicht needs Breitbild underneath. */
static const char* const kViewNames[] = { "GBA", "Breitbild", "Weitsicht" };
static int GetView(void) {
    if (!Port_Config_WidescreenEnabled()) return 0;
    return Port_Config_VitaFullView() ? 2 : 1;
}
static void SetView(int v) {
    Port_Config_SetWidescreenEnabled(v >= 1);
    Port_Config_SetVitaFullView(v == 2);
}
static const char* const kRateNames[] = { "60 FPS", "30 FPS" };
static int GetHalfRate(void) { return Port_Config_VitaHalfRate(); }
static void SetHalfRate(int v) { Port_Config_SetVitaHalfRate(v != 0); }
static int GetColor(void) { return Port_Config_GetColorCorrection(); }
static void SetColor(int v) {
    Port_Config_SetColorCorrection(v != 0);
    Port_PPU_SetColorCorrection(v != 0);
}
static int GetVolume(void) { return (int)(Port_Config_GetMasterVolume() * 100.0f + 0.5f); }
static void SetVolume(int v) {
    Port_Config_SetMasterVolume((float)v / 100.0f);
    Port_Audio_SetMasterVolume((float)v / 100.0f);
}
static int GetFps(void) { return Port_Config_GetShowFps(); }
static void SetFps(int v) { Port_Config_SetShowFps(v != 0); }
static int GetRear(void) { return Port_Config_VitaRearTouch(); }
static void SetRear(int v) { Port_Config_SetVitaRearTouch(v != 0); }
static int GetTurbo(void) { return (int)Port_Config_GetTurboMultiplier(); }
static void SetTurbo(int v) {
    Port_Config_SetTurboMultiplier((unsigned)v);
    Platform3DS_SetTurboMultiplier((unsigned)v);
}
static int GetHoldText(void) { return Port_Config_GetHoldToAdvanceText(); }
static void SetHoldText(int v) { Port_Config_SetHoldToAdvanceText(v != 0); }
static int GetAutosave(void) { return Port_Config_AutosaveEnabled(); }
static void SetAutosave(int v) { Port_Config_SetAutosaveEnabled(v != 0); }

#define REBORN_ACCESSORS(name, feat)                                                     \
    static int Get##name(void) { return Port_Reborn_IsEnabled(feat); }                  \
    static void Set##name(int v) {                                                     \
        Port_Reborn_SetEnabled(feat, v != 0);                                          \
        Port_Config_SetRebornMask(Port_Reborn_GetMask());                              \
    }
REBORN_ACCESSORS(Hero, REBORN_FEAT_HERO_MODE)
REBORN_ACCESSORS(Analog, REBORN_FEAT_ANALOG_360_MOVEMENT)

/* One switch for both Ezlo comfort features (hint after loading, early tutorials). */
static int GetEzlo(void) {
    return Port_Reborn_IsEnabled(REBORN_FEAT_NO_EZLO_ON_RESUME) && Port_Reborn_IsEnabled(REBORN_FEAT_SKIP_EZLO_TUTORIALS);
}
static void SetEzlo(int v) {
    Port_Reborn_SetEnabled(REBORN_FEAT_NO_EZLO_ON_RESUME, v != 0);
    Port_Reborn_SetEnabled(REBORN_FEAT_SKIP_EZLO_TUTORIALS, v != 0);
    Port_Config_SetRebornMask(Port_Reborn_GetMask());
}

/* Comfort features without a real choice are fixed since 0.1.16: always on
 * (shells 9999, L+R boots, L+Select ocarina, library, figurine chance) or
 * off (L+Kreuz/Kreis and Select-hold soft-slot paths; the Vita has enough
 * buttons for the four extra slots). */
static void ApplyFixedComfort(void) {
    static const RebornFeature on[] = { REBORN_FEAT_SHELLS_9999, REBORN_FEAT_EQUIP_LR_BOOTS,
                                        REBORN_FEAT_EQUIP_LSELECT_OCARINA, REBORN_FEAT_LIBRARY_REOPEN,
                                        REBORN_FEAT_FIGURINE_MIN_RAISED };
    static const RebornFeature off[] = { REBORN_FEAT_SECONDARY_LAB, REBORN_FEAT_SELECT_HOLD_EQUIP,
                                         REBORN_FEAT_RUPEE_LIKE_OVERHAUL };
    for (size_t i = 0; i < sizeof(on) / sizeof(on[0]); ++i) Port_Reborn_SetEnabled(on[i], true);
    for (size_t i = 0; i < sizeof(off) / sizeof(off[0]); ++i) Port_Reborn_SetEnabled(off[i], false);
    /* The two Ezlo features share one switch now; a mixed old state
     * (default before 0.1.16: only the resume hint skipped) becomes "on". */
    if (Port_Reborn_IsEnabled(REBORN_FEAT_NO_EZLO_ON_RESUME) != Port_Reborn_IsEnabled(REBORN_FEAT_SKIP_EZLO_TUTORIALS)) {
        Port_Reborn_SetEnabled(REBORN_FEAT_NO_EZLO_ON_RESUME, true);
        Port_Reborn_SetEnabled(REBORN_FEAT_SKIP_EZLO_TUTORIALS, true);
    }
    if (Port_Reborn_GetMask() != Port_Config_GetRebornMask() || !Port_Config_HasRebornMask())
        Port_Config_SetRebornMask(Port_Reborn_GetMask());
}

static int GetCHearts(void) { return sCheatHearts; }
static void SetCHearts(int v) { sCheatHearts = v != 0; }
static int GetCRupees(void) { return sCheatRupees; }
static void SetCRupees(int v) { sCheatRupees = v != 0; }
static int GetCAmmo(void) { return sCheatAmmo; }
static void SetCAmmo(int v) { sCheatAmmo = v != 0; }
static int GetCNoclip(void) { return sCheatNoclip; }
static void SetCNoclip(int v) {
    sCheatNoclip = v != 0;
    Port_DebugAction_SetNoclip(sCheatNoclip ? 1 : 0);
}

static void ActAllItems(void) { Port_DebugAction_GiveAllItems(); Toast("Alle Items erhalten"); }
static void ActMaxHearts(void) { Port_DebugAction_MaxHearts(); Port_DebugAction_HealFull(); Toast("Alle Herzcontainer"); }
static void ActKinstones(void) { Port_DebugAction_AllKinstones(); Toast("Alle Kinsteine verschmolzen"); }
static void ActShells(void) { Port_DebugAction_MaxShells(); Toast("Muscheln maximal"); }
static void ActFigurines(void) { Port_DebugAction_AllFigurines130(); Toast("Alle Figuren"); }
static void ActMinish(void) { Port_DebugAction_ToggleMinish(); Toast("Gr\xc3\xb6\xc3\x9f" "e gewechselt"); }

/* Teleport targets: every area the debug warp accepts. */
static unsigned char sWarpAreas[256];
static const char* sWarpNames[256];
static int sWarpCount;
static void BuildWarpList(void) {
    sWarpCount = 0;
    for (int a = 0; a < 256; ++a) {
        if (Port_DebugAction_AreaIsWarpable((unsigned char)a)) {
            const char* n = Port_DebugQuery_AreaName((unsigned char)a);
            if (!n) continue;
            sWarpAreas[sWarpCount] = (unsigned char)a;
            sWarpNames[sWarpCount] = n;
            ++sWarpCount;
        }
    }
}
static int GetWarp(void) { return sWarpChoice; }
static void SetWarp(int v) { sWarpChoice = v; }
static void ActWarp(void) {
    if (sWarpCount == 0) return;
    const unsigned char area = sWarpAreas[sWarpChoice];
    unsigned short x = 0x80, y = 0x80;
    unsigned char layer = 1;
    Port_DebugAction_WarpSpawnOverride(area, 0, &x, &y, &layer);
    if (Port_DebugAction_Warp(area, 0, x, y, layer)) {
        Port_DebugAction_ArmWarpNudge();
        Toast("Teleport...");
    } else {
        Toast("Teleport gerade nicht m\xc3\xb6glich");
    }
}

static void ActSaveGame(void) {
    if (!InGame() || gSaveHeader->saveFileId >= NUM_SAVE_SLOTS) {
        Toast("Nur im laufenden Spiel");
        return;
    }
    UpdateGlobalProgress();
    Toast(WriteSaveFile(gSaveHeader->saveFileId, &gSave) ? "Spielstand gespeichert" : "Speichern fehlgeschlagen");
}
static void ActQuickSave(void) {
    char dir[160];
    if (!InGame() || !Port_DumpState_CreateDirectory("dumps", dir, sizeof(dir))) {
        Toast("Nur im laufenden Spiel");
        return;
    }
    Toast(Port_DumpState3DS_Write(dir) ? "Position gemerkt" : "Gerade nicht m\xc3\xb6glich");
}
static bool sPendingQuickLoad, sPendingReset, sPendingQuit;
static void ActQuickLoad(void) { sPendingQuickLoad = true; }
#ifndef __vita__
/* Test-host hooks (host_boot.c): exercise the quick state paths. */
void TmcVitaUi_TestQuickSave(void) { ActQuickSave(); }
void TmcVitaUi_TestQuickLoad(void) { ActQuickLoad(); }
#endif
static void ActReset(void) { sPendingReset = true; }
static void ActQuit(void) { sPendingQuit = true; }

#define TOGGLE(label, help, name) { IT_TOGGLE, label, help, Get##name, Set##name, NULL, NULL, 0, 1, 1, false }
#define TOGGLE_G(label, help, name) { IT_TOGGLE, label, help, Get##name, Set##name, NULL, NULL, 0, 1, 1, true }
#define CHOICE(label, help, name, names, lo, hi) { IT_CHOICE, label, help, Get##name, Set##name, NULL, names, lo, hi, 1, false }
#define ACTION(label, help, fn, game) { IT_ACTION, label, help, NULL, NULL, fn, NULL, 0, 0, 0, game }
/* Loses unsaved progress: needs a second press of Kreuz. */
#define ACTION_CONFIRM(label, help, fn, game) { IT_ACTION, label, help, NULL, NULL, fn, NULL, 0, 0, 1, game }

static const MenuItem kDisplayItems[] = {
    CHOICE("Ansicht", "GBA: 240x160. Breitbild: mehr Welt links und rechts. Weitsicht: ganze R\xc3\xa4ume "
           "bis 400x240, immer gleicher Zoom.", View, kViewNames, 0, 2),
    CHOICE("Bildstil", "Scharf: f\xc3\xbcllt die Bildh\xc3\xb6he, ohne Flimmern. Pixelgenau: ganzzahlig "
           "vergr\xc3\xb6\xc3\x9f" "ert, mit Rand.", Style, kStyleNames, 1, 2),
    CHOICE("Bildrate", "30 FPS: gleichm\xc3\xa4\xc3\x9f" "ig, falls 60 nicht gehalten werden. "
           "Das Spieltempo bleibt immer gleich.", HalfRate, kRateNames, 0, 1),
    TOGGLE("GBA-Farbkorrektur", "Farben wie auf dem GBA-Bildschirm (etwas blasser).", Color),
    { IT_SLIDER, "Lautst\xc3\xa4rke", NULL, GetVolume, SetVolume, NULL, NULL, 0, 100, 10, false },
    TOGGLE("Leistungsanzeige", "Unten links: Bilder pro Sekunde, CPU-Zeit pro Bild (Ziel unter 16,7 ms), "
           "Akku.", Fps),
};

static const MenuItem kComfortItems[] = {
    TOGGLE("360\xc2\xb0-Bewegung mit dem Stick", "Link l\xc3\xa4uft mit dem linken Stick in 32 Richtungen.", Analog),
    TOGGLE("R\xc3\xbc" "ckseiten-Touch", "Oben links/rechts auf der R\xc3\xbc" "ckseite = Zusatz-Item 3/4.", Rear),
    { IT_SLIDER, "Turbo-Faktor", "Turbo: rechten Stick nach oben halten.", GetTurbo, SetTurbo, NULL, NULL, 2, 5, 1,
      false },
    TOGGLE("Text mit Halten vorspulen", "Kreuz gedr\xc3\xbc" "ckt halten spult Dialoge vor.", HoldText),
    TOGGLE("Weniger Ezlo-Hinweise", "Keine Ezlo-Tutorials am Anfang und kein Hinweis nach dem Laden.", Ezlo),
    TOGGLE("Heldenmodus", "Gegner und Fallen machen doppelten Schaden.", Hero),
};

static const MenuItem kCheatItems[] = {
    TOGGLE_G("Unendlich Herzen", NULL, CHearts),
    TOGGLE_G("Unendlich Rubine", NULL, CRupees),
    TOGGLE_G("Unendlich Bomben & Pfeile", NULL, CAmmo),
    TOGGLE_G("Durch W\xc3\xa4nde gehen", "Vorsicht: Man kann in W\xc3\xa4nden h\xc3\xa4ngen bleiben.", CNoclip),
    ACTION("Alle Items geben", "Gibt alle Items und Ausr\xc3\xbcstung.", ActAllItems, true),
    ACTION("Alle Herzcontainer", "20 Herzen, voll aufgef\xc3\xbcllt.", ActMaxHearts, true),
    ACTION("Muscheln auf Maximum", NULL, ActShells, true),
    ACTION("Alle Kinsteine verschmelzen", "Vorsicht: \xc3\xbc" "berspringt viele Nebenaufgaben.", ActKinstones, true),
    ACTION("Alle Figuren", NULL, ActFigurines, true),
    ACTION("Minish-Gr\xc3\xb6\xc3\x9f" "e umschalten", "Vorsicht: Au\xc3\x9f" "erhalb von Portalen kann Link "
           "festsitzen.", ActMinish, true),
    { IT_CHOICE, "Teleport", "Ziel mit links/rechts w\xc3\xa4hlen, Kreuz springt hin (zum Anfang des Gebiets).",
      GetWarp, SetWarp, ActWarp, NULL, 0, 0, 1, true },
};

static const MenuItem kSystemItems[] = {
    ACTION("Spielstand speichern", "Speichert den aktiven Spielstand (wie im Spiel).", ActSaveGame, true),
    TOGGLE("Auto-Speichern (5 Min.)", "Speichert alle 5 Minuten den aktiven Spielstand.", Autosave),
    ACTION("Position merken", "Merkt Spielstand und aktuelle Position.", ActQuickSave, true),
    ACTION_CONFIRM("Gemerkte Position laden", "L\xc3\xa4" "dt die zuletzt gemerkte Position. "
                   "Nicht gespeicherter Fortschritt geht verloren.", ActQuickLoad, false),
    ACTION_CONFIRM("Zur\xc3\xbc" "ck zum Titelbild", "Nicht gespeicherter Fortschritt geht verloren.", ActReset, false),
    ACTION_CONFIRM("Beenden", "Nicht gespeicherter Fortschritt geht verloren.", ActQuit, false),
};

static const MenuTab kTabs[] = {
    { "Bild & Ton", kDisplayItems, (int)(sizeof(kDisplayItems) / sizeof(kDisplayItems[0])) },
    { "Komfort", kComfortItems, (int)(sizeof(kComfortItems) / sizeof(kComfortItems[0])) },
    { "Cheats", kCheatItems, (int)(sizeof(kCheatItems) / sizeof(kCheatItems[0])) },
    { "System", kSystemItems, (int)(sizeof(kSystemItems) / sizeof(kSystemItems[0])) },
};
#define TAB_COUNT ((int)(sizeof(kTabs) / sizeof(kTabs[0])))

static int sTab, sRow, sScroll;
/* Second-press confirmation for ACTION_CONFIRM items. */
static const MenuItem* sConfirmItem;
static uint64_t sConfirmUntil;

static int ItemChoiceCount(const MenuItem* it) {
    if (it->choices == NULL && it->type == IT_CHOICE) return sWarpCount; /* teleport list */
    return it->max - it->min + 1;
}

static const char* ItemValueText(const MenuItem* it, char* buf, size_t n) {
    if (it == sConfirmItem && TmcSys_TimeUs() < sConfirmUntil) return "Sicher? Kreuz";
    switch (it->type) {
        case IT_TOGGLE: return it->get() ? "An" : "Aus";
        case IT_CHOICE:
            if (!it->choices) return sWarpCount ? sWarpNames[it->get() % sWarpCount] : "-";
            return it->choices[it->get()];
        case IT_SLIDER: snprintf(buf, n, "%d", it->get()); return buf;
        default: return "";
    }
}

static void LogItem(const MenuItem* it) {
    char buf[32];
    TmcDiag_Logf("[ui] %s = %s\n", it->label, ItemValueText(it, buf, sizeof(buf)));
}

static void ItemAdjust(const MenuItem* it, int dir) {
    if (it->needsGame && !InGame()) return;
    switch (it->type) {
        case IT_TOGGLE: it->set(!it->get()); break;
        case IT_CHOICE: {
            const int n = ItemChoiceCount(it);
            if (n <= 0) break;
            const int base = it->choices ? it->min : 0;
            int v = it->get() - base + dir;
            v = ((v % n) + n) % n;
            it->set(v + base);
            break;
        }
        case IT_SLIDER: {
            int v = it->get() + dir * it->step;
            if (v < it->min) v = it->min;
            if (v > it->max) v = it->max;
            it->set(v);
            break;
        }
        default: break;
    }
    LogItem(it);
}

static void ItemActivate(const MenuItem* it) {
    if (it->needsGame && !InGame()) {
        Toast("Nur im laufenden Spiel");
        return;
    }
    if (it->type == IT_ACTION && it->step == 1) {
        const uint64_t now = TmcSys_TimeUs();
        if (sConfirmItem != it || now >= sConfirmUntil) {
            sConfirmItem = it;
            sConfirmUntil = now + 3000000u;
            return;
        }
        sConfirmItem = NULL;
    }
    if (it->action) {
        TmcDiag_Logf("[ui] action: %s\n", it->label);
        it->action();
    } else {
        ItemAdjust(it, +1);
    }
}

/* ======================================================================
 * Layout
 * ====================================================================== */
#define PANEL_X 90
#define PANEL_Y 22
#define PANEL_W 780
#define PANEL_H 500
#define TAB_H 44
#define ROW_H 32
#define ROWS_VISIBLE 11
#define FOOTER_H 30 /* key hints + version, inside the panel */
static void DrawHelp(const char* help);
#define LIST_Y (PANEL_Y + TAB_H + 12)

static void OpenMenu(void) {
    TmcDiag_Logf("[ui] menu open\n");
    sMode = UI_MENU;
    if (sWarpCount == 0) BuildWarpList();
}

static void CloseUi(void) {
    TmcDiag_Logf("[ui] close (mode %d)\n", sMode);
    sMode = UI_NONE;
    sClosing = true;
}

/* ======================================================================
 * Input
 * ====================================================================== */
static void MenuInput(uint32_t down, uint32_t held) {
    const MenuTab* tab = &kTabs[sTab];
    if (down & (TMC_KEY_B | TMC_KEY_MENU)) {
        CloseUi();
        return;
    }
    if (down & TMC_KEY_L) { sTab = (sTab + TAB_COUNT - 1) % TAB_COUNT; sRow = sScroll = 0; }
    if (down & TMC_KEY_R) { sTab = (sTab + 1) % TAB_COUNT; sRow = sScroll = 0; }
    tab = &kTabs[sTab];
    /* auto-repeat for up/down/left/right */
    static int repeat;
    uint32_t nav = down;
    if (held & (TMC_KEY_UP | TMC_KEY_DOWN | TMC_KEY_LEFT | TMC_KEY_RIGHT)) {
        if (++repeat > 18 && (repeat % 4) == 0) nav |= held;
    } else {
        repeat = 0;
    }
    if (nav & TMC_KEY_UP) sRow = (sRow + tab->count - 1) % tab->count;
    if (nav & TMC_KEY_DOWN) sRow = (sRow + 1) % tab->count;
    if (sRow < sScroll) sScroll = sRow;
    if (sRow >= sScroll + ROWS_VISIBLE) sScroll = sRow - ROWS_VISIBLE + 1;
    const MenuItem* it = &tab->items[sRow];
    if (nav & TMC_KEY_LEFT) ItemAdjust(it, -1);
    if (nav & TMC_KEY_RIGHT) ItemAdjust(it, +1);
    if (down & TMC_KEY_A) ItemActivate(it);
}

static void MenuTap(int x, int y) {
    if (x < PANEL_X || x > PANEL_X + PANEL_W || y < PANEL_Y || y > PANEL_Y + PANEL_H) {
        CloseUi();
        return;
    }
    if (y < PANEL_Y + TAB_H) {
        const int t = (x - PANEL_X) * TAB_COUNT / PANEL_W;
        if (t >= 0 && t < TAB_COUNT) { sTab = t; sRow = sScroll = 0; }
        return;
    }
    const int r = (y - LIST_Y) / ROW_H + sScroll;
    const MenuTab* tab = &kTabs[sTab];
    if (y < LIST_Y || r < 0 || r >= tab->count || r >= sScroll + ROWS_VISIBLE) return;
    sRow = r;
    const MenuItem* it = &tab->items[r];
    /* Tapping the value area of a choice/slider steps it; left half goes back. */
    if ((it->type == IT_CHOICE || it->type == IT_SLIDER) && x > PANEL_X + PANEL_W / 2) {
        ItemAdjust(it, x < PANEL_X + PANEL_W * 3 / 4 ? -1 : +1);
        return;
    }
    ItemActivate(it);
}

static bool InIcon(int x, int y, bool right) {
    return y < 70 && (right ? x > 960 - 56 : x < 56);
}

static void HandleTouch(const TmcInputState* in) {
    if (in->touchActive && !sTouchWasActive) {
        sTouchStartX = sTouchX = in->touchX;
        sTouchStartY = sTouchY = in->touchY;
        sTouchStartUs = TmcSys_TimeUs();
        sTouchMoved = false;
    } else if (in->touchActive) {
        sTouchX = in->touchX;
        sTouchY = in->touchY;
        if (abs(sTouchX - sTouchStartX) > 20 || abs(sTouchY - sTouchStartY) > 20) sTouchMoved = true;
    }
    if (!in->touchActive && sTouchWasActive && !sTouchMoved) {
        const bool longPress = TmcSys_TimeUs() - sTouchStartUs > 500000u;
        const int x = sTouchStartX, y = sTouchStartY;
        if (sMode == UI_MENU) {
            MenuTap(x, y);
        } else if (sMode == UI_OVERLAY) {
            /* The compositor's own settings button opens the Vita menu. */
            if (x > 900 && y > 468) OpenMenu();
            else if (InIcon(x, y, false)) CloseUi();
            else Port_SecondScreen_OnTap(x, y, longPress ? 1 : 0);
        } else {
            if (InIcon(x, y, true)) OpenMenu();
            else if (InIcon(x, y, false) && InGame()) sMode = UI_OVERLAY;
        }
    }
    sTouchWasActive = in->touchActive;
}

static void ApplyCheats(void) {
    if (!InGame()) return;
    if (sCheatHearts) Port_DebugAction_HealFull();
    if (sCheatRupees) Port_DebugAction_MaxRupees();
    if (sCheatAmmo) {
        Port_DebugAction_SetStat(5 /* bombs */, 9999);
        Port_DebugAction_SetStat(6 /* arrows */, 9999);
    }
}

void TmcVita_OnInputPolled(const TmcInputState* input, uint32_t down) {
    const uint32_t held = input->held;

    if (sPendingQuit) {
        sPendingQuit = false;
        TmcVita_RequestQuit();
        return;
    }

    const bool touchEvent = input->touchActive || sTouchWasActive; /* incl. the release frame */
    HandleTouch(input);

    if (sMode == UI_NONE) {
        if (down & TMC_KEY_MENU) OpenMenu();
        else if ((down & TMC_KEY_OVERLAY) && InGame()) {
            TmcDiag_Logf("[ui] overlay open\n");
            sMode = UI_OVERLAY;
        }
    } else if (sMode == UI_MENU) {
        MenuInput(down, held);
    } else if (sMode == UI_OVERLAY) {
        /* Map: drag with the finger, move with D-pad / stick, L/R zoom. */
        const uint32_t dirs = TMC_KEY_LEFT | TMC_KEY_RIGHT | TMC_KEY_UP | TMC_KEY_DOWN;
        if (input->touchActive && sTouchMoved) {
            if (!sDragging) {
                sDragging = true;
                sDragLastX = sTouchStartX;
                sDragLastY = sTouchStartY;
            }
            Port_SecondScreen_MapPan((float)(sDragLastX - sTouchX), (float)(sDragLastY - sTouchY));
            sDragLastX = sTouchX;
            sDragLastY = sTouchY;
        } else if (!input->touchActive) {
            sDragging = false;
        }
        if (held & dirs) {
            float px = 0.0f, py = 0.0f;
            const bool analog = input->stickX * input->stickX + input->stickY * input->stickY > 0.25f;
            if (analog) {
                px = input->stickX;
                py = input->stickY;
            } else {
                px = (held & TMC_KEY_RIGHT) ? 1.0f : (held & TMC_KEY_LEFT) ? -1.0f : 0.0f;
                py = (held & TMC_KEY_DOWN) ? 1.0f : (held & TMC_KEY_UP) ? -1.0f : 0.0f;
            }
            Port_SecondScreen_MapPan(px * 10.0f, py * 10.0f);
        }
        if (down & TMC_KEY_SELECT) Port_SecondScreen_CycleTab();
        if (down & TMC_KEY_R) Port_SecondScreen_MapZoom(+1);
        if (down & TMC_KEY_L) Port_SecondScreen_MapZoom(-1);
        if (down || touchEvent || (held & dirs)) sOverlayForce = true;
        if (down & (TMC_KEY_B | TMC_KEY_OVERLAY | TMC_KEY_START)) CloseUi();
        else if (down & TMC_KEY_MENU) OpenMenu();
        else if (!InGame()) CloseUi();
    }
    if (sClosing && (held & ~(TMC_KEY_TURBO)) == 0) sClosing = false;

    if (sMode == UI_NONE && !sClosing) {
        if (sPendingReset) {
            sPendingReset = false;
            DoSoftReset();
        }
        if (sPendingQuickLoad) {
            sPendingQuickLoad = false;
            const PortDumpStateResult r = Port_DumpState3DS_LoadLatest();
            Toast(r == PORT_DUMP_STATE_OK || r == PORT_DUMP_STATE_OK_LEGACY ? "Position geladen"
                                                                           : "Keine gemerkte Position");
        }
    }
    ApplyCheats();
    /* First start: tell where the Vita menu and the map live (the edge
     * symbols are not drawn in the wide views). Once per installation. */
    if (sMode == UI_NONE && InGame() && !Port_Config_VitaHintSeen()) {
        Port_Config_SetVitaHintSeen();
        ToastFor("Start + Select: Vita-Men\xc3\xbc     Rechter Stick \xe2\x86\x93: Karte", 8000000u);
    }
}

/* Keys the game itself sees: nothing while a UI is open or closing. */
uint32_t TmcVita_FilterGameKeys(uint32_t held) {
    if (sMode != UI_NONE || sClosing) return 0;
    return held & ~(TMC_KEY_MENU | TMC_KEY_OVERLAY);
}

bool TmcVita_GamePaused(void) { return sMode != UI_NONE; }
bool TmcVita_ShouldFreeze(void) { return sMode != UI_NONE; }
bool TmcVita_RearTouchEnabled(void) { return Port_Config_VitaRearTouch(); }
int TmcVita_DisplayStyle(void) { return Port_Config_Get3DSDisplayStyle(); }

void TmcVitaUi_Init(void) {
    if (Port_Config_HasRebornMask()) Port_Reborn_ApplyMask(Port_Config_GetRebornMask());
    ApplyFixedComfort();
    Platform3DS_SetTurboMultiplier(Port_Config_GetTurboMultiplier());
    Port_SecondScreenTheme_Ready();
    Port_SecondScreen_Init();
}

void TmcVita_BeforePresent(uint32_t* pixels, int* width, int* height, int pitch) {
    (void)pixels;
    (void)width;
    (void)height;
    (void)pitch;
    sOverlayRepainted = false;
    if (sMode == UI_OVERLAY) {
        if (sOverlayForce || sOverlayAge >= 2) {
            SecondScreenSnapshot snap;
            Port_SecondScreenState_Read(&snap);
            Port_SecondScreen_PaintInto(sOverlay, 960, 544, 960, &snap, ++sOverlayTick);
            sOverlayAge = 0;
            sOverlayForce = false;
            sOverlayRepainted = true;
        } else {
            ++sOverlayAge;
        }
    } else {
        sOverlayForce = true; /* first overlay frame always paints */
    }
}

/* The opaque overlay hides the game picture completely. */
bool TmcVita_OverlayCoversGame(void) { return sMode == UI_OVERLAY; }

/* ======================================================================
 * Drawing (inside the video backend's scene)
 * ====================================================================== */
/* Parchment and stone, like the overlay and the game's own menus. */
#define COL_PANEL 0xEFE4C6FF
#define COL_FRAME 0x6E6658FF
#define COL_TAB 0xD8CAA4FF
#define COL_TAB_ON 0x3F7A3AFF
#define COL_ROW_ON 0xD6C496FF
#define COL_ROW_BAR 0xC8962EFF
#define COL_TEXT 0x34281CFF
#define COL_TEXT_ON 0xFAF4E2FF
#define COL_DIM 0x8E7E64FF
#define COL_ACCENT 0x2F6A2CFF
#define COL_WARN 0xA8321EFF
#define COL_HELP 0x5C4630FF
#define COL_RULE 0xC9B88EFF
#define COL_PILL 0x1E1810D0
#define COL_PILL_TEXT 0xF6EFDCFF

static void DrawMenu(void) {
    TmcGfx_FillRect(0, 0, 960, 544, 0x000000A0);
    TmcGfx_FillRect(PANEL_X - 4, PANEL_Y - 4, PANEL_W + 8, PANEL_H + 8, COL_FRAME);
    TmcGfx_FillRect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, COL_PANEL);
    const int tw = PANEL_W / TAB_COUNT;
    for (int t = 0; t < TAB_COUNT; ++t) {
        const bool on = t == sTab;
        TmcGfx_FillRect(PANEL_X + t * tw + 4, PANEL_Y + 4, tw - 8, TAB_H - 6, on ? COL_TAB_ON : COL_TAB);
        const int w = TmcGfx_TextWidth(1.0f, kTabs[t].title);
        TmcGfx_Text(PANEL_X + t * tw + (tw - w) / 2, PANEL_Y + 12, 1.0f, on ? COL_TEXT_ON : COL_TEXT, kTabs[t].title);
    }

    const MenuTab* tab = &kTabs[sTab];
    char buf[32];
    for (int i = 0; i < ROWS_VISIBLE && sScroll + i < tab->count; ++i) {
        const int idx = sScroll + i;
        const MenuItem* it = &tab->items[idx];
        const int y = LIST_Y + i * ROW_H;
        const bool sel = idx == sRow;
        if (sel) {
            TmcGfx_FillRect(PANEL_X + 10, y, PANEL_W - 20, ROW_H - 2, COL_ROW_ON);
            TmcGfx_FillRect(PANEL_X + 10, y, 4, ROW_H - 2, COL_ROW_BAR);
        }
        const bool disabled = it->needsGame && !InGame();
        TmcGfx_Text(PANEL_X + 24, y + 5, 0.95f, disabled ? COL_DIM : COL_TEXT, it->label);
        const char* v = ItemValueText(it, buf, sizeof(buf));
        const bool confirming = it == sConfirmItem && TmcSys_TimeUs() < sConfirmUntil;
        if (v[0]) {
            const int w = TmcGfx_TextWidth(0.95f, v);
            uint32_t c = it->type == IT_TOGGLE && !it->get() ? COL_DIM : COL_ACCENT;
            if (confirming) c = COL_WARN;
            if (disabled) c = COL_DIM;
            const bool arrows = it->type == IT_CHOICE || it->type == IT_SLIDER;
            if (arrows) TmcGfx_Text(PANEL_X + PANEL_W - 44 - w - 24, y + 5, 0.95f, c, "\xe2\x97\x80");
            TmcGfx_Text(PANEL_X + PANEL_W - 44 - w, y + 5, 0.95f, c, v);
            if (arrows) TmcGfx_Text(PANEL_X + PANEL_W - 38, y + 5, 0.95f, c, "\xe2\x96\xb6");
        } else if (it->type == IT_ACTION) {
            TmcGfx_Text(PANEL_X + PANEL_W - 44, y + 5, 0.95f, disabled ? COL_DIM : COL_ACCENT, "\xe2\x96\xb6");
        }
    }
    if (tab->count > ROWS_VISIBLE) {
        const int trackH = ROWS_VISIBLE * ROW_H;
        const int barH = trackH * ROWS_VISIBLE / tab->count;
        const int barY = LIST_Y + (trackH - barH) * sScroll / (tab->count - ROWS_VISIBLE);
        TmcGfx_FillRect(PANEL_X + PANEL_W - 8, barY, 4, barH, COL_DIM);
    }
    const MenuItem* cur = &tab->items[sRow];
    const char* help = cur->needsGame && !InGame() ? "Nur im laufenden Spiel verf\xc3\xbc" "gbar." : cur->help;
    /* A message from the last action replaces the help text for a moment
     * (inside the panel, so nothing covers the rows). */
    const bool toast = sToast[0] && TmcSys_TimeUs() < sToastUntil;
    if (toast) DrawHelp(sToast);
    else if (help) DrawHelp(help);

    /* Footer: key hints left, version right, under a thin rule. */
    const int fy = PANEL_Y + PANEL_H - FOOTER_H;
    TmcGfx_FillRect(PANEL_X + 10, fy, PANEL_W - 20, 1, COL_RULE);
    TmcGfx_Text(PANEL_X + 16, fy + 7, 0.75f, COL_DIM,
                "L/R: Seite   Kreuz: ausw\xc3\xa4hlen   \xe2\x97\x80/\xe2\x96\xb6: \xc3\xa4ndern   Kreis: zur\xc3\xbc" "ck");
    const char* ver = "Minish Cap Vita " TMC_PORT_VERSION;
    TmcGfx_Text(PANEL_X + PANEL_W - 16 - TmcGfx_TextWidth(0.75f, ver), fy + 7, 0.75f, COL_DIM, ver);
}

/* Help text above the footer: word-wrapped to the panel width, at most two
 * lines (texts are written to fit; a longer one is cut at a word). */
static void DrawHelp(const char* help) {
    const int maxW = PANEL_W - 40;
    const float size = 0.85f;
    char lines[2][256];
    int n = 0;
    const char* p = help;
    while (*p && n < 2) {
        int len = 0, lastBreak = -1;
        char buf[256];
        while (p[len] && len < 255) {
            memcpy(buf, p, (size_t)len + 1);
            buf[len + 1] = 0;
            if (TmcGfx_TextWidth(size, buf) > maxW) break;
            if (p[len] == ' ') lastBreak = len;
            ++len;
        }
        int take = len;
        if (p[len] && lastBreak > 0) take = lastBreak;
        memcpy(lines[n], p, (size_t)take);
        lines[n][take] = 0;
        ++n;
        p += take;
        while (*p == ' ') ++p;
    }
    const int lineH = 22;
    int y = PANEL_Y + PANEL_H - FOOTER_H - 8 - n * lineH;
    for (int i = 0; i < n; ++i, y += lineH) TmcGfx_Text(PANEL_X + 20, y, size, COL_HELP, lines[i]);
}

/* Touch shortcuts: top left = map, top right = Vita menu. The zones always
 * work; the symbols are drawn only in the GBA view, the only one whose black
 * side bars are wide enough (Breitbild/Weitsicht leave ~27 px, the symbols
 * would cover the hearts and the R button). */
static void DrawSideIcons(void) {
    if (Port_Config_WidescreenEnabled() || !InGame()) return;
    /* Map: a folded parchment with a stone edge and a red pin. */
    TmcGfx_FillRect(9, 11, 34, 28, 0x6E6658C0);
    TmcGfx_FillRect(11, 13, 30, 24, 0xEFE4C6C8);
    TmcGfx_FillRect(21, 13, 1, 24, 0xB8A478C8);
    TmcGfx_FillRect(31, 13, 1, 24, 0xB8A478C8);
    TmcGfx_FillRect(15, 22, 5, 5, 0xB83A24D0);
    /* Menu: three parchment bars on stone. */
    TmcGfx_FillRect(960 - 44, 11, 34, 28, 0x6E6658C0);
    for (int i = 0; i < 3; ++i) TmcGfx_FillRect(960 - 40, 16 + i * 7, 26, 4, 0xEFE4C6C8);
}

static void DrawPill(int cx, int y, float size, const char* text) {
    const int w = TmcGfx_TextWidth(size, text);
    const int h = (int)(17.0f * size) + 14;
    TmcGfx_FillRect(cx - w / 2 - 14, y, w + 28, h, COL_PILL);
    TmcGfx_Text(cx - w / 2, y + 6, size, COL_PILL_TEXT, text);
}

/* Corner display (menu: Leistungsanzeige): FPS, CPU time per frame and
 * battery, ~13 px high, on a translucent strip in the bottom LEFT corner
 * (bottom right holds the game's rupee counter). */
static void DrawPerfCorner(void) {
    char text[64];
    const int battery = TmcDiag_BatteryPercent();
    int n = snprintf(text, sizeof(text), "%.0f FPS  CPU %.1f ms", Port_PPU_3DS_CurrentFps(), TmcDiag_RecentBusyMs());
    if (battery >= 0 && n < (int)sizeof(text)) snprintf(text + n, sizeof(text) - n, "  Akku %d%%", battery);
    const float size = 0.76f; /* PGF ~17 px at 1.0 -> ~13 px */
    const int w = TmcGfx_TextWidth(size, text);
    TmcGfx_FillRect(0, 544 - 18, w + 12, 18, 0x00000070);
    TmcGfx_Text(6, 544 - 17, size, 0xFFFFFFB0, text);
}

void TmcVita_DrawUi(void) {
    if (sMode == UI_OVERLAY) {
        TmcGfx_DrawPixelsCached(sOverlay, 960, 544, 960, 0, 0, 1.0f, false, 255, sOverlayRepainted);
        /* In the free band under the overlay's tab buttons. */
        const char* hint = "Kreis: zur\xc3\xbc" "ck     Select: Seite wechseln     L/R: Zoom";
        TmcGfx_Text((960 - TmcGfx_TextWidth(0.72f, hint)) / 2, 544 - 22, 0.72f, 0x5A4A2AFF, hint);
    } else if (sMode == UI_NONE) {
        DrawSideIcons();
    }
    if (sMode == UI_MENU) DrawMenu();
    if (Port_Config_GetShowFps()) DrawPerfCorner();
    if (Platform3DS_TurboHeld()) DrawPill(480, 6, 0.85f, "\xe2\x96\xb6\xe2\x96\xb6 Turbo");
    if (sMode != UI_MENU && sToast[0] && TmcSys_TimeUs() < sToastUntil) DrawPill(480, 488, 1.0f, sToast);
}
