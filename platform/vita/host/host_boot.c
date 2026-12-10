/*
 * Host-only test hook: TMC_BOOT="area,room,x,y[,layer]" (hex, layer default 1)
 * skips title/file select by creating a synthetic save slot and warping there
 * (same technique as the port's repro harnesses). TMC_CHEAT_ALL=1 also grants
 * all items. TMC_BOOT_STORY=0/1/2 picks the story state (default 1, see below).
 */
#include "main.h"
#include "save.h"
#include "fileselect.h"
#include "room.h"
#include "area.h"
#include "player.h"
#include "common.h"
#include "flags.h"
#include "item_ids.h"
#include "port_debug_actions.h"
#include "object.h"
#include "port_runtime_config.h"

#include "port_second_screen.h"
#include "port_second_screen_state.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

extern void SetActiveSave(u32 idx);
static unsigned sFrame;
unsigned gHostForcedKeys;

void TmcPlatform_FrameHook(void) {
    static int active = -1, booted, warped, cheated;
    static unsigned a, r, x, y, l = 1;
    ++sFrame;
    gHostForcedKeys = 0;
    {
        extern void TmcVitaUi_TestQuickSave(void);
        extern void TmcVitaUi_TestQuickLoad(void);
        const char* qs = getenv("TMC_QSAVE_AT");
        const char* ql = getenv("TMC_QLOAD_AT");
        if (qs && sFrame == (unsigned)atoi(qs)) { fprintf(stderr, "[test] quick save @%u\n", sFrame); TmcVitaUi_TestQuickSave(); }
        if (ql && sFrame == (unsigned)atoi(ql)) { fprintf(stderr, "[test] quick load @%u\n", sFrame); TmcVitaUi_TestQuickLoad(); }
    }
    if (getenv("TMC_IRIS_AT")) {
        /* TMC_IRIS_AT=frame: iris closes on the camera target (like the
         * script command), opens again 60 frames later. */
        extern void SetFadeIris(u32 x, u32 y, u32 type, u32 speed);
        const unsigned f = (unsigned)atoi(getenv("TMC_IRIS_AT"));
        if (sFrame == f || sFrame == f + 60) {
            const u32 x = gPlayerEntity.base.x.HALF.HI - gRoomControls.scroll_x;
            const u32 y = gPlayerEntity.base.y.HALF.HI - gRoomControls.scroll_y;
            SetFadeIris(x, y, sFrame == f ? 0x11 : 0x10, 4);
        }
    }
    if (getenv("TMC_TRIANGLE_AT")) {
        /* TMC_TRIANGLE_AT=frame[,type2]: boss-door triangle window on Link. */
        unsigned f = 0, t2 = 0;
        if (sscanf(getenv("TMC_TRIANGLE_AT"), "%u,%u", &f, &t2) >= 1 && sFrame == f) {
            Entity* obj = CreateObject(WHITE_TRIANGLE_EFFECT, 0, t2);
            if (obj) obj->parent = &gPlayerEntity.base;
        }
    }
    if (getenv("TMC_WARP_AT")) {
        /* TMC_WARP_AT="frame:area,room,x,y" (hex like TMC_BOOT): one debug
         * warp at that frame, e.g. after TMC_QLOAD_AT restored a player state. */
        unsigned f, wa, wr, wx, wy;
        if (sscanf(getenv("TMC_WARP_AT"), "%u:%x,%x,%x,%x", &f, &wa, &wr, &wx, &wy) == 5 && sFrame == f) {
            fprintf(stderr, "[test] warp @%u\n", sFrame);
            Port_DebugAction_Warp((unsigned char)wa, (unsigned char)wr, (unsigned short)wx, (unsigned short)wy, 0);
        }
    }
    if (active < 0) {
        const char* e = getenv("TMC_BOOT");
        active = e && sscanf(e, "%x,%x,%x,%x,%x", &a, &r, &x, &y, &l) >= 4;
    }
    if (getenv("TMC_TEXT_DUMP") && sFrame == 120) {
        /* TMC_TEXT_DUMP=bank: print every message of that text bank for all
         * language slots as escaped bytes (used to match original wording). */
        extern u32* gTranslations[];
        const unsigned bank = (unsigned)strtoul(getenv("TMC_TEXT_DUMP"), NULL, 0);
        for (unsigned lang = 0; lang < 7; ++lang) {
            u32* t = gTranslations[lang];
            if (!t || bank >= (t[0] >> 2)) continue;
            u32* b = (u32*)((uintptr_t)t + t[bank]);
            const unsigned n = b[0] >> 2;
            for (unsigned i = 0; i < n; ++i) {
                const u8* m = (const u8*)((uintptr_t)b + b[i]);
                const unsigned len = i + 1 < n ? b[i + 1] - b[i] : 200;
                fprintf(stderr, "[text] lang=%u msg=%02x: ", lang, i);
                for (unsigned k = 0; k < len && k < 400; ++k) {
                    if (m[k] >= 0x20 && m[k] < 0x7f && m[k] != '\\') fputc(m[k], stderr);
                    else fprintf(stderr, "\\x%02x", m[k]);
                }
                fputc('\n', stderr);
            }
        }
    }
    if (getenv("TMC_MSG_AT") && getenv("TMC_MSG") && sFrame == (unsigned)atoi(getenv("TMC_MSG_AT"))) {
        /* TMC_MSG=0x2c25 TMC_MSG_AT=frame: open that message box in game. */
        extern void MessageFromTarget(u32 index);
        if (getenv("TMC_MSG_NUM")) { /* fill text variable 1 like a shop price */
            extern void sub_08057044(u32, struct_020227E8*, u32);
            extern struct_020227E8 gUnk_020227E8[];
            sub_08057044((u32)atoi(getenv("TMC_MSG_NUM")), gUnk_020227E8, 0x202020);
        }
        MessageFromTarget((u32)strtoul(getenv("TMC_MSG"), NULL, 0));
        fprintf(stderr, "[test] message %s @%u\n", getenv("TMC_MSG"), sFrame);
    }
    if (getenv("TMC_FV_DEBUG") && sFrame % 50 == 0) {
        extern int Port_Widescreen_3DSFallbackReason(void);
        extern const char* Port3DSFullViewPolicy_FallbackReasonName(int reason);
        fprintf(stderr, "[fv] frame=%u area=%x room=%x room=%ux%u reason=%s\n", sFrame, gRoomControls.area,
                gRoomControls.room, (unsigned)gRoomControls.width, (unsigned)gRoomControls.height,
                Port3DSFullViewPolicy_FallbackReasonName(Port_Widescreen_3DSFallbackReason()));
    }
    if (getenv("TMC_LIST_ROOMS") && sFrame == 120) {
        /* Print every room's pixel size (to find rooms that fit Full View). */
        extern RoomHeader* gAreaRoomHeaders[];
        for (int area = 0; area < 0x90; ++area) {
            const RoomHeader* h = gAreaRoomHeaders[area];
            if (!h) continue;
            for (int room = 0; room < 64 && h[room].map_x != 0xffff; ++room)
                fprintf(stderr, "[room] %02x %02x %ux%u at %u,%u\n", area, room, h[room].pixel_width, h[room].pixel_height, h[room].map_x, h[room].map_y);
        }
    }
    if (getenv("TMC_LIST_DARK") && sFrame == 120) {
        /* Rooms with a DARKNESS tile entity (lantern light window). */
        extern RoomHeader* gAreaRoomHeaders[];
        extern void* GetRoomProperty(u32 area, u32 room, u32 property);
        for (int area = 0; area < 0x90; ++area) {
            const RoomHeader* h = gAreaRoomHeaders[area];
            if (!h) continue;
            for (int room = 0; room < 64 && h[room].map_x != 0xffff; ++room) {
                const TileEntity* t = (const TileEntity*)GetRoomProperty(area, room, 3);
                for (int i = 0; t && i < 64 && t[i].type != 0; ++i)
                    if (t[i].type == DARKNESS)
                        fprintf(stderr, "[dark] %02x %02x light=%u %ux%u\n", area, room, t[i]._3,
                                h[room].pixel_width, h[room].pixel_height);
            }
        }
    }
    if (getenv("TMC_BG0_DUMP") && sFrame == (unsigned)atoi(getenv("TMC_BG0_DUMP"))) {
        /* BG0 screenblock as hex tile ids (rows 0..31) plus its scroll. */
        extern u8 gIoMem[0x400];
        extern u8 gVram[];
        const unsigned cnt = gIoMem[8] | (gIoMem[9] << 8);
        const u16* map = (const u16*)(gVram + ((cnt >> 8) & 0x1f) * 0x800);
        fprintf(stderr, "[bg0] cnt=%04x hofs=%d vofs=%d dispcnt=%04x\n", cnt, gIoMem[0x10] | (gIoMem[0x11] << 8),
                gIoMem[0x12] | (gIoMem[0x13] << 8), gIoMem[0] | (gIoMem[1] << 8));
        for (int r = 0; r < 32; ++r) {
            fprintf(stderr, "[bg0] %2d:", r);
            for (int c = 0; c < 32; ++c) fprintf(stderr, " %03x", map[r * 32 + c] & 0x3ff);
            fputc('\n', stderr);
        }
    }
    if (getenv("TMC_OAM_DUMP") && sFrame == (unsigned)atoi(getenv("TMC_OAM_DUMP"))) {
        extern u16 gOamMem[0x200];
        extern u8 gIoMem[0x400];
        fprintf(stderr, "[oam] dispcnt=%04x bldcnt=%04x bldalpha=%04x win0h=%04x winin=%04x winout=%04x\n",
                gIoMem[0] | gIoMem[1] << 8, gIoMem[0x50] | gIoMem[0x51] << 8, gIoMem[0x52] | gIoMem[0x53] << 8,
                gIoMem[0x40] | gIoMem[0x41] << 8, gIoMem[0x48] | gIoMem[0x49] << 8, gIoMem[0x4a] | gIoMem[0x4b] << 8);
        for (int i = 0; i < 128; ++i) {
            u16 a0 = gOamMem[i * 4], a1 = gOamMem[i * 4 + 1], a2 = gOamMem[i * 4 + 2];
            if ((a0 & 0x300) == 0x200) continue; /* disabled */
            fprintf(stderr, "[oam] %3d y=%3d x=%3d shape=%d size=%d mode=%d aff=%d tile=%d prio=%d pal=%d\n", i,
                    a0 & 0xff, a1 & 0x1ff, a0 >> 14, a1 >> 14, (a0 >> 10) & 3, (a0 >> 8) & 1, a2 & 0x3ff,
                    (a2 >> 10) & 3, a2 >> 12);
        }
    }
    if (getenv("TMC_PLAYER_LOG") && gMain.task == TASK_GAME) {
        /* TMC_PLAYER_LOG=<n>: every n frames Link's room-relative position
         * (scr = on screen),
         * action, control mode (0 = enabled, 3 = disabled), layer, held keys. */
        unsigned n = (unsigned)atoi(getenv("TMC_PLAYER_LOG"));
        if (n == 0 || sFrame % n == 0)
            fprintf(stderr, "[player] f=%u area=%x room=%x pos=%d,%d action=%d ctl=%d layer=%d keys=%x progress=%u scr=%d,%d\n",
                    sFrame, gRoomControls.area, gRoomControls.room,
                    gPlayerEntity.base.x.HALF.HI - gRoomControls.origin_x,
                    gPlayerEntity.base.y.HALF.HI - gRoomControls.origin_y, gPlayerEntity.base.action,
                    gPlayerState.controlMode, gPlayerEntity.base.collisionLayer, gInput.heldKeys,
                    gSave.global_progress, gPlayerEntity.base.x.HALF.HI - gRoomControls.scroll_x,
                    gPlayerEntity.base.y.HALF.HI - gRoomControls.scroll_y);
    }
    if (!active) {
        if (getenv("TMC_LANG_EARLY") && sFrame == 60) {
            gSaveHeader->language = (u8)atoi(getenv("TMC_LANG_EARLY"));
            fprintf(stderr, "[boot] language forced to %d\n", gSaveHeader->language);
        }
        return;
    }
    if (!booted && gMain.task == TASK_TITLE && sFrame >= 30 && (sFrame & 0xF) < 3)
        gHostForcedKeys = 8; /* START */
    if (!booted && gMain.task == TASK_FILE_SELECT && sFrame > 60) {
        SaveFile* sv = &gFileSelectState.saves[0];
        ResetSaveFile(0);
        sv->initialized = 1;
        sv->name[0] = 'M';
        sv->saved_status.area_next = (u8)a;
        sv->saved_status.room_next = (u8)r;
        sv->saved_status.start_pos_x = (s16)x;
        sv->saved_status.start_pos_y = (s16)y;
        /* ResetSaveFile leaves layer 0, which the room load turns into the
         * top layer (2): on ground-level maps Link then collides on all
         * sides and sub_08008AC6 respawns him every step (no movement).
         * A real new game uses layer 1 (FinalizeSave). */
        sv->saved_status.layer = (u8)l;
        gFileSelectState.saveStatus[0] = 1;
        if (getenv("TMC_LANG")) gSaveHeader->language = (u8)atoi(getenv("TMC_LANG"));
        SetActiveSave(0);
        {
            /* TMC_BOOT_STORY (default 1; 0 = untouched fresh save).
             * 1: a fresh save is in the prologue. Zelda's escort
             * script freezes Link in the fields (ScriptCommand_SetPlayerIdle ->
             * CONTROL_DISABLED). Set met Zelda / met Ezlo / departed
             * (TABIDACHI). ZELDA_CHASE stays clear: it spawns Zelda as a
             * follower in every room.
             * TMC_BOOT_STORY=2: additionally Deepwood cleared (LV1_CLEAR,
             * global_progress 2). Needed for Hyrule Town: at progress 1
             * sub_unk3_HyruleTown_0 swaps in the festival town (area 0x15)
             * with a white fade. */
            const char* st = getenv("TMC_BOOT_STORY");
            int stage = st ? atoi(st) : 1;
            if (stage >= 1) {
                SetGlobalFlag(START);
                SetGlobalFlag(EZERO_1ST);
                SetGlobalFlag(TABIDACHI);
            }
            if (stage >= 2) {
                /* ResetTmpFlags clears LV1_CLEAR on every room change unless
                 * the Earth Element is in the inventory. */
                SetInventoryValue(ITEM_EARTH_ELEMENT, 1);
                SetGlobalFlag(LV1_CLEAR);
                gSave.global_progress = 2;
            }
            if (stage > 0)
                fprintf(stderr, "[boot] story stage %d (progress %u)\n", stage, gSave.global_progress);
        }
        SetTask(TASK_GAME);
        booted = 1;
        fprintf(stderr, "[boot] frame %u -> TASK_GAME\n", sFrame);
    }
    if (booted && !warped && gMain.task == TASK_GAME && sFrame % 20 == 0) {
        static int tries;
        if ((unsigned)gRoomControls.area == a && (unsigned)gRoomControls.room == r) {
            warped = 1;
            fprintf(stderr, "[boot] frame %u in area %x room %x\n", sFrame, a, r);
        } else if (++tries > 3) {
            /* The room redirected us (e.g. Hyrule Town -> festival town at
             * story progress 1). Re-warping every 20 frames would loop
             * forever through white fades, so accept where we are. */
            warped = 1;
            fprintf(stderr, "[boot] frame %u: target %x/%x redirected to %x/%x (story state? try TMC_BOOT_STORY=2)\n",
                    sFrame, a, r, gRoomControls.area, gRoomControls.room);
        } else {
            Port_DebugAction_Warp((unsigned char)a, (unsigned char)r, (unsigned short)x, (unsigned short)y, (unsigned char)l);
        }
    }
    if (getenv("TMC_OVERLAY_DUMP") && sFrame == (unsigned)atoi(getenv("TMC_OVERLAY_DUMP"))) {
        static uint32_t px[544 * 960];
        SecondScreenSnapshot snap;
        Port_SecondScreenState_Read(&snap);
        int W = getenv("TMC_OVERLAY_W") ? atoi(getenv("TMC_OVERLAY_W")) : 960;
        int H = getenv("TMC_OVERLAY_H") ? atoi(getenv("TMC_OVERLAY_H")) : 544;
        for (int t = 0; t < 3; ++t) Port_SecondScreen_PaintInto(px, W, H, W, &snap, (uint32_t)(sFrame + t));
        FILE* f = fopen("overlay.ppm", "wb");
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int i = 0; i < W * H; ++i) { unsigned char c[3] = { px[i] & 255, (px[i] >> 8) & 255, (px[i] >> 16) & 255 }; fwrite(c, 1, 3, f); }
        fclose(f);
        fprintf(stderr, "[boot] overlay dumped (inGame=%d)\n", snap.inGame);
        if (getenv("TMC_DETAIL_DUMP")) {
            /* The stitched detail map plus its region plane (0xFF = no region). */
            extern int Port_SecondScreenWorldMap_GetDetailMap(const uint32_t**, const uint8_t**, int32_t*, int32_t*);
            const uint32_t* img;
            const uint8_t* reg;
            int32_t dw, dh;
            if (Port_SecondScreenWorldMap_GetDetailMap(&img, &reg, &dw, &dh)) {
                FILE* g = fopen("detail.ppm", "wb");
                fprintf(g, "P6\n%d %d\n255\n", dw, dh * 2);
                for (int i = 0; i < dw * dh; ++i) {
                    unsigned char c[3] = { img[i] & 255, (img[i] >> 8) & 255, (img[i] >> 16) & 255 };
                    if ((img[i] >> 24) == 0) c[0] = 255, c[1] = 0, c[2] = 255;
                    fwrite(c, 1, 3, g);
                }
                for (int i = 0; i < dw * dh; ++i) {
                    unsigned char c[3] = { (unsigned char)(reg[i] * 37), (unsigned char)(reg[i] * 91), (unsigned char)(reg[i] * 53) };
                    if (reg[i] == 0xFF) c[0] = c[1] = c[2] = 0;
                    fwrite(c, 1, 3, g);
                }
                fclose(g);
            }
        }
        /* TMC_OVERLAY_SEQ="t:x,y;d:dx,dy;p:n;..." : taps (t), drags (d, by dx,dy in
         * screen px), plain paints (p, n frames); each step writes overlay_<i>.ppm. */
        if (getenv("TMC_OVERLAY_SEQ")) {
            extern void Port_SecondScreen_OnTap(int x, int y, int longPress);
            extern void TmcVitaUi_TestOverlayDrag(int dx, int dy);
            extern void Port_SecondScreen_MapZoom(int dir);
            char seq[512];
            snprintf(seq, sizeof(seq), "%s", getenv("TMC_OVERLAY_SEQ"));
            int step = 0;
            uint32_t tick = sFrame + 3;
            for (char* tok = strtok(seq, ";"); tok; tok = strtok(NULL, ";"), ++step) {
                int a = 0, b = 0;
                if (tok[0] == 't' && sscanf(tok + 2, "%d,%d", &a, &b) == 2) Port_SecondScreen_OnTap(a, b, 0);
                else if (tok[0] == 'd' && sscanf(tok + 2, "%d,%d", &a, &b) == 2) TmcVitaUi_TestOverlayDrag(a, b);
                else if (tok[0] == 'z' && sscanf(tok + 2, "%d", &a) == 1) Port_SecondScreen_MapZoom(a); /* L/R */
                int frames = (tok[0] == 'p' && sscanf(tok + 2, "%d", &a) == 1) ? a : 12;
                for (int t = 0; t < frames; ++t) Port_SecondScreen_PaintInto(px, W, H, W, &snap, tick++);
                char name[64];
                snprintf(name, sizeof(name), "overlay_%d.ppm", step);
                FILE* g = fopen(name, "wb");
                fprintf(g, "P6\n%d %d\n255\n", W, H);
                for (int i = 0; i < W * H; ++i) { unsigned char c[3] = { px[i] & 255, (px[i] >> 8) & 255, (px[i] >> 16) & 255 }; fwrite(c, 1, 3, g); }
                fclose(g);
            }
        }
    }
    /* TMC_OVERLAY_EVERY=n: after TMC_OVERLAY_DUMP, repaint the overlay every n
     * frames (3 paints, like the dump) and write overlay_f<frame>.ppm, so the
     * overlay can be checked against a changing game state. */
    if (getenv("TMC_OVERLAY_DUMP") && getenv("TMC_OVERLAY_EVERY")) {
        unsigned first = (unsigned)atoi(getenv("TMC_OVERLAY_DUMP"));
        unsigned every = (unsigned)atoi(getenv("TMC_OVERLAY_EVERY"));
        if (every > 0 && sFrame > first && (sFrame - first) % every == 0) {
            static uint32_t epx[544 * 960];
            SecondScreenSnapshot snap;
            Port_SecondScreenState_Read(&snap);
            int W = getenv("TMC_OVERLAY_W") ? atoi(getenv("TMC_OVERLAY_W")) : 960;
            int H = getenv("TMC_OVERLAY_H") ? atoi(getenv("TMC_OVERLAY_H")) : 544;
            for (int t = 0; t < 3; ++t) Port_SecondScreen_PaintInto(epx, W, H, W, &snap, (uint32_t)(sFrame * 4 + t));
            char name[64];
            snprintf(name, sizeof(name), "overlay_f%u.ppm", sFrame);
            FILE* g = fopen(name, "wb");
            fprintf(g, "P6\n%d %d\n255\n", W, H);
            for (int i = 0; i < W * H; ++i) { unsigned char c[3] = { epx[i] & 255, (epx[i] >> 8) & 255, (epx[i] >> 16) & 255 }; fwrite(c, 1, 3, g); }
            fclose(g);
        }
    }
    if (warped && getenv("TMC_GLOBAL_FLAG")) {
        /* TMC_GLOBAL_FLAG=<id>: set one global story flag (e.g. 0x14 = met Ezlo). */
        static int flagSet;
        if (!flagSet) {
            extern void SetGlobalFlag(u32);
            SetGlobalFlag((u32)strtoul(getenv("TMC_GLOBAL_FLAG"), NULL, 0));
            flagSet = 1;
        }
    }
    if (warped && !cheated && getenv("TMC_CHEAT_ALL")) {
        Port_DebugAction_GiveAllItems();
        Port_DebugAction_MaxHearts();
        cheated = 1;
    }
}
