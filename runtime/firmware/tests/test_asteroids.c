/* Desktop tests for Asteroids (fw_asteroids) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwAsteroids G;

static void tick_held(uint8_t held){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].held = held;
    fw_asteroids_tick(&G, &in);
}
static void ticks_held(uint8_t held, int n){ while (n-- > 0) tick_held(held); }
static void tick_action(void){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].action = true;
    fw_asteroids_tick(&G, &in);
}

/* fresh game, past READY, ship in the centre facing up */
static void start(uint32_t seed){
    fw_asteroids_init(&G, 128, 64, seed);
    tick_held(FW_HELD_ATTACK);           /* fire starts at once */
    tick_held(0);
    CHECK(G.phase == FW_GAME_PLAYING && G.ship_alive);
    G.ufo_timer = 100000;                /* no saucer unless a test asks for one */
}

/* one stationary small rock parked in a corner, so the level never clears */
static void park_rock(void){
    memset(G.rocks, 0, sizeof G.rocks);
    G.rocks[0].x = 4 * 256;
    G.rocks[0].y = 60 * 256;
    G.rocks[0].size = FW_ROCK_SMALL;
    G.rocks_left = 1;
}

static int count_size(int size){
    int n = 0;
    for (int i = 0; i < FW_ASTEROIDS_MAX_ROCKS; ++i) n += G.rocks[i].size == size;
    return n;
}

static void place_rock(int index, int size, int x_px, int y_px){
    memset(&G.rocks[index], 0, sizeof G.rocks[index]);
    G.rocks[index].x = x_px * 256;
    G.rocks[index].y = y_px * 256;
    G.rocks[index].size = (uint8_t)size;
}

static int active_shots(void){
    int n = 0;
    for (int i = 0; i < FW_ASTEROIDS_MAX_SHOTS; ++i) n += G.shots[i].ttl > 0;
    return n;
}

static void test_init(void){
    fw_asteroids_init(&G, 128, 64, 7);
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.score == 0);
    CHECK(G.rocks_left == 4 && count_size(FW_ROCK_LARGE) == 4);
    CHECK(G.ship_alive && G.ship_x == 64 * 256 && G.angle == 0);
    CHECK(fw_asteroids_rock_radius(FW_ROCK_LARGE) > fw_asteroids_rock_radius(FW_ROCK_MEDIUM));
    CHECK(fw_asteroids_rock_radius(FW_ROCK_MEDIUM) > fw_asteroids_rock_radius(FW_ROCK_SMALL));
    /* rocks spawn away from the ship */
    for (int seed = 1; seed < 40; ++seed) {
        fw_asteroids_init(&G, 128, 64, (uint32_t)seed);
        for (int i = 0; i < FW_ASTEROIDS_MAX_ROCKS; ++i) {
            int dx, dy;
            if (!G.rocks[i].size) continue;
            dx = abs((int)(G.rocks[i].x / 256) - 64);
            dy = abs((int)(G.rocks[i].y / 256) - 36);
            if (dx > 64) dx = 128 - dx;
            CHECK(dx * dx + dy * dy > 28 * 28);
        }
    }
    ticks_held(0, 70);                   /* READY runs out on its own */
    CHECK(G.phase == FW_GAME_PLAYING);
}

static void test_rotate_thrust_wrap(void){
    int y0;
    start(7);
    park_rock();
    G.invuln = 100000;
    ticks_held(FW_HELD_RIGHT, 10);
    CHECK(G.angle == 30);                /* 3 steps a tick, clockwise */
    ticks_held(FW_HELD_LEFT, 20);
    CHECK(G.angle == (uint8_t)(30 - 60));
    G.angle = 0;
    G.ship_vx = G.ship_vy = 0;
    y0 = G.ship_y;
    ticks_held(FW_HELD_UP, 20);
    CHECK(G.thrusting && G.ship_vy < 0 && G.ship_y < y0);
    tick_held(0);
    CHECK(!G.thrusting);
    ticks_held(FW_HELD_UP, 300);         /* speed is capped */
    CHECK(G.ship_vx * G.ship_vx + G.ship_vy * G.ship_vy <= 620 * 620);
    /* the field wraps */
    G.ship_x = 256;
    G.ship_vx = -300;
    G.ship_vy = 0;
    tick_held(0);
    CHECK(G.ship_x > 100 * 256);
    G.ship_y = 9 * 256;
    G.ship_vy = -300;
    G.ship_vx = 0;
    tick_held(0);
    CHECK(G.ship_y > 50 * 256);          /* out of the top, in at the bottom */
}

static void test_fire_and_split(void){
    start(7);
    park_rock();
    place_rock(1, FW_ROCK_LARGE, 64, 15);   /* dead ahead, above the ship */
    G.rocks_left = 2;
    G.invuln = 100000;
    tick_held(FW_HELD_ATTACK);
    CHECK(active_shots() == 1 && G.fire_cd > 0);
    ticks_held(0, 20);
    CHECK(G.score == 20);                /* large rock: 20 */
    CHECK(count_size(FW_ROCK_MEDIUM) == 2 && count_size(FW_ROCK_LARGE) == 0);
    CHECK(active_shots() == 0);          /* the shot was spent */
    /* a medium splits into two small, for 50 */
    for (int i = 0; i < FW_ASTEROIDS_MAX_ROCKS; ++i)
        if (G.rocks[i].size == FW_ROCK_MEDIUM) { place_rock(i, FW_ROCK_MEDIUM, 64, 15); break; }
    tick_held(FW_HELD_ATTACK);
    ticks_held(0, 20);
    CHECK(G.score == 70);
    CHECK(count_size(FW_ROCK_SMALL) == 3);   /* two new small plus the parked one */
    /* holding fire: at most FW_ASTEROIDS_MAX_SHOTS alive, shots expire */
    park_rock();
    for (int i = 0; i < 200; ++i) {
        tick_held(FW_HELD_ATTACK);
        CHECK(active_shots() <= FW_ASTEROIDS_MAX_SHOTS);
    }
    ticks_held(0, 60);
    CHECK(active_shots() == 0);
}

static void test_ship_death_respawn_game_over(void){
    start(7);
    park_rock();
    G.invuln = 0;
    place_rock(1, FW_ROCK_SMALL, 64, 36);    /* on top of the ship */
    G.rocks_left = 2;
    tick_held(0);
    CHECK(!G.ship_alive && G.lives == 2 && G.phase == FW_GAME_PLAYING);
    CHECK(count_size(FW_ROCK_SMALL) == 1);   /* the rock that hit us is gone too */
    park_rock();
    G.respawn = 1;
    tick_held(0);
    CHECK(G.ship_alive && G.ship_x == 64 * 256 && G.invuln > 0);
    /* last ship */
    G.lives = 1;
    G.invuln = 0;
    place_rock(1, FW_ROCK_SMALL, 64, 36);
    G.rocks_left = 2;
    tick_held(0);
    CHECK(G.phase == FW_GAME_OVER && G.lives == 0);
    tick_action();                            /* Restart */
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.score == 0);
}

static void test_level_clear_and_extra_life(void){
    start(7);
    memset(G.rocks, 0, sizeof G.rocks);
    place_rock(0, FW_ROCK_SMALL, 64, 15);
    G.rocks_left = 1;
    G.score = 9950;                           /* a small rock crosses 10000 */
    G.invuln = 100000;
    tick_held(FW_HELD_ATTACK);
    ticks_held(0, 20);
    CHECK(G.score == 10050 && G.lives == 4);  /* extra ship */
    CHECK(G.level == 2 && G.phase == FW_GAME_READY);
    CHECK(G.rocks_left == 5 && count_size(FW_ROCK_LARGE) == 5);
}

static void test_hyperspace(void){
    int32_t x, y;
    start(7);
    park_rock();
    G.ship_vx = 200;
    tick_held(FW_HELD_BLOCK);
    CHECK(G.ship_vx == 0 && G.ship_vy == 0 && G.hyper_cd > 0 && G.invuln > 0);
    CHECK(G.ship_x >= 6 * 256 && G.ship_x <= 122 * 256);
    CHECK(G.ship_y >= 14 * 256 && G.ship_y <= 58 * 256);
    x = G.ship_x;
    y = G.ship_y;
    tick_held(0);
    tick_held(FW_HELD_BLOCK);                 /* still cooling down: no jump */
    CHECK(G.ship_x == x && G.ship_y == y);
    ticks_held(0, 110);
    G.ship_x = 64 * 256;                     /* back to the middle, then jump again */
    G.ship_y = 36 * 256;
    tick_held(FW_HELD_DOWN);                  /* down is hyperspace too */
    CHECK(G.hyper_cd > 0);
}

static void test_ufo(void){
    start(7);
    park_rock();
    G.invuln = 100000;
    /* it arrives on its timer and crosses */
    G.ufo_timer = 1;
    tick_held(0);
    CHECK(G.ufo_alive);
    /* shooting the big one: 200 */
    G.ufo_small = false;
    G.ufo_x = 64 * 256;
    G.ufo_y = 15 * 256;
    G.ufo_vx = G.ufo_vy = 0;
    G.ufo_fire_cd = 100000;
    G.ufo_timer = 100000;
    tick_held(FW_HELD_ATTACK);
    ticks_held(0, 20);
    CHECK(!G.ufo_alive && G.score == 200);
    /* the small one aims at the ship */
    G.ufo_alive = true;
    G.ufo_small = true;
    G.ufo_x = 24 * 256;
    G.ufo_y = 36 * 256;                       /* level with the ship, to its left */
    G.ufo_vx = G.ufo_vy = 0;
    G.ufo_timer = 100000;
    G.ufo_fire_cd = 1;
    tick_held(0);
    CHECK(G.ufo_shots[0].ttl > 0 && G.ufo_shots[0].vx > 200);
    CHECK(abs(G.ufo_shots[0].vy) < G.ufo_shots[0].vx / 2);
    /* and its shot can kill (invulnerability off, shot placed on the ship) */
    G.invuln = 0;
    memset(G.ufo_shots, 0, sizeof G.ufo_shots);
    G.ufo_shots[0].x = G.ship_x;
    G.ufo_shots[0].y = G.ship_y;
    G.ufo_shots[0].ttl = 10;
    G.ufo_fire_cd = 100000;
    tick_held(0);
    CHECK(!G.ship_alive && G.lives == 2);
    /* a saucer that crosses the whole field leaves */
    start(7);
    park_rock();
    G.ufo_alive = true;
    G.ufo_x = (128 + 9) * 256;
    G.ufo_y = 30 * 256;
    G.ufo_vx = 150;
    G.ufo_vy = 0;
    G.ufo_timer = 100000;
    G.ufo_fire_cd = 100000;
    tick_held(0);
    CHECK(!G.ufo_alive);
}

static FwRgb fb[64][128];
static void fb_pixel(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    CHECK(x >= 0 && x < 128 && y >= 0 && y < 64);
    fb[y][x] = c;
}

static void test_draw(void){
    FwSurface s = {NULL, 128, 64, fb_pixel, NULL};
    int lit = 0, ship_px = 0;
    start(7);
    G.thrusting = true;
    memset(fb, 0, sizeof fb);
    fw_asteroids_draw(&G, &s);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x) {
            lit += (fb[y][x].r | fb[y][x].g | fb[y][x].b) != 0;
            ship_px += fb[y][x].r == 120 && fb[y][x].g == 240 && fb[y][x].b == 255;
        }
    CHECK(lit > 250);                    /* HUD, stars, rocks, ship, reserves */
    CHECK(ship_px > 10);
    G.phase = FW_GAME_OVER;
    G.ship_alive = false;
    memset(fb, 0, sizeof fb);
    fw_asteroids_draw(&G, &s);
    lit = 0;
    for (int y = 28; y < 40; ++y)
        for (int x = 30; x < 100; ++x) lit += (fb[y][x].r | fb[y][x].g | fb[y][x].b) != 0;
    CHECK(lit > 30);                     /* GAME OVER banner */
}

static void test_arcade_wiring(void){
    static FwArcade a;
    char buf[192];
    fw_arcade_init(&a, 128, 64, 99);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(!fw_arcade_message(&a, 0, "G z", 3, 0));
    CHECK(fw_arcade_message(&a, 0, "G a", 3, 0));
    CHECK(a.game == FW_ARCADE_ASTEROIDS);
    fw_arcade_status(&a, 0, buf, sizeof buf);
    CHECK(strstr(buf, "\"game\":\"asteroids\"") != NULL);
    CHECK(strstr(buf, "\"lives\":3") != NULL && strstr(buf, "\"level\":1") != NULL);
    CHECK(fw_arcade_message(&a, 0, "B 20", 4, 10));      /* thrust + fire held */
    CHECK(fw_arcade_advance(&a, 1000));
    CHECK(a.asteroids.phase == FW_GAME_PLAYING);
    CHECK(!fw_arcade_message(&a, 0, "B 64", 4, 1010));   /* mask out of range */
    CHECK(fw_arcade_message(&a, 0, "X", 1, 1020));
    CHECK(!fw_arcade_active(&a));
}

static uint32_t soak_rng = 12345;
static uint32_t soak_rand(void){
    soak_rng ^= soak_rng << 13;
    soak_rng ^= soak_rng >> 17;
    soak_rng ^= soak_rng << 5;
    return soak_rng;
}

static void test_soak_and_determinism(void){
    FwAsteroids first;
    for (int run = 0; run < 2; ++run) {
        uint8_t held = 0;
        soak_rng = 4242;
        fw_asteroids_init(&G, 128, 64, 2026);
        for (int i = 0; i < 200000; ++i) {
            int counted = 0;
            if (i % 7 == 0) held = (uint8_t)(soak_rand() & FW_HELD_ALL);
            if (G.phase == FW_GAME_OVER && i % 97 == 0) tick_action();
            else tick_held(held);
            for (int j = 0; j < FW_ASTEROIDS_MAX_ROCKS; ++j) {
                if (!G.rocks[j].size) continue;
                ++counted;
                CHECK(G.rocks[j].x >= 0 && G.rocks[j].x < 128 * 256);
                CHECK(G.rocks[j].y >= FW_ASTEROIDS_TOP * 256 && G.rocks[j].y < 64 * 256);
            }
            CHECK(counted == G.rocks_left && counted <= FW_ASTEROIDS_MAX_ROCKS);
            CHECK(G.lives >= 0 && G.lives <= 9 && G.level >= 1);
            CHECK(G.ship_x >= 0 && G.ship_x < 128 * 256);
            CHECK(G.ship_y >= FW_ASTEROIDS_TOP * 256 && G.ship_y < 64 * 256);
        }
        if (run == 0) first = G;
        else {
            CHECK(G.score == first.score && G.lives == first.lives && G.level == first.level);
            CHECK(G.ship_x == first.ship_x && G.ship_y == first.ship_y && G.rocks_left == first.rocks_left);
        }
    }
}

int main(void){
    test_init();
    test_rotate_thrust_wrap();
    test_fire_and_split();
    test_ship_death_respawn_game_over();
    test_level_clear_and_extra_life();
    test_hyperspace();
    test_ufo();
    test_draw();
    test_arcade_wiring();
    test_soak_and_determinism();
    printf("%d checks, state %u bytes\n", checks, (unsigned)sizeof(FwAsteroids));
    return 0;
}
