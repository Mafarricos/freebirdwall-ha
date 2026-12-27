#ifndef FW_RICKROLL_H
#define FW_RICKROLL_H
/* "Rickroll" quiet-sky screensaver: an original, procedural dancing-singer
 * silhouette for the 128x64 panel, drawn from primitives every frame.
 *
 * Clean-room note: no code, frames, artwork or lyrics were taken from
 * johnsoupir/ASCII_Rickroll (which carries no licence and whose frames derive
 * from the music video) or from the video itself. The figure, poses and stage
 * below were designed for this panel from scratch: a generic 1980s singer
 * (quiff, jacket, white shirt, microphone) doing a step-touch sway, computed
 * from small integer pose tables. The only nod to the meme is the word
 * "RICK ROLL" beside him.
 *
 * Cost: header-only, no state, no allocation per frame; the pose tables are
 * a few dozen bytes of const data. The caller redraws at
 * FW_RICKROLL_FRAME_MS intervals through draw_atomic(), like Matrix rain. */
#include <stdint.h>
#include "fw_text.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { FW_RICKROLL_FRAMES = 16, FW_RICKROLL_FRAME_MS = 125 };

/* Frame index for an elapsed time; wraps, negative-safe via unsigned math. */
static inline int fw_rickroll_frame_at(uint32_t elapsed_ms){
    return (int)((elapsed_ms / FW_RICKROLL_FRAME_MS) % FW_RICKROLL_FRAMES);
}

static inline void rr_rect(const FwSurface *s, int x, int y, int w, int h, FwRgb c){
    fw_fill_rect(s, x, y, w, h, c);
}

/* Filled disc by rows (r <= 8 here, so the loop is tiny). */
static inline void rr_disc(const FwSurface *s, int cx, int cy, int r, FwRgb c){
    for (int dy = -r; dy <= r; ++dy) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r) ++dx;
        rr_rect(s, cx - dx, cy + dy, 2 * dx + 1, 1, c);
    }
}

/* Thick line: stamp a t x t block along the segment. */
static inline void rr_line(const FwSurface *s, int x0, int y0, int x1, int y1, int t, FwRgb c){
    int dx = x1 - x0, dy = y1 - y0;
    int steps = dx < 0 ? -dx : dx;
    if ((dy < 0 ? -dy : dy) > steps) steps = dy < 0 ? -dy : dy;
    if (!steps) steps = 1;
    for (int i = 0; i <= steps; ++i)
        rr_rect(s, x0 + dx * i / steps - t / 2, y0 + dy * i / steps - t / 2, t, t, c);
}

/* One floating quaver: head disc, stem, flag. */
static inline void rr_note(const FwSurface *s, int x, int y, FwRgb c){
    rr_disc(s, x, y, 2, c);
    rr_rect(s, x + 2, y - 7, 1, 7, c);
    rr_rect(s, x + 2, y - 7, 3, 2, c);
}

/* Draw frame `frame` (any int; taken modulo FW_RICKROLL_FRAMES).
 * Layout on 128x64: dancer centred near x=38, "RICK / ROLL" at scale 2 on
 * the right, notes drifting up around both. */
static inline void fw_rickroll_draw(const FwSurface *s, int frame){
    /* Pose tables, one entry per frame of the 16-step loop (2 s at 8 fps):
     * sway = hips/head sideways, bob = vertical bounce (negative = up),
     * arm = free-arm swing, mic = microphone hand height. All original. */
    static const int8_t sway[FW_RICKROLL_FRAMES] =
        {0, 2, 3, 4, 4, 3, 2, 0, 0, -2, -3, -4, -4, -3, -2, 0};
    static const int8_t bob[FW_RICKROLL_FRAMES] =
        {0, -1, -2, -1, 0, -1, -2, -1, 0, -1, -2, -1, 0, -1, -2, -1};
    static const int8_t arm[FW_RICKROLL_FRAMES] =
        {-6, -3, 0, 3, 6, 3, 0, -3, -6, -3, 0, 3, 6, 3, 0, -3};
    int f = frame % FW_RICKROLL_FRAMES;
    if (f < 0) f += FW_RICKROLL_FRAMES;
    int cx = 38 + sway[f];            /* dancer centre line */
    int by = bob[f];                  /* bounce offset */
    int step = (f / 4) & 1;           /* which foot taps out, swaps each beat */
    const FwRgb skin = {255, 190, 140}, hair = {120, 70, 30};
    const FwRgb jacket = {25, 25, 60}, rim = {0, 200, 255};
    const FwRgb shirt = {245, 245, 245}, trousers = {45, 45, 55};
    const FwRgb shoe = {230, 230, 230};

    fw_clear(s);
    /* Stage: purple backdrop bands, a dim halo behind the dancer, floor. */
    rr_rect(s, 0, 0, s->width, 20, (FwRgb){30, 0, 60});
    rr_rect(s, 0, 20, s->width, 20, (FwRgb){45, 0, 80});
    rr_rect(s, 0, 40, s->width, 18, (FwRgb){60, 0, 95});
    rr_disc(s, 38, 32, 27, (FwRgb){85, 20, 120});
    rr_rect(s, 0, 58, s->width, 6, (FwRgb){20, 20, 40});
    rr_rect(s, 0, 58, s->width, 1, (FwRgb){0, 160, 200});
    /* Spotlight cones from the top corners, dim so the figure stays readable. */
    for (int y = 0; y < 26; ++y) {
        rr_rect(s, 4 + y / 2, y, 2 + y / 4, 1, (FwRgb){55, 45, 8});
        rr_rect(s, 70 - y / 2, y, 2 + y / 4, 1, (FwRgb){55, 45, 8});
    }
    /* Notes drift upward and wrap, phase-shifted per note. */
    {
        static const int8_t nx[4] = {8, 66, 118, 74};
        static const FwRgb nc[4] = {{0, 220, 255}, {255, 210, 0},
                                    {255, 90, 180}, {120, 255, 140}};
        for (int i = 0; i < 4; ++i) {
            int y = 52 - (int)((f * 3 + i * 13) % 44);
            rr_note(s, nx[i] + ((f + i * 4) % 5) - 2, y, nc[i]);
        }
    }

    /* Legs: one planted, the other taps out to the side; swap every 4 frames.
     * Hips at y=41, shoes land on the floor line y=57. */
    {
        int hip_y = 41 + by;
        int planted = step ? -1 : 1;  /* side of the planted leg */
        rr_line(s, cx + planted * 4, hip_y, cx + planted * 6, 49, 5, trousers);
        rr_line(s, cx + planted * 6, 49, cx + planted * 6, 56, 5, trousers);
        rr_rect(s, cx + planted * 6 - 3, 56, 8, 2, shoe);
        int tap_x = cx - planted * (13 + (f % 4 == 2 ? 2 : 0));
        rr_line(s, cx - planted * 4, hip_y, cx - planted * 9, 48 + by, 5, trousers);
        rr_line(s, cx - planted * 9, 48 + by, tap_x, 55, 5, trousers);
        rr_rect(s, tap_x - 3, 55, 8, 2, shoe);
    }
    /* Torso: jacket widening to the hips, white shirt V, cyan rim light. */
    for (int y = 0; y < 20; ++y) {
        int half = 8 + y / 4;
        rr_rect(s, cx - half, 22 + by + y, 2 * half + 1, 1, jacket);
        rr_rect(s, cx - half, 22 + by + y, 1, 1, rim);
        rr_rect(s, cx + half, 22 + by + y, 1, 1, rim);
        if (y < 13) rr_rect(s, cx - (4 - y / 4), 22 + by + y, 2 * (4 - y / 4) + 1, 1, shirt);
    }
    rr_rect(s, cx - 10, 40 + by, 21, 2, (FwRgb){10, 10, 20});   /* belt */
    /* Free arm (viewer left) swings with the beat; mic arm (right) rises to
     * the mouth on the bounce and reaches out between beats. */
    {
        int sh_y = 25 + by;
        int hand_x = cx - 15, hand_y = sh_y + 11 + arm[f];
        rr_line(s, cx - 8, sh_y, cx - 13, sh_y + 6 + arm[f] / 2, 5, jacket);
        rr_line(s, cx - 13, sh_y + 6 + arm[f] / 2, hand_x, hand_y, 4, jacket);
        rr_disc(s, hand_x, hand_y, 2, skin);
        int mic_up = (f % 4 == 2);
        int mh_x = mic_up ? cx + 8 : cx + 16;
        int mh_y = mic_up ? 19 + by : sh_y + 8 - arm[f] / 2;
        rr_line(s, cx + 8, sh_y, cx + 13, sh_y + 6, 5, jacket);
        rr_line(s, cx + 13, sh_y + 6, mh_x, mh_y, 4, jacket);
        rr_disc(s, mh_x, mh_y, 2, skin);
        /* Microphone: handle from the hand, grey head ball. */
        rr_line(s, mh_x, mh_y, mh_x + (mic_up ? -2 : 3), mh_y - 4, 2, (FwRgb){30, 30, 30});
        rr_disc(s, mh_x + (mic_up ? -3 : 4), mh_y - 6, 2, (FwRgb){190, 190, 200});
    }
    /* Head: skin disc, hair cap with a quiff sweep, simple eyes/smile. */
    {
        int hx = cx, hy = 14 + by;
        rr_rect(s, hx - 2, hy + 5, 5, 4, skin);                  /* neck */
        rr_disc(s, hx, hy, 6, skin);
        for (int dy = -6; dy <= -2; ++dy) {                      /* hair cap */
            int dx = 0;
            while ((dx + 1) * (dx + 1) + dy * dy <= 36) ++dx;
            rr_rect(s, hx - dx, hy + dy, 2 * dx + 1, 1, hair);
        }
        rr_rect(s, hx - 5, hy - 8, 8, 2, hair);                  /* quiff */
        rr_rect(s, hx + 1, hy - 9, 4, 1, hair);
        rr_rect(s, hx - 3, hy + 1, 2, 2, (FwRgb){20, 20, 20});   /* eyes */
        rr_rect(s, hx + 2, hy + 1, 2, 2, (FwRgb){20, 20, 20});
        rr_rect(s, hx - 2, hy + 4, 5, 1, (FwRgb){160, 60, 60});  /* smile */
    }
    /* The meme, in words only. */
    fw_text_draw(s, 80, 16, "RICK", (FwRgb){255, 255, 255}, 2);
    fw_text_draw(s, 80, 34, "ROLL", (FwRgb){255, 210, 0}, 2);
}

#ifdef __cplusplus
}
#endif
#endif
