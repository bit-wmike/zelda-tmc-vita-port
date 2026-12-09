#ifndef TMC_DIAG_H
#define TMC_DIAG_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum TmcDiagStage {
    TMC_DIAG_LOGIC, /* game code between two presents */
    TMC_DIAG_PPU,   /* software PPU render */
    TMC_DIAG_DRAW,  /* texture upload + GPU submit (+ UI) */
    TMC_DIAG_VSYNC, /* waiting for the display */
    TMC_DIAG_STAGE_COUNT
} TmcDiagStage;

void TmcDiag_Logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void TmcDiag_Stage(TmcDiagStage stage, uint64_t us);
void TmcDiag_FrameDone(void);
void TmcDiag_AudioBuffer(uint64_t renderUs, bool underrun);
/* Platform: one-shot start-up information and a short free-memory string. */
void TmcDiag_LogSystemInfo(void);
const char* TmcDiag_MemoryText(void);
/* Platform: short live status for the 5 s report (battery, clock, ...). */
const char* TmcDiag_PlatformText(void);
/* Rendered picture of this frame (before the presenter scales it) and the
 * Full View fallback reason; changes are logged. */
void TmcDiag_View(int width, int height, int fallbackReason);
/* Corner display: smoothed CPU time per frame (logic + render + draw) in ms. */
double TmcDiag_RecentBusyMs(void);
/* Platform: battery percent (cached, -1 = unknown). */
int TmcDiag_BatteryPercent(void);

#ifdef __cplusplus
}
#endif

#endif
