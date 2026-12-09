/*
 * Diagnostics written to minishcap-log.txt so a test run on real hardware can
 * be evaluated afterwards without a debugger:
 *  - start-up info (version, date/time, firmware, model, clocks, battery,
 *    memory, settings, ROM)
 *  - every 5 s: frame rate and per-stage frame timings, audio render cost and
 *    underruns, free memory, battery/clock, picture size, game task / area /
 *    room / player position
 *  - as it happens: area/room changes, picture size / Full View fallback
 *    changes, hitches (single frames > 50 ms), menu/cheat actions
 * The last lines before a crash therefore say where and in what state the
 * game was.
 */
#include "tmc_diag.h"
#include "tmc_platform.h"

#include "main.h"
#include "room.h"
#include "player.h"
#include "save.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define REPORT_INTERVAL_US 5000000u

typedef struct Stat {
    uint64_t sum;
    uint32_t max;
    uint32_t count;
} Stat;

static Stat sStage[TMC_DIAG_STAGE_COUNT];
static const char* const kStageNames[TMC_DIAG_STAGE_COUNT] = { "logic", "ppu", "draw", "vsync" };
static uint64_t sReportStart;
static uint32_t sFrames;
static uint32_t sSlowFrames; /* frame-to-frame interval > 20 ms */
static uint64_t sLastFrameUs;
static uint32_t sMaxInterval;

/* audio (written by the audio thread; plain counters, read approximately) */
static volatile uint32_t sAudioBuffers, sAudioUnderruns, sAudioRenderMaxUs;
static volatile uint64_t sAudioRenderSumUs;

static int sLastTask = -1, sLastArea = -1, sLastRoom = -1;
static uint32_t sTotalFrames;
static uint64_t sStartUs;

/* picture size: changes are logged once they held for VIEW_SETTLE frames, so
 * scroll transitions (a few frames of 266x160) give one line, not dozens */
#define VIEW_SETTLE 10
static int sViewW, sViewH, sViewReason = -1;      /* last logged */
static int sCandW, sCandH, sCandReason, sCandFrames; /* pending */
static uint32_t sViewChanges;                       /* per report */

/* hitches: frame gaps > HITCH_US, logged singly up to 5 per report interval */
#define HITCH_US 50000u
static uint32_t sHitches, sHitchesLogged;

void TmcDiag_Logf(const char* fmt, ...) {
    char line[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    TmcSys_Log(line);
}

static uint64_t sFrameBusyUs; /* logic + ppu + draw of the current frame */
static double sBusyEma;       /* smoothed over ~30 frames */

double TmcDiag_RecentBusyMs(void) { return sBusyEma / 1000.0; }

void TmcDiag_Stage(TmcDiagStage stage, uint64_t us) {
    if (stage >= TMC_DIAG_STAGE_COUNT) return;
    if (stage != TMC_DIAG_VSYNC) sFrameBusyUs += us;
    Stat* s = &sStage[stage];
    s->sum += us;
    s->count++;
    if (us > s->max) s->max = (uint32_t)us;
}

void TmcDiag_AudioBuffer(uint64_t renderUs, bool underrun) {
    sAudioBuffers++;
    sAudioRenderSumUs += renderUs;
    if (renderUs > sAudioRenderMaxUs) sAudioRenderMaxUs = (uint32_t)renderUs;
    if (underrun) sAudioUnderruns++;
}

static double Elapsed(void) { return sStartUs ? (double)(TmcSys_TimeUs() - sStartUs) / 1e6 : 0.0; }

static void LogGameState(const char* tag) {
    TmcDiag_Logf("[%s] t=%.1fs frame=%u task=%d area=%02x room=%02x pos=%d,%d hp=%d/%d\n", tag, Elapsed(),
                 sTotalFrames, (int)gMain.task, (unsigned)gRoomControls.area, (unsigned)gRoomControls.room,
                 gMain.task == TASK_GAME ? (int)(gPlayerEntity.base.x.HALF.HI - gRoomControls.origin_x) : 0,
                 gMain.task == TASK_GAME ? (int)(gPlayerEntity.base.y.HALF.HI - gRoomControls.origin_y) : 0,
                 (int)gSave.stats.health, (int)gSave.stats.maxHealth);
}

void TmcDiag_View(int width, int height, int fallbackReason) {
    if (width == sViewW && height == sViewH && fallbackReason == sViewReason) {
        sCandFrames = 0;
        return;
    }
    if (width != sCandW || height != sCandH || fallbackReason != sCandReason || sCandFrames == 0) {
        sCandW = width;
        sCandH = height;
        sCandReason = fallbackReason;
        sCandFrames = 1;
        if (sViewReason >= 0) return; /* first frame: log at once */
    } else if (++sCandFrames < VIEW_SETTLE) {
        return;
    }
    TmcDiag_Logf("[view] t=%.1fs frame=%u %dx%d -> %dx%d fallback=%d area=%02x room=%02x\n", Elapsed(), sTotalFrames,
                 sViewW, sViewH, width, height, fallbackReason, (unsigned)gRoomControls.area,
                 (unsigned)gRoomControls.room);
    sViewW = width;
    sViewH = height;
    sViewReason = fallbackReason;
    sCandFrames = 0;
    ++sViewChanges;
}

void TmcDiag_FrameDone(void) {
    const uint64_t now = TmcSys_TimeUs();
    ++sTotalFrames;
    if (sStartUs == 0) sStartUs = now;
    if (sReportStart == 0) sReportStart = now;
    if (sLastFrameUs) {
        const uint64_t dt = now - sLastFrameUs;
        extern bool Port_Config_VitaHalfRate(void);
        /* "slow" = longer than one display refresh plus margin (two in 30 fps mode). */
        if (dt > (Port_Config_VitaHalfRate() ? 37000u : 20000u)) ++sSlowFrames;
        if (dt > sMaxInterval) sMaxInterval = (uint32_t)dt;
        if (dt > HITCH_US) {
            ++sHitches;
            if (sHitchesLogged < 5) {
                ++sHitchesLogged;
                TmcDiag_Logf("[hitch] t=%.1fs frame=%u gap=%.1fms task=%d area=%02x room=%02x view=%dx%d\n",
                             Elapsed(), sTotalFrames, dt / 1000.0, (int)gMain.task, (unsigned)gRoomControls.area,
                             (unsigned)gRoomControls.room, sViewW, sViewH);
            }
        }
    }
    sLastFrameUs = now;
    ++sFrames;
    sBusyEma = sBusyEma == 0.0 ? (double)sFrameBusyUs : sBusyEma + ((double)sFrameBusyUs - sBusyEma) / 30.0;
    sFrameBusyUs = 0;

    /* Scene changes are logged immediately. */
    const int task = (int)gMain.task;
    const int area = gMain.task == TASK_GAME ? (int)gRoomControls.area : -1;
    const int room = gMain.task == TASK_GAME ? (int)gRoomControls.room : -1;
    if (task != sLastTask || area != sLastArea || room != sLastRoom) {
        sLastTask = task;
        sLastArea = area;
        sLastRoom = room;
        LogGameState("scene");
    }

    if (now - sReportStart < REPORT_INTERVAL_US) return;
    const double secs = (double)(now - sReportStart) / 1e6;
    char line[400];
    int n = snprintf(line, sizeof(line), "[perf] t=%.1fs fps=%.1f slow=%u hitches=%u maxgap=%.1fms", Elapsed(),
                     sFrames / secs, sSlowFrames, sHitches, sMaxInterval / 1000.0);
    for (int i = 0; i < TMC_DIAG_STAGE_COUNT; ++i) {
        const Stat* s = &sStage[i];
        if (s->count && n < (int)sizeof(line))
            n += snprintf(line + n, sizeof(line) - n, " %s=%.2f/%.2fms", kStageNames[i],
                          (double)s->sum / s->count / 1000.0, s->max / 1000.0);
    }
    {
        extern uint32_t TmcVita_TakeCatchUpSkips(void);
        const uint32_t skips = TmcVita_TakeCatchUpSkips();
        if (skips && n < (int)sizeof(line)) n += snprintf(line + n, sizeof(line) - n, " catchup=%u", skips);
    }
    if (sAudioBuffers && n < (int)sizeof(line))
        n += snprintf(line + n, sizeof(line) - n, " audio=%.2f/%.2fms underruns=%u",
                      (double)sAudioRenderSumUs / sAudioBuffers / 1000.0, sAudioRenderMaxUs / 1000.0,
                      sAudioUnderruns);
    if (n < (int)sizeof(line)) n += snprintf(line + n, sizeof(line) - n, " mem=%s\n", TmcDiag_MemoryText());
    TmcSys_Log(line);
    TmcDiag_Logf("[status] view=%dx%d fallback=%d viewchanges=%u %s\n", sViewW, sViewH, sViewReason, sViewChanges,
                 TmcDiag_PlatformText());
    LogGameState("state");

    memset(sStage, 0, sizeof(sStage));
    sReportStart = now;
    sFrames = sSlowFrames = sMaxInterval = 0;
    sHitches = sHitchesLogged = sViewChanges = 0;
    sAudioBuffers = sAudioUnderruns = sAudioRenderMaxUs = 0;
    sAudioRenderSumUs = 0;
}
