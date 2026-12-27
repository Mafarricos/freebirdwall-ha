/* Desktop tests for Frogger (fw_frogger) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef FW_FROGGER_LOCAL_STUB
#include "fw_arcade.h"
#else
#include "fw_games.h"
#endif

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwFrogger G;

static void tick_in(uint8_t key, uint8_t held, bool action){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].key = key;
    in.p[0].held = held;
    in.p[0].action = action;
    fw_frogger_tick(&G, &in);
}
static void tick_none(void){ tick_in(FW_KEY_NONE, 0, false); }
static void ticks(int n){ while (n-- > 0) tick_none(); }
static void start_playing(uint32_t seed){
    fw_frogger_init(&G, 128, 64, seed);
    tick_in(FW_KEY_NONE, 0, true);
    CHECK(G.phase == FW_GAME_PLAYING);
}
static int lane_of(int row){
    return row <= FW_FROGGER_RIVER_LAST ? row - 1 : 5 + row - FW_FROGGER_ROAD_FIRST;
}
/* Park a lane so panel px x is covered (or clear) with a margin, so the
 * sub-pixel lane advance of the next tick cannot flip the result. */
static void stage_lane(int row, int x, bool covered){
    int margin = covered ? 3 : 7;   /* clear: room for traffic to approach */
    for (int phase = 0; phase < 64 * 256; phase += 64) {
        G.lane_phase[lane_of(row)] = phase;
        if (fw_frogger_lane_covers(&G, row, x - margin) == covered &&
            fw_frogger_lane_covers(&G, row, x) == covered &&
            fw_frogger_lane_covers(&G, row, x + margin) == covered)
            return;
    }
    CHECK(0);   /* no such phase: the lane table is broken */
}
static int centre(void){ return (int)(G.x / 256) + FW_FROGGER_FROG_W / 2; }

static void test_init_and_lanes(void){
    fw_frogger_init(&G, 128, 64, 7);
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.score == 0);
    CHECK(G.row == FW_FROGGER_START_ROW && centre() == 60);
    CHECK(G.time_left == FW_FROGGER_TIME_S * 50 && G.homes == 0 && G.fly_home == -1);
    CHECK(fw_frogger_home_x(0) == 12 && fw_frogger_home_x(2) == 60 && fw_frogger_home_x(4) == 108);
    /* directions alternate, safe rows do not move, levels speed up */
    CHECK(fw_frogger_lane_velocity(&G, 1) < 0 && fw_frogger_lane_velocity(&G, 2) > 0);
    CHECK(fw_frogger_lane_velocity(&G, 6) == 0 && fw_frogger_lane_velocity(&G, 12) == 0);
    CHECK(fw_frogger_lane_velocity(&G, 9) > fw_frogger_lane_velocity(&G, 7));   /* fast car */
    {
        int32_t slow = fw_frogger_lane_velocity(&G, 9);
        G.level = 3;
        CHECK(fw_frogger_lane_velocity(&G, 9) > slow);
        G.level = 30;
        CHECK(fw_frogger_lane_velocity(&G, 9) <= 230 * 220 / 100);              /* capped */
    }
    /* every lane has both objects and gaps at the frog's column */
    G.level = 1;
    for (int row = 1; row <= 11; ++row) {
        bool any = false, gap = false;
        if (row == FW_FROGGER_MEDIAN_ROW) continue;
        for (int phase = 0; phase < 64 * 256; phase += 256) {
            G.lane_phase[lane_of(row)] = phase;
            if (fw_frogger_lane_covers(&G, row, 60)) any = true;
            else gap = true;
        }
        CHECK(any && gap);
    }
    /* ready starts on action, key, D-pad or by itself */
    fw_frogger_init(&G, 128, 64, 7);
    ticks(60);
    CHECK(G.phase == FW_GAME_PLAYING);
}

static void test_hops(void){
    start_playing(11);
    stage_lane(11, 60, false);
    tick_in(FW_KEY_UP, 0, false);                     /* onto the road, +10 */
    CHECK(G.row == 11 && G.score == 10 && !G.dead && G.facing == 0);
    tick_in(FW_KEY_DOWN, 0, false);                   /* queued behind the cooldown */
    CHECK(G.row == 11 && G.queue_count == 1);
    stage_lane(11, 60, false);
    ticks(14);                                        /* queued hop + its cooldown */
    CHECK(G.row == 12 && G.queue_count == 0 && G.hop_cd == 0);
    stage_lane(11, 60, false);
    tick_in(FW_KEY_UP, 0, false);                     /* no farming the same row */
    CHECK(G.row == 11 && G.score == 10);
    ticks(7);                                         /* (truck kept clear above) */
    tick_in(FW_KEY_DOWN, 0, false);
    ticks(7);
    CHECK(G.row == 12);
    /* grid hops left/right, clamped at the edges */
    tick_in(FW_KEY_LEFT, 0, false);
    CHECK(centre() == 52 && G.facing == 3);
    ticks(7);
    tick_in(FW_KEY_RIGHT, 0, false);
    CHECK(centre() == 60 && G.facing == 1);
    ticks(7);
    G.x = 0;
    tick_in(FW_KEY_LEFT, 0, false);
    CHECK(G.x == 0 && G.facing == 3);          /* against the edge */
    tick_in(FW_KEY_DOWN, 0, false);
    CHECK(G.row == 12 && G.facing == 2);
}

static void test_dpad_hold(void){
    start_playing(13);
    tick_in(FW_KEY_NONE, FW_HELD_LEFT, false);        /* tap: one hop at once */
    CHECK(centre() == 52);
    for (int i = 0; i < 6; ++i) tick_in(FW_KEY_NONE, FW_HELD_LEFT, false);
    CHECK(centre() == 52);                            /* cooldown: no repeat yet */
    tick_in(FW_KEY_NONE, FW_HELD_LEFT, false);        /* held: repeats */
    CHECK(centre() == 44);
    ticks(10);                                        /* released: stays */
    CHECK(centre() == 44);
    tick_in(FW_KEY_NONE, FW_HELD_UP | FW_HELD_LEFT, false);
    CHECK(G.facing == 0);                             /* up wins the diagonal */
}

static void test_road_and_river(void){
    /* traffic kills, then the frog respawns with the clock reset */
    start_playing(17);
    G.row = 8;
    stage_lane(8, centre(), true);
    tick_none();
    CHECK(G.dead && G.lives == 2);
    ticks(60);
    CHECK(!G.dead && G.row == FW_FROGGER_START_ROW && G.time_left > FW_FROGGER_TIME_S * 50 - 20);
    /* a log carries the frog at the lane speed */
    G.row = 2;
    G.x = 57 * 256;
    stage_lane(2, centre(), true);
    {
        int32_t x0 = G.x, vel = fw_frogger_lane_velocity(&G, 2);
        tick_none();
        CHECK(!G.dead && G.x == x0 + vel);
        ticks(20);
        CHECK(!G.dead && G.x == x0 + 21 * vel);
    }
    /* open water drowns */
    G.row = 3;
    stage_lane(3, centre(), false);
    tick_none();
    CHECK(G.dead && G.lives == 1);
    ticks(60);
    /* carried off the edge dies */
    G.row = 2;
    G.x = 124 * 256;
    stage_lane(2, centre(), true);
    for (int i = 0; i < 40 && !G.dead; ++i) tick_none();
    CHECK(G.dead && G.lives == 0);
    ticks(60);
    CHECK(G.phase == FW_GAME_OVER);
    tick_in(FW_KEY_NONE, 0, true);                    /* restart */
    CHECK(G.phase == FW_GAME_PLAYING && G.lives == 3 && G.score == 0 && G.level == 1);
}

static void test_diving_turtles(void){
    bool found = false;
    start_playing(19);
    /* find a phase/time where the turtles under x=60 have dived, while
     * the same geometry floats at another time */
    for (int phase = 0; phase < 64 * 256 && !found; phase += 64) {
        G.lane_phase[lane_of(1)] = phase;
        for (uint32_t t = 1; t < 640 && !found; ++t) {
            G.ticks = t;
            if (fw_frogger_lane_covers(&G, 1, 60)) continue;
            G.ticks = t + 160;
            if (!fw_frogger_lane_covers(&G, 1, 57) ||
                !fw_frogger_lane_covers(&G, 1, 60) ||
                !fw_frogger_lane_covers(&G, 1, 63)) continue;
            G.row = 1;
            G.x = 57 * 256;
            G.ticks = t - 1;                          /* the tick lands on t */
            tick_none();
            CHECK(G.dead);                            /* dived from under it */
            found = true;
        }
    }
    CHECK(found);
}

static void land_home(int bay){
    G.row = 1;
    G.x = (fw_frogger_home_x(bay) - 3) * 256;
    G.best_row = 1;
    tick_in(FW_KEY_UP, 0, false);
}

static void test_homes(void){
    start_playing(23);
    G.time_left = 1000;                               /* 20 s left */
    land_home(0);
    CHECK(!G.dead && G.homes == 1 && G.homes_filled == 1);
    CHECK(G.score == 10 + 50 + 200);                  /* row + home + time bonus */
    CHECK(G.row == FW_FROGGER_START_ROW);             /* next frog */
    /* the bonus fly */
    G.fly_home = 2;
    G.fly_timer = 400;
    G.time_left = 500;
    {
        uint32_t before = G.score;
        land_home(2);
        CHECK(G.score == before + 10 + 50 + 100 + 200 && G.fly_home == -1);
    }
    /* a filled bay and the hedge both kill */
    land_home(2);
    CHECK(G.dead && G.lives == 2);
    ticks(60);
    G.row = 1;
    G.x = 21 * 256;                                   /* centre 24: hedge */
    tick_in(FW_KEY_UP, 0, false);
    CHECK(G.dead && G.lives == 1);
}

static void test_level_and_extra_life(void){
    int32_t vel1;
    start_playing(29);
    vel1 = fw_frogger_lane_velocity(&G, 9);
    G.homes = 0x0f;
    G.homes_filled = 4;
    G.time_left = 250;
    land_home(4);
    CHECK(G.level == 2 && G.homes == 0 && G.homes_filled == 0);
    CHECK(G.score == 10 + 50 + 50 + 1000);            /* + level bonus */
    CHECK(G.phase == FW_GAME_READY && G.banner == 2);
    CHECK(fw_frogger_lane_velocity(&G, 9) > vel1);    /* faster lanes */
    tick_in(FW_KEY_NONE, 0, true);
    CHECK(G.phase == FW_GAME_PLAYING && G.row == FW_FROGGER_START_ROW);
    /* extra life every 5000 */
    G.level = 1;
    G.score = 4990;
    G.next_extra = 5000;
    G.lives = 3;
    stage_lane(11, centre(), false);
    tick_in(FW_KEY_UP, 0, false);
    CHECK(G.score == 5000 && G.lives == 4 && !G.dead);
}

static void test_timeout(void){
    start_playing(31);
    G.time_left = 2;
    tick_none();
    CHECK(!G.dead && G.time_left == 1);
    tick_none();
    CHECK(G.dead && G.lives == 2);
}

/* ------------------------------------------------------------ drawing */

static FwRgb FB[64][128];
static void fb_pixel(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    if (x >= 0 && x < 128 && y >= 0 && y < 64) FB[y][x] = c;
}
#ifdef FW_FROGGER_LOCAL_STUB
void fw_clear(const FwSurface *s){ fw_fill_rect(s, 0, 0, s->width, s->height, (FwRgb){0, 0, 0}); }
void fw_fill_rect(const FwSurface *s, int x, int y, int w, int h, FwRgb c){
    for (int yy = y; yy < y + h; ++yy)
        for (int xx = x; xx < x + w; ++xx)
            if (xx >= 0 && xx < s->width && yy >= 0 && yy < s->height) s->pixel(s->ctx, xx, yy, c);
}
void fw_hline(const FwSurface *s, int x, int y, int w, FwRgb c){ fw_fill_rect(s, x, y, w, 1, c); }
void fw_vline(const FwSurface *s, int x, int y, int h, FwRgb c){ fw_fill_rect(s, x, y, 1, h, c); }
int fw_text_draw(const FwSurface *s, int x, int y, const char *t, FwRgb c, int scale){
    (void)scale;
    for (int i = 0; t[i]; ++i) fw_fill_rect(s, x + i * 6, y, 5, 7, c);
    return x + (int)strlen(t) * 6;
}
int fw_text_draw_bg(const FwSurface *s, int x, int y, const char *t, FwRgb c, FwRgb bg, int scale){
    fw_fill_rect(s, x, y, (int)strlen(t) * 6, 8, bg);
    return fw_text_draw(s, x, y, t, c, scale);
}
#endif

static bool rgb_eq(FwRgb a, int r, int g, int b){ return a.r == r && a.g == g && a.b == b; }

static void test_draw(void){
    FwSurface s = { NULL, 128, 64, fb_pixel, NULL };
    int green = 0;
    start_playing(37);
    G.homes = 1;
    G.homes_filled = 1;
    G.fly_home = 3;
    fw_frogger_draw(&G, &s);
    CHECK(rgb_eq(FB[8][0], 20, 110, 35));             /* hedge */
    CHECK(rgb_eq(FB[8][36], 0, 20, 70));              /* empty bay */
    CHECK(rgb_eq(FB[32][0], 95, 30, 110));            /* median */
    CHECK(rgb_eq(FB[62][10], 60, 220, 80));           /* full timer bar */
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            if (rgb_eq(FB[y][x], 60, 230, 80)) ++green;
    CHECK(green > 20);                                /* frogs: player, home, lives */
    G.time_left = 100;
    fw_frogger_draw(&G, &s);
    CHECK(rgb_eq(FB[62][2], 250, 60, 60));            /* timer running out */
    CHECK(rgb_eq(FB[62][100], 40, 40, 40));
    G.dead = 10;
    fw_frogger_draw(&G, &s);                          /* death X, no crash */
    G.phase = FW_GAME_OVER;
    G.dead = 0;
    fw_frogger_draw(&G, &s);
    fw_frogger_init(&G, 128, 64, 37);
    fw_frogger_draw(&G, &s);                          /* ready banner */
}

static uint32_t soak_rand(uint32_t *s){
    uint32_t x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}

static void soak(FwFrogger *out, uint32_t seed){
    uint32_t rng = seed * 2654435761u + 1;
    fw_frogger_init(&G, 128, 64, seed);
    for (int i = 0; i < 100000; ++i) {
        uint32_t r = soak_rand(&rng);
        int filled = 0;
        if (G.phase != FW_GAME_PLAYING)
            tick_in(FW_KEY_NONE, 0, true);
        else if (r % 3 == 0)
            tick_in((uint8_t)(FW_KEY_LEFT + (r >> 8) % 4), 0, false);
        else if (r % 3 == 1)
            tick_in(FW_KEY_NONE, (uint8_t)(1u << ((r >> 8) % 4)), false);
        else
            tick_none();
        CHECK(G.row >= 0 && G.row <= FW_FROGGER_START_ROW);
        CHECK(G.x > -6 * 256 && G.x < 128 * 256);
        CHECK(G.lives >= 0 && G.lives <= 9 && G.level >= 1);
        CHECK(G.time_left >= 0 && G.time_left <= FW_FROGGER_TIME_S * 50);
        CHECK(G.queue_count >= 0 && G.queue_count <= 3);
        for (int b = 0; b < FW_FROGGER_HOMES; ++b) filled += (G.homes >> b) & 1;
        CHECK(filled == G.homes_filled);
        if (!G.dead && G.phase == FW_GAME_PLAYING) CHECK(G.row != FW_FROGGER_HOME_ROW);
    }
    *out = G;
}

static void test_soak(void){
    static FwFrogger a, b;
    soak(&a, 41);
    soak(&b, 41);
    CHECK(memcmp(&a, &b, sizeof a) == 0);             /* deterministic replay */
    printf("frogger soak: score %u level %d lives %d\n",
           (unsigned)a.score, a.level, a.lives);
}

#ifndef FW_FROGGER_LOCAL_STUB
static void test_arcade_wiring(void){
    static FwArcade A;
    char st[192];
    fw_arcade_init(&A, 128, 64, 5);
    CHECK(fw_arcade_join(&A, 0) == 0);
    CHECK(fw_arcade_message(&A, 0, "G f", 3, 0) && A.game == FW_ARCADE_FROGGER);
    fw_arcade_status(&A, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"frogger\"") && strstr(st, "\"lives\":3") &&
          strstr(st, "\"level\":1") && strstr(st, "\"homes\":0"));
    CHECK(fw_arcade_advance(&A, 0));                  /* ready tick */
    CHECK(fw_arcade_message(&A, 0, "A", 1, 10));
    fw_arcade_advance(&A, 20);
    CHECK(A.frogger.phase == FW_GAME_PLAYING);
    /* D-pad held mask hops left; queued keys hop too */
    CHECK(fw_arcade_message(&A, 0, "B 1", 3, 30));
    fw_arcade_advance(&A, 40);
    CHECK(A.frogger.x == 49 * 256);
    CHECK(fw_arcade_message(&A, 0, "B 0", 3, 50));
    CHECK(fw_arcade_message(&A, 0, "K r", 3, 50));
    for (uint32_t t = 60; t <= 220; t += 20) fw_arcade_advance(&A, t);
    CHECK(A.frogger.x == 57 * 256);
    fw_arcade_draw(&A, &(FwSurface){ NULL, 128, 64, fb_pixel, NULL });
    CHECK(fw_arcade_message(&A, 0, "X", 1, 300) && !fw_arcade_active(&A));
}
#endif

int main(void){
    test_init_and_lanes();
    test_hops();
    test_dpad_hold();
    test_road_and_river();
    test_diving_turtles();
    test_homes();
    test_level_and_extra_life();
    test_timeout();
    test_draw();
    test_soak();
#ifndef FW_FROGGER_LOCAL_STUB
    test_arcade_wiring();
#endif
    printf("test_frogger: %d checks ok (FwFrogger %zu bytes)\n", checks, sizeof(FwFrogger));
    return 0;
}
