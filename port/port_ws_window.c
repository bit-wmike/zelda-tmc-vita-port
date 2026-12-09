#include "port_ws_window.h"

#ifdef TMC_VITA
#include "cpu/mode1.h"
#include "port_hdma.h"
#include "physics.h"
#include "room.h"
#include "screen.h"

#include <math.h>
#include <string.h>

#define DISPCNT_WIN0 0x2000u
#define DISPCNT_WIN1 0x4000u

static struct {
    s32 x, y, count;
    s32 scrollX, scrollY; /* camera when the circle was set */
    int kind;
    u32 angle; /* triangle only */
    int valid;
} sCircle;

extern u8 gIoMem[];

/* The circle is live while the HBlank DMA it started still feeds WIN0H
 * (on the GBA a closed iris stays black until the DMA is stopped). Other
 * WIN0 users (static rectangles) never match. */
static int CircleLive(void) {
    return sCircle.valid && port_hdma_dest_overlaps(gIoMem + 0x40, gIoMem + 0x42);
}

void Port_WsWindow_Circle(s32 x, s32 y, s32 count, int kind) {
    sCircle.x = x;
    sCircle.y = y;
    sCircle.count = count;
    sCircle.kind = kind;
    sCircle.scrollX = gRoomControls.scroll_x;
    sCircle.scrollY = gRoomControls.scroll_y;
    sCircle.valid = 1;
}

void Port_WsWindow_Triangle(s32 x, s32 y, s32 radius, u32 angle) {
    Port_WsWindow_Circle(x, y, radius, PORT_WS_WINDOW_TRIANGLE);
    sCircle.angle = angle;
}

void Port_WsWindow_Clear(void) {
    sCircle.valid = 0;
}

static struct {
    s32 l, r, t, b;
    s32 scrollX, scrollY;
    u16 regH, regV; /* WINxH/WINxV as the game wrote them with this rect */
    int valid;
} sRect[2];

void Port_WsWindow_Rect(int win, s32 left, s32 right, s32 top, s32 bottom) {
    if (win < 0 || win > 1) return;
    sRect[win].l = left;
    sRect[win].r = right;
    sRect[win].t = top;
    sRect[win].b = bottom;
    sRect[win].scrollX = gRoomControls.scroll_x;
    sRect[win].scrollY = gRoomControls.scroll_y;
    sRect[win].regH = win ? gScreen.controls.window1HorizontalDimensions : gScreen.controls.window0HorizontalDimensions;
    sRect[win].regV = win ? gScreen.controls.window1VerticalDimensions : gScreen.controls.window0VerticalDimensions;
    sRect[win].valid = 1;
}

static u16 IoReg(unsigned off) {
    return (u16)(gIoMem[off] | (gIoMem[off + 1] << 8));
}

/* A window can be widened unless an HBlank DMA reshapes it per line (other
 * than the circles above). */
static int WindowWideCapable(int win) {
    if (win == 0) return CircleLive() || !port_hdma_dest_overlaps(gIoMem + 0x40, gIoMem + 0x42);
    return !port_hdma_dest_overlaps(gIoMem + 0x42, gIoMem + 0x44);
}

int Port_WsWindow_WideCapable(unsigned displayControl) {
    if ((displayControl & DISPCNT_WIN0) && !WindowWideCapable(0)) return 0;
    if ((displayControl & DISPCNT_WIN1) && !WindowWideCapable(1)) return 0;
    return 1; /* OBJ window: sprites are already in frame coordinates */
}

/* Rectangle for the wide frame: the game's unclipped one when it still
 * matches the registers, else the registers with screen-border edges moved
 * to the frame border. Returns 0 to keep the registers as they are. */
static int WideRect(int win, int frameWidth, int frameHeight, u16 out[4]) {
    const u16 h = IoReg(win ? 0x42 : 0x40);
    const u16 v = IoReg(win ? 0x46 : 0x44);
    s32 l, r, t, b;
    if (sRect[win].valid && sRect[win].regH == h && sRect[win].regV == v) {
        l = sRect[win].l + sRect[win].scrollX - gRoomControls.scroll_x;
        r = sRect[win].r + sRect[win].scrollX - gRoomControls.scroll_x;
        t = sRect[win].t + sRect[win].scrollY - gRoomControls.scroll_y;
        b = sRect[win].b + sRect[win].scrollY - gRoomControls.scroll_y;
    } else {
        l = h >> 8;
        r = h & 0xff;
        t = v >> 8;
        b = v & 0xff;
        if (l > r || t > b) return 0; /* wrapped spans: leave as authored */
        if (r >= 240) r = frameWidth;
        if (b >= 160) b = frameHeight;
    }
    if (l < 0) l = 0;
    if (t < 0) t = 0;
    if (r > frameWidth) r = frameWidth;
    if (b > frameHeight) b = frameHeight;
    if (r < l) r = l;
    if (b < t) b = t;
    out[0] = (u16)l;
    out[1] = (u16)r;
    out[2] = (u16)t;
    out[3] = (u16)b;
    return 1;
}

/* Triangle of sub_0801E49C, rebuilt for the whole frame: per line the
 * span between the outermost edges crossing it, x clamped to the frame. */
static void TriangleLines(s32 cx, s32 cy, s32 radius, u32 baseAngle, int frameWidth, int frameHeight) {
    static const u32 kOffsets[3] = { (u32)-0x40, 0x68, (u32)-0xe8 };
    s32 vx[3], vy[3];
    for (int i = 0; i < 3; ++i) {
        const u32 a = (baseAngle + kOffsets[i]) & 0xff;
        vx[i] = cx + (gSineTable[a + 0x40] * radius >> 8);
        vy[i] = cy + (gSineTable[a] * radius >> 8);
    }
    for (int line = 0; line < frameHeight; ++line) {
        s32 lo = 0x7fffffff, hi = -0x7fffffff;
        for (int e = 0; e < 3; ++e) {
            s32 x1 = vx[e], y1 = vy[e], x2 = vx[(e + 1) % 3], y2 = vy[(e + 1) % 3];
            if (y1 > y2) {
                s32 t = y1; y1 = y2; y2 = t;
                t = x1; x1 = x2; x2 = t;
            }
            if (y1 == y2 || line < y1 || line > y2) continue;
            s32 x = x1 + (s32)(((s64)(x2 - x1) * (line - y1)) / (y2 - y1));
            if (x < 0) x = 0;
            if (x > frameWidth) x = frameWidth;
            if (x < lo) lo = x;
            if (x > hi) hi = x;
        }
        u16 left = 0, right = 0;
        if (hi > lo) {
            left = (u16)lo;
            right = (u16)hi;
        }
        virtuappu_mode1_ws_win0_lines[line][0] = left;
        virtuappu_mode1_ws_win0_lines[line][1] = right;
    }
}

/* Half widths of a circle, same midpoint algorithm as sub_0801E24C. */
static void CircleHalfWidths(s32 radius, u16* out, s32 size) {
    s32 i = 0, r = radius, d = 3 - radius * 2;
    while (i <= r) {
        if (i < size) out[i] = (u16)r;
        if (r < size) out[r] = (u16)i;
        if (d < 0) {
            d += 6 + i++ * 4;
        } else {
            d += 10 + (i++ - (r--)) * 4;
        }
    }
}

void Port_WsWindow_PrepareRender(int frameWidth, int frameHeight) {
    static u16 sHalf[512];
    const int wide = frameWidth > 240 || frameHeight > 160;
    const unsigned dispcnt = IoReg(0);
    virtuappu_mode1_ws_win0_override = false;
    virtuappu_mode1_ws_win_rect_override[0] = false;
    virtuappu_mode1_ws_win_rect_override[1] = false;
    if (!(dispcnt & DISPCNT_WIN0)) sRect[0].valid = 0;
    if (!(dispcnt & DISPCNT_WIN1)) sRect[1].valid = 0;
    if (!wide) return;
    for (int win = 0; win < 2; ++win) {
        if (!(dispcnt & (win ? DISPCNT_WIN1 : DISPCNT_WIN0)) || !WindowWideCapable(win)) continue;
        if (win == 0 && CircleLive()) continue;
        virtuappu_mode1_ws_win_rect_override[win] = WideRect(win, frameWidth, frameHeight,
                                                             virtuappu_mode1_ws_win_rect[win]) != 0;
    }
    if (!CircleLive()) return;
    if (frameHeight > MODE1_GBA_HEIGHT) frameHeight = MODE1_GBA_HEIGHT;

    s32 count = sCircle.count;
    if (sCircle.kind == PORT_WS_WINDOW_TRIANGLE) {
        const double scale = sqrt((double)(frameWidth * frameWidth + frameHeight * frameHeight)) /
                             sqrt(240.0 * 240.0 + 160.0 * 160.0);
        s32 tx, ty;
        if (sCircle.x == 0x78 && sCircle.y == 0x50) { /* no parent: screen centre */
            tx = frameWidth / 2;
            ty = frameHeight / 2;
        } else {
            tx = sCircle.x + sCircle.scrollX - gRoomControls.scroll_x;
            ty = sCircle.y + sCircle.scrollY - gRoomControls.scroll_y;
        }
        TriangleLines(tx, ty, (s32)(count * scale + 0.5), sCircle.angle, frameWidth, frameHeight);
        virtuappu_mode1_ws_win0_override = true;
        return;
    }
    if (sCircle.kind == PORT_WS_WINDOW_IRIS) {
        /* Fully open (150) must still reach the corners of the wide frame. */
        const double scale = sqrt((double)(frameWidth * frameWidth + frameHeight * frameHeight)) /
                             sqrt(240.0 * 240.0 + 160.0 * 160.0);
        count = (s32)(count * scale + 0.5);
    }
    if (count < 0) count = 0;
    if (count > (s32)(sizeof(sHalf) / sizeof(sHalf[0])) - 1) count = (s32)(sizeof(sHalf) / sizeof(sHalf[0])) - 1;
    memset(sHalf, 0, sizeof(sHalf));
    if (sCircle.kind == PORT_WS_WINDOW_IRIS) {
        CircleHalfWidths(count, sHalf, (s32)(sizeof(sHalf) / sizeof(sHalf[0])));
    } else {
        /* Lantern: the game built the half widths for this radius already. */
        extern s16 gUnk_02018EE0[0x800];
        for (s32 k = 0; k < count; ++k) sHalf[k] = (u16)gUnk_02018EE0[k];
    }

    /* The circle is anchored in the world: if the camera moved since it was
     * set (Full View snaps the camera when it switches on), follow it. */
    const s32 cx = sCircle.x + sCircle.scrollX - gRoomControls.scroll_x;
    const s32 cy = sCircle.y + sCircle.scrollY - gRoomControls.scroll_y;
    for (int line = 0; line < frameHeight; ++line) {
        s32 dy = line - cy;
        if (dy < 0) dy = -dy;
        u16 left = 0, right = 0;
        if (dy < count) {
            s32 l = cx - (s32)sHalf[dy];
            s32 r = cx + (s32)sHalf[dy];
            if (l < 0) l = 0;
            if (r > frameWidth - 1) r = frameWidth;
            if (r > l) {
                left = (u16)l;
                right = (u16)r;
            }
        }
        virtuappu_mode1_ws_win0_lines[line][0] = left;
        virtuappu_mode1_ws_win0_lines[line][1] = right;
    }
    virtuappu_mode1_ws_win0_override = true;
}
#endif
