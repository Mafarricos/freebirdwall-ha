/* Desktop tests for Lode Runner (fw_lode) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwLode G;

static void tick_held(uint8_t held){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].held = held;
    fw_lode_tick(&G, &in);
}
static void tick_action(void){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].action = true;
    fw_lode_tick(&G, &in);
}
static void ticks_held(uint8_t held, int n){ while (n-- > 0) tick_held(held); }

/* fresh game, past READY; guards parked unless a test wakes them */
static void start(uint32_t seed){
    fw_lode_init(&G, 128, 64, seed);
    tick_action();
    CHECK(G.phase == FW_GAME_PLAYING);
}
static void freeze_guards(void){
    for (int i = 0; i < G.guard_count; ++i) {
        G.guard[i].alive = false;
        G.guard[i].respawn = 100000;
    }
}
static void place(int x, int y){
    G.player.x = G.player.px = (int8_t)x;
    G.player.y = G.player.py = (int8_t)y;
    G.player.step = 0;
}
static void place_guard(int i, int x, int y){
    G.guard[i].a.x = G.guard[i].a.px = (int8_t)x;
    G.guard[i].a.y = G.guard[i].a.py = (int8_t)y;
    G.guard[i].a.step = 0;
    G.guard[i].alive = true;
    G.guard[i].trap = 0;
}

/* Every level is well formed and finishable without digging: from the
 * player start, the movement rules (walk, ladders, ropes, falling, the
 * escape ladder once active) reach every gold bar, the top of the escape
 * ladder, and every guard spawn. */
static void test_levels(void){
    for (int level = 1; level <= FW_LODE_LEVELS; ++level) {
        int players = 0, guards = 0, gold = 0, exits = 0, sx = -1, sy = -1;
        static uint8_t seen[FW_LODE_ROWS][FW_LODE_COLS];
        int qx[FW_LODE_ROWS * FW_LODE_COLS], qy[FW_LODE_ROWS * FW_LODE_COLS], head = 0, tail = 0;
        for (int y = 0; y < FW_LODE_ROWS; ++y)
            for (int x = 0; x < FW_LODE_COLS; ++x) {
                char c = fw_lode_level_tile(level, x, y);
                CHECK(strchr("#=H-$PGX.", c) != NULL);
                if (c == 'P') { ++players; sx = x; sy = y; }
                if (c == 'G') ++guards;
                if (c == '$') ++gold;
                if (c == 'X') ++exits;
            }
        CHECK(players == 1 && guards >= 2 && guards <= FW_LODE_GUARDS && gold >= 8 && exits >= 1);
        memset(seen, 0, sizeof seen);
        seen[sy][sx] = 1;
        qx[tail] = sx; qy[tail++] = sy;
        while (head < tail) {
            int x = qx[head], y = qy[head++];
            char c = fw_lode_level_tile(level, x, y);
            char below = fw_lode_level_tile(level, x, y + 1);
            int sup = c == 'H' || c == 'X' || c == '-' || below == '#' || below == '=' ||
                      below == 'H' || below == 'X';
            static const int D[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
            for (int i = 0; i < 4; ++i) {
                int nx = x + D[i][0], ny = y + D[i][1];
                char t, above;
                if (nx < 0 || nx >= FW_LODE_COLS || ny < 0 || ny >= FW_LODE_ROWS) continue;
                t = fw_lode_level_tile(level, nx, ny);
                if (t == '#' || t == '=' || seen[ny][nx]) continue;
                if (!sup && i != 3) continue;                    /* falling */
                if (sup && i == 2) {                             /* climb */
                    above = fw_lode_level_tile(level, x, y - 1);
                    if (!(c == 'H' || c == 'X' || above == 'H' || above == 'X')) continue;
                }
                if (sup && i == 3 && !(c == 'H' || c == 'X' || c == '-' ||
                                       t == 'H' || t == 'X'))
                    continue;                                    /* descend / drop */
                seen[ny][nx] = 1;
                qx[tail] = nx; qy[tail++] = ny;
            }
        }
        for (int y = 0; y < FW_LODE_ROWS; ++y)
            for (int x = 0; x < FW_LODE_COLS; ++x) {
                char c = fw_lode_level_tile(level, x, y);
                if (c == '$' || c == 'G') CHECK(seen[y][x]);
                if (c == 'X' && y == 0) CHECK(seen[y][x]);
            }
    }
    CHECK(fw_lode_level_tile(0, 0, 0) == '=' && fw_lode_level_tile(9, 0, 0) == '=');
    CHECK(fw_lode_level_tile(1, -1, 0) == '=' && fw_lode_level_tile(1, 0, 99) == '=');
}

static void test_walk_fall_gold(void){
    start(7);
    freeze_guards();
    CHECK(G.player.x == 2 && G.player.y == 12 && G.lives == FW_LODE_LIVES);
    CHECK(G.gold_left == G.gold_total && G.gold_left == 8);
    ticks_held(FW_HELD_RIGHT, 5);
    CHECK(G.player.x == 3 && G.player.y == 12);
    ticks_held(FW_HELD_LEFT, 20);
    CHECK(G.player.x == 0);                       /* the wall stops him */
    place(5, 12);
    ticks_held(FW_HELD_RIGHT, 5);                 /* onto the gold at (6,12) */
    CHECK(G.score == 100 && G.gold_left == 7 && fw_lode_tile(&G, 6, 12) == '.');
    place(1, 9);                                  /* platform edge: falls */
    ticks_held(FW_HELD_LEFT, 5);
    CHECK(G.player.x == 0 && G.player.y == 9);
    ticks_held(0, 10);
    CHECK(G.player.y == 12);                      /* landed on the floor */
}

static void test_ladder_and_rope(void){
    start(7);
    freeze_guards();
    place(3, 12);                                 /* ladder column x=3 */
    ticks_held(FW_HELD_UP, 15);
    CHECK(G.player.x == 3 && G.player.y == 9);
    ticks_held(FW_HELD_UP, 10);
    CHECK(G.player.y == 8);                       /* top of the ladder, no further */
    ticks_held(0, 10);
    CHECK(G.player.y == 8);                       /* standing on the ladder top */
    ticks_held(FW_HELD_DOWN, 5);
    CHECK(G.player.y == 9);
    place(13, 9);                                 /* rope (14..17, 9) over the gap */
    ticks_held(FW_HELD_RIGHT, 25);
    CHECK(G.player.x == 18 && G.player.y == 9);   /* across to the far platform */
    place(16, 9);
    ticks_held(0, 10);
    CHECK(G.player.y == 9);                       /* hanging */
    ticks_held(FW_HELD_DOWN, 15);
    CHECK(G.player.y == 12);                      /* dropped to the floor */
}

static void test_digging(void){
    start(7);
    freeze_guards();
    place(5, 12);
    tick_held(FW_HELD_BLOCK);                     /* dig right: solid floor below */
    CHECK(fw_lode_tile(&G, 6, 13) == '=');
    place(5, 9);
    tick_held(0);
    tick_held(FW_HELD_BLOCK);                     /* dig right into the brick floor */
    CHECK(fw_lode_tile(&G, 6, 10) == ' ');
    place(8, 9);
    tick_held(0);
    G.dig_cd = 0;
    tick_held(FW_HELD_ATTACK);                    /* dig left */
    CHECK(fw_lode_tile(&G, 7, 10) == ' ');
    place(7, 9);
    tick_held(0);
    G.dig_cd = 0;
    tick_held(FW_HELD_BLOCK);                     /* gold above the brick: no dig */
    CHECK(fw_lode_tile(&G, 8, 10) == '#');
    /* holes refill */
    for (int i = 0; i < FW_LODE_HOLES; ++i)
        if (G.hole[i].timer > 0) G.hole[i].timer = 3;
    place(2, 12);
    ticks_held(0, 3);
    CHECK(fw_lode_tile(&G, 6, 10) == '#' && fw_lode_tile(&G, 7, 10) == '#');
    /* a hole refilling on the player costs a life */
    place(5, 9);
    G.dig_cd = 0;
    tick_held(0);
    tick_held(FW_HELD_BLOCK);
    CHECK(fw_lode_tile(&G, 6, 10) == ' ');
    place(6, 10);
    for (int i = 0; i < FW_LODE_HOLES; ++i)
        if (G.hole[i].timer > 0) G.hole[i].timer = 1;
    tick_held(0);
    CHECK(G.lives == FW_LODE_LIVES - 1 && G.phase == FW_GAME_READY && G.level == 1);
}

static void test_guard_trap_and_climb_out(void){
    int i;
    start(7);
    freeze_guards();
    place(5, 9);
    tick_held(FW_HELD_BLOCK);                     /* hole at (6,10) */
    CHECK(fw_lode_tile(&G, 6, 10) == ' ');
    place(2, 9);                                  /* lure him left, across the hole */
    place_guard(0, 8, 9);
    for (i = 0; i < 300 && !(G.guard[0].a.x == 6 && G.guard[0].a.y == 10); ++i)
        tick_held(0);
    CHECK(G.guard[0].a.x == 6 && G.guard[0].a.y == 10);   /* fell in */
    place(6, 9);                                  /* stand on his head */
    ticks_held(0, 20);
    CHECK(G.player.y == 9 && G.phase == FW_GAME_PLAYING);
    place(28, 9);                                 /* get out of his way */
    for (i = 0; i < 300 && G.guard[0].a.y == 10; ++i) tick_held(0);
    CHECK(G.guard[0].a.y == 9);                   /* climbed out */
    CHECK(G.lives == FW_LODE_LIVES);
}

static void test_guard_refill_death_and_respawn(void){
    uint32_t score;
    start(7);
    freeze_guards();
    place(5, 9);
    tick_held(FW_HELD_BLOCK);
    place(2, 12);
    place_guard(0, 6, 10);                        /* in the hole */
    for (int i = 0; i < FW_LODE_HOLES; ++i)
        if (G.hole[i].timer > 0) G.hole[i].timer = 2;
    score = G.score;
    ticks_held(0, 2);
    CHECK(!G.guard[0].alive && G.score == score + 75 && G.guard[0].respawn > 0);
    G.guard[0].respawn = 1;
    tick_held(0);
    CHECK(G.guard[0].alive && G.guard[0].a.y == 0);       /* back at the top */
}

static void test_guard_chase(void){
    start(7);
    freeze_guards();
    place(2, 12);
    place_guard(0, 10, 12);
    ticks_held(0, 24);
    CHECK(G.guard[0].a.x < 10 && G.guard[0].a.y == 12);   /* closing in */
    place(3, 9);                                  /* up the ladder from him */
    place_guard(0, 3, 12);
    ticks_held(0, 16);
    CHECK(G.guard[0].a.y < 12);                   /* he climbs after the player */
}

static void test_caught_game_over_restart(void){
    start(7);
    freeze_guards();
    place(2, 12);
    place_guard(0, 3, 12);
    ticks_held(FW_HELD_RIGHT, 5);                 /* run into him */
    CHECK(G.lives == FW_LODE_LIVES - 1 && G.phase == FW_GAME_READY);
    tick_action();
    freeze_guards();
    G.lives = 1;
    place(2, 12);
    place_guard(0, 3, 12);
    ticks_held(FW_HELD_RIGHT, 5);
    CHECK(G.phase == FW_GAME_OVER && !G.won && G.lives == 0);
    tick_action();                                /* restart */
    CHECK(G.phase == FW_GAME_PLAYING && G.level == 1 && G.lives == FW_LODE_LIVES &&
          G.score == 0);
}

static void test_exit_ladder_and_levels(void){
    start(7);
    freeze_guards();
    place(11, 3);                                 /* foot of the escape ladder */
    ticks_held(FW_HELD_UP, 20);
    CHECK(G.player.y == 3);                       /* hidden while gold remains */
    G.gold_left = 1;
    place(5, 12);
    ticks_held(FW_HELD_RIGHT, 5);                 /* last gold bar */
    CHECK(G.gold_left == 0);
    place(11, 3);
    ticks_held(FW_HELD_UP, 15);                   /* climb out of the top */
    CHECK(G.level == 2 && G.phase == FW_GAME_READY);
    CHECK(G.score == 100 + 500 && G.lives == FW_LODE_LIVES + 1);
    /* clearing the last level wins */
    start(7);
    freeze_guards();
    G.level = FW_LODE_LEVELS;
    G.gold_left = 0;
    place(11, 1);
    ticks_held(FW_HELD_UP, 5);
    CHECK(G.phase == FW_GAME_OVER && G.won);
}

static void test_determinism_and_soak(void){
    FwLode other;
    uint32_t rng = 12345;
    start(99);
    fw_lode_init(&other, 128, 64, 99);
    {
        FwGameInput in;
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].action = true;
        fw_lode_tick(&other, &in);
    }
    for (int i = 0; i < 20000; ++i) {
        FwGameInput in;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].held = (uint8_t)(rng & FW_HELD_ALL);
        in.p[0].action = G.phase != FW_GAME_PLAYING;
        fw_lode_tick(&G, &in);
        fw_lode_tick(&other, &in);
        CHECK(G.player.x >= 0 && G.player.x < FW_LODE_COLS);
        CHECK(G.player.y >= 0 && G.player.y < FW_LODE_ROWS);
        CHECK(fw_lode_tile(&G, G.player.x, G.player.y) != '#' &&
              fw_lode_tile(&G, G.player.x, G.player.y) != '=');
        CHECK(G.gold_left >= 0 && G.lives >= 0 && G.lives <= 9);
        for (int j = 0; j < G.guard_count; ++j)
            if (G.guard[j].alive)
                CHECK(G.guard[j].a.x >= 0 && G.guard[j].a.x < FW_LODE_COLS &&
                      G.guard[j].a.y >= 0 && G.guard[j].a.y < FW_LODE_ROWS);
    }
    CHECK(G.score == other.score && G.level == other.level && G.lives == other.lives);
    CHECK(G.player.x == other.player.x && G.player.y == other.player.y);
    printf("sizeof(FwLode)=%zu sizeof(FwArcade)=%zu\n", sizeof(FwLode), sizeof(FwArcade));
}

static uint8_t fb[64][128][3];
static void fb_pixel(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    fb[y][x][0] = c.r; fb[y][x][1] = c.g; fb[y][x][2] = c.b;
}
static int fb_count(int r, int g, int b){
    int n = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            n += fb[y][x][0] == r && fb[y][x][1] == g && fb[y][x][2] == b;
    return n;
}
static void test_draw(void){
    FwSurface s = {NULL, 128, 64, fb_pixel, NULL};
    int lit = 0;
    start(7);
    memset(fb, 0, sizeof fb);
    fw_lode_draw(&G, &s);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x) lit += fb[y][x][0] || fb[y][x][1] || fb[y][x][2];
    CHECK(lit > 800);                             /* floors, ladders, HUD */
    CHECK(fb_count(255, 205, 40) > 0);            /* gold */
    CHECK(fb_count(60, 230, 110) > 0);            /* the player */
    CHECK(fb_count(240, 60, 60) > 0);             /* a guard (and lives) */
    G.gold_left = 0;
    memset(fb, 0, sizeof fb);
    fw_lode_draw(&G, &s);
    CHECK(fb_count(80, 255, 120) + fb_count(64, 200, 220) > 20);  /* escape ladder lit */
}

static void test_arcade_wiring(void){
    FwArcade a;
    char st[224];
    fw_arcade_init(&a, 128, 64, 42);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(!fw_arcade_message(&a, 0, "G z", 3, 0));
    CHECK(fw_arcade_message(&a, 0, "G l", 3, 0));
    CHECK(a.game == FW_ARCADE_LODE && fw_arcade_active(&a));
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"lode\"") != NULL);
    CHECK(strstr(st, "\"lives\":3") != NULL && strstr(st, "\"level\":1") != NULL);
    CHECK(strstr(st, "\"gold\":8") != NULL && strstr(st, "\"won\":false") != NULL);
    CHECK(fw_arcade_message(&a, 0, "B 18", 4, 10));       /* right + dig left */
    CHECK(a.player[0].held == 18);
    CHECK(!fw_arcade_message(&a, 0, "B 64", 4, 10));
    CHECK(a.player[0].held == 18);
    CHECK(fw_arcade_message(&a, 0, "A", 1, 20));          /* start */
    CHECK(fw_arcade_message(&a, 0, "B 2", 3, 20));        /* hold right */
    for (uint32_t now = 20; now <= 20 + 30 * FW_GAME_TICK_MS; now += FW_GAME_TICK_MS)
        fw_arcade_advance(&a, now);
    CHECK(a.lode.phase == FW_GAME_PLAYING && a.lode.player.x > 2);
    CHECK(fw_arcade_message(&a, 0, "X", 1, 1000));
    CHECK(!fw_arcade_active(&a));
}

int main(void){
    test_levels();
    test_walk_fall_gold();
    test_ladder_and_rope();
    test_digging();
    test_guard_trap_and_climb_out();
    test_guard_refill_death_and_respawn();
    test_guard_chase();
    test_caught_game_over_restart();
    test_exit_ladder_and_levels();
    test_determinism_and_soak();
    test_draw();
    test_arcade_wiring();
    printf("test_lode: %d checks OK\n", checks);
    return 0;
}
