#ifndef PORT_WS_WINDOW_H
#define PORT_WS_WINDOW_H

/*
 * Circular GBA windows in the wide views (Vita port).
 *
 * The iris fade (sub_0801E1EC) and the lantern light of dark rooms
 * (sub_0801E160) feed WIN0H per scanline by HBlank DMA: 160 lines, x up to
 * 240. Breitbild/Full View frames are wider and taller, so the window used to
 * force the normal 240x160 view. The port records the circle and recomputes
 * it for the frame actually rendered (cpu/mode1.h,
 * virtuappu_mode1_ws_win0_override). At 240x160 nothing changes.
 *
 * Static rectangles (WIN0/WIN1 without HBlank DMA) are widened too: an edge
 * on the GBA screen border (x 240, y 160) moves to the frame border; effects
 * that clip a BG area to the screen report the unclipped rectangle
 * (Port_WsWindow_Rect: Temple of Droplets, Big Goron, light door).
 */

#include "global.h"

#define PORT_WS_WINDOW_LIGHT 0 /* lantern: radius in world pixels */
#define PORT_WS_WINDOW_IRIS 1  /* fade iris: radius scaled to the frame */
#define PORT_WS_WINDOW_TRIANGLE 2 /* boss-door triangle (sub_0801E49C) */

#ifdef TMC_VITA
/* Game side: a circle (screen coords relative to the scroll position, the
 * frame's top-left) was written to the WIN0H table / the window was reset. */
void Port_WsWindow_Circle(s32 x, s32 y, s32 count, int kind);
void Port_WsWindow_Clear(void);
void Port_WsWindow_Triangle(s32 x, s32 y, s32 radius, u32 angle);
/* Game side, right after writing WINxH/WINxV: the rectangle before it was
 * clamped to 240x160 (screen coords). Used while the registers still hold
 * the values written then. */
void Port_WsWindow_Rect(int win, s32 left, s32 right, s32 top, s32 bottom);

/* Policy: the active windows can be drawn in a wide frame. */
int Port_WsWindow_WideCapable(unsigned displayControl);

/* Presenter, right before the frame is rendered. */
void Port_WsWindow_PrepareRender(int frameWidth, int frameHeight);
#endif

#endif
