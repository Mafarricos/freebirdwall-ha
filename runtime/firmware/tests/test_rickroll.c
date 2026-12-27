/* Rickroll quiet screensaver (fw_rickroll.h): frame timing/wrap, every frame
 * draws a legible dancer + caption inside 128x64, adjacent frames move, and
 * drawing is deterministic with no state between frames. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fw_rickroll.h"

static uint8_t fb[64][128][3];
static long pixel_calls;

static void px(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    assert(x >= 0 && x < 128 && y >= 0 && y < 64);
    fb[y][x][0] = c.r; fb[y][x][1] = c.g; fb[y][x][2] = c.b;
    ++pixel_calls;
}

static void render(int frame){
    FwSurface s = {NULL, 128, 64, px, NULL};
    memset(fb, 0, sizeof fb);
    pixel_calls = 0;
    fw_rickroll_draw(&s, frame);
}

static int count_color(int r, int g, int b){
    int n = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            if (fb[y][x][0] == r && fb[y][x][1] == g && fb[y][x][2] == b) ++n;
    return n;
}

static unsigned hash_fb(void){
    unsigned h = 2166136261u;
    const uint8_t *p = &fb[0][0][0];
    for (size_t i = 0; i < sizeof fb; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}

int main(void){
    /* Timing: 125 ms per frame, 16 frames, wraps every 2 s. */
    assert(fw_rickroll_frame_at(0) == 0);
    assert(fw_rickroll_frame_at(124) == 0);
    assert(fw_rickroll_frame_at(125) == 1);
    assert(fw_rickroll_frame_at(1999) == 15);
    assert(fw_rickroll_frame_at(2000) == 0);
    assert(fw_rickroll_frame_at(2000 * 7 + 375) == 3);

    unsigned hashes[FW_RICKROLL_FRAMES];
    static uint8_t prev[64][128][3];
    for (int f = 0; f < FW_RICKROLL_FRAMES; ++f) {
        render(f);
        hashes[f] = hash_fb();
        /* Stage fills the panel; dancer skin/hair/shirt and the white/yellow
         * caption are present in every pose, so the figure never vanishes. */
        assert(count_color(255, 190, 140) > 40);    /* face/hands */
        assert(count_color(120, 70, 30) > 20);      /* hair/quiff */
        assert(count_color(245, 245, 245) > 20);    /* shirt */
        assert(count_color(255, 255, 255) > 30);    /* "RICK" */
        assert(count_color(255, 210, 0) > 30);      /* "ROLL" + a note */
        assert(pixel_calls > 128 * 64);             /* backdrop + figure */
        if (f > 0) {                                /* the dance actually moves */
            int diff = 0;
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 128; ++x)
                    if (memcmp(fb[y][x], prev[y][x], 3)) ++diff;
            assert(diff > 50);
            assert(hashes[f] != hashes[f - 1]);
        }
        memcpy(prev, fb, sizeof fb);
    }
    /* Loop is seamless and stateless: frame 16 == frame 0, -1 == 15, and
     * redrawing a frame after others reproduces it exactly. */
    render(16); assert(hash_fb() == hashes[0]);
    render(-1); assert(hash_fb() == hashes[15]);
    render(7);  assert(hash_fb() == hashes[7]);

    printf("test_rickroll PASS\n");
    return 0;
}
