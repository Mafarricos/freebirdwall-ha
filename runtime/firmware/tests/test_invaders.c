/* Desktop tests for Space Invaders (fw_invaders) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)
#define CHECK_STR(a, b) do { const char *a_ = (a), *b_ = (b); \
    if (strcmp(a_, b_)) { fprintf(stderr, "FAIL %s:%d: '%s' != '%s'\n", __FILE__, __LINE__, a_, b_); exit(1); } ++checks; } while (0)

static FwInvaders G;

static void tick_in(FwGamePlayer p){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0] = p;
    in.p[1].target = FW_GAME_NO_TARGET;
    fw_invaders_tick(&G, &in);
}
static FwGamePlayer idle(void){
    FwGamePlayer p;
    memset(&p, 0, sizeof p);
    p.target = FW_GAME_NO_TARGET;
    return p;
}
static void tick_held(uint8_t held){ FwGamePlayer p = idle(); p.held = held; tick_in(p); }
static void ticks_held(uint8_t held, int n){ while (n-- > 0) tick_held(held); }

/* fresh game, straight into play (fire starts it) */
static void start(uint32_t seed){
    fw_invaders_init(&G, 128, 64, seed);
    tick_held(FW_HELD_ATTACK);
    CHECK(G.phase == FW_GAME_PLAYING);
    tick_held(0);                        /* let the starting press go */
}

static int shield_pixels(void){
    int n = 0;
    for (int i = 0; i < FW_INVADERS_SHIELDS; ++i)
        for (int r = 0; r < 6; ++r)
            for (int c = 0; c < 12; ++c) n += (G.shields[i][r] >> c) & 1;
    return n;
}

static void test_setup_and_march(void){
    int x0, y0;
    fw_invaders_init(&G, 128, 64, 7);
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.score == 0);
    CHECK(G.alive_count == 55);
    for (int r = 0; r < FW_INVADERS_ROWS; ++r) CHECK(G.alive[r] == 0x7FF);
    CHECK(fw_invaders_invader_x(&G, 0) == 10 && fw_invaders_invader_x(&G, 10) == 110);
    CHECK(fw_invaders_invader_y(&G, 0) == 11 && fw_invaders_invader_y(&G, 4) == 35);
    CHECK(fw_invaders_shield_x(&G, 0) == 14 && fw_invaders_shield_x(&G, 3) == 102);
    CHECK(shield_pixels() > 150);
    /* the march quickens as the formation thins and as levels rise */
    CHECK(fw_invaders_step_ticks(55, 1) == 25);
    CHECK(fw_invaders_step_ticks(27, 1) < fw_invaders_step_ticks(55, 1));
    CHECK(fw_invaders_step_ticks(1, 1) == 3);
    CHECK(fw_invaders_step_ticks(55, 3) < fw_invaders_step_ticks(55, 1));

    start(7);
    x0 = G.form_x; y0 = G.form_y;
    ticks_held(0, fw_invaders_step_ticks(55, 1));
    CHECK(G.form_x == x0 + 2 && G.form_y == y0 && G.frame == 1);   /* one step right, legs swapped */
    /* at the right edge it drops and reverses instead of leaving the panel */
    G.form_x = 19; G.step_timer = 1;
    tick_held(0);
    CHECK(G.form_dir == -1 && G.form_y == y0 + 2 && G.form_x == 19);
    G.form_x = 2; G.step_timer = 1;
    tick_held(0);
    CHECK(G.form_dir == 1 && G.form_y == y0 + 4 && G.form_x == 2);
    /* a thinned formation steps sooner */
    G.alive_count = 5; G.step_timer = fw_invaders_step_ticks(5, 1);
    x0 = G.form_x;
    ticks_held(0, fw_invaders_step_ticks(5, 1));
    CHECK(G.form_x == x0 + 2);
}

static void test_cannon_and_fire(void){
    FwGamePlayer p;
    int32_t x0;
    start(3);
    x0 = G.cannon_x;
    ticks_held(FW_HELD_LEFT, 10);
    CHECK(G.cannon_x == x0 - 10 * 7 * 256 / 4);
    ticks_held(FW_HELD_RIGHT, 10);
    CHECK(G.cannon_x == x0);
    ticks_held(FW_HELD_LEFT, 500);
    CHECK(G.cannon_x == 0);                                   /* clamped */
    p = idle(); p.target = 127;                               /* drag steers too */
    for (int i = 0; i < 60; ++i) tick_in(p);
    CHECK(G.cannon_x == (128 - 11) * 256);
    p = idle(); p.dir = -1;                                   /* and a held direction */
    tick_in(p);
    CHECK(G.cannon_x == (128 - 11) * 256 - 7 * 256 / 4);

    /* one shot at a time, from the cannon's muzzle, held fire refires */
    start(3);
    G.cannon_x = 60 * 256;
    tick_held(FW_HELD_ATTACK);
    CHECK(G.shot_active && G.shot_x == 65 * 256 && G.shot_y < 57 * 256);
    {
        int32_t y = G.shot_y;
        tick_held(FW_HELD_ATTACK);
        CHECK(G.shot_y < y);                                  /* the same shot, rising */
    }
    G.shot_active = false;
    ticks_held(FW_HELD_ATTACK, 6);                            /* cooldown, then it fires again */
    CHECK(G.shot_active);
}

static void test_kills_and_score(void){
    start(5);
    /* park a shot just under the bottom-left invader: 10 points */
    G.shot_active = true;
    G.shot_x = (fw_invaders_invader_x(&G, 0) + 3) * 256;
    G.shot_y = (fw_invaders_invader_y(&G, 4) + 6) * 256;
    tick_held(0);
    CHECK(!G.shot_active && G.alive_count == 54 && G.score == 10);
    CHECK(!(G.alive[4] & 1) && G.boom_timer > 0);
    /* the top row is worth 30 */
    G.shot_active = true;
    G.shot_x = (fw_invaders_invader_x(&G, 5) + 3) * 256;
    G.shot_y = (fw_invaders_invader_y(&G, 0) + 6) * 256;
    tick_held(0);
    CHECK(G.score == 40 && G.alive_count == 53);
    /* a shot through a gap flies on to the HUD and dies there */
    G.shot_active = true;
    G.shot_x = 5 * 256; G.shot_y = 20 * 256;                  /* left of the formation */
    ticks_held(0, 20);
    CHECK(!G.shot_active && G.score == 40);
    /* the extra cannon at 1500 */
    G.score = 1490; G.next_extra = 1500;
    G.shot_active = true;
    G.shot_x = (fw_invaders_invader_x(&G, 1) + 3) * 256;
    G.shot_y = (fw_invaders_invader_y(&G, 4) + 6) * 256;
    tick_held(0);
    CHECK(G.score == 1500 && G.lives == 4 && G.next_extra == 3000);
}

static void test_shields(void){
    int before;
    start(9);
    before = shield_pixels();
    /* the cannon's shot bites its own shield from below */
    G.shot_active = true;
    G.shot_x = (fw_invaders_shield_x(&G, 1) + 6) * 256;
    G.shot_y = (FW_INVADERS_SHIELD_Y + 8) * 256;
    ticks_held(0, 4);
    CHECK(!G.shot_active && shield_pixels() < before - 4);
    /* an enemy shot bites from above */
    before = shield_pixels();
    G.eshot[0].active = true;
    G.eshot[0].x = (fw_invaders_shield_x(&G, 2) + 6) * 256;
    G.eshot[0].y = (FW_INVADERS_SHIELD_Y - 3) * 256;
    ticks_held(0, 6);
    CHECK(!G.eshot[0].active && shield_pixels() < before - 4);
    /* invaders marching into a shield eat what they touch */
    before = shield_pixels();
    G.form_y = FW_INVADERS_SHIELD_Y - 20;                     /* bottom row inside the shields */
    G.step_timer = 1;
    tick_held(0);
    CHECK(shield_pixels() < before);
}

static void test_enemy_fire_and_death(void){
    int on = 0;
    start(11);
    G.fire_timer = 1;
    tick_held(0);
    for (int i = 0; i < 4; ++i) on += G.eshot[i].active;
    CHECK(on == 1);
    CHECK(G.eshot[0].y > fw_invaders_invader_y(&G, 4) * 256);
    /* a shot on the cannon costs a life and pauses for the explosion */
    G.eshot[0].active = true;
    G.eshot[0].x = G.cannon_x + 5 * 256;
    G.eshot[0].y = (FW_INVADERS_CANNON_Y - 2) * 256;
    ticks_held(0, 4);
    CHECK(G.lives == 2 && G.phase == FW_GAME_READY && G.cannon_boom);
    CHECK(!G.shot_active && !G.eshot[0].active);              /* the sky is cleared */
    ticks_held(0, 75);
    CHECK(G.phase == FW_GAME_PLAYING && !G.cannon_boom);      /* back in, by itself */
    /* the last life ends the game; fire restarts it fresh */
    G.lives = 1;
    G.eshot[0].active = true;
    G.eshot[0].x = G.cannon_x + 5 * 256;
    G.eshot[0].y = (FW_INVADERS_CANNON_Y - 2) * 256;
    ticks_held(0, 4);
    CHECK(G.lives == 0 && G.phase == FW_GAME_OVER);
    tick_held(FW_HELD_ATTACK);
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.alive_count == 55);
}

static void test_mystery_and_levels(void){
    uint32_t score0;
    start(13);
    G.mystery_timer = 1;
    tick_held(0);
    CHECK(G.mystery_active);
    {
        int32_t x = G.mystery_x;
        ticks_held(0, 10);
        CHECK(G.mystery_x != x);                              /* crossing the top */
    }
    /* shooting it pays a bonus */
    G.mystery_dir = 1;
    G.mystery_x = 60 * 256;
    score0 = G.score;
    G.shot_active = true;
    G.shot_x = 65 * 256;
    G.shot_y = 11 * 256;
    tick_held(0);
    CHECK(!G.mystery_active && G.score >= score0 + 50 && G.score <= score0 + 300);
    /* clearing the wave builds the next: lower, shields rebuilt, score kept */
    for (int r = 0; r < FW_INVADERS_ROWS; ++r) G.alive[r] = 0;
    G.alive[0] = 1;
    G.alive_count = 1;
    G.shields[0][0] = 0;
    score0 = G.score;
    G.shot_active = true;
    G.shot_x = (fw_invaders_invader_x(&G, 0) + 3) * 256;
    G.shot_y = (fw_invaders_invader_y(&G, 0) + 6) * 256;
    tick_held(0);
    CHECK(G.level == 2 && G.alive_count == 55 && G.phase == FW_GAME_READY);
    CHECK(G.score > score0 && G.shields[0][0] != 0);
    CHECK(fw_invaders_invader_y(&G, 0) == 13);                /* starts 2 px lower */
    /* the formation landing on the cannon is game over, lives or not */
    tick_held(FW_HELD_ATTACK);
    CHECK(G.phase == FW_GAME_PLAYING);
    G.form_y = FW_INVADERS_CANNON_Y - 24;                     /* bottom row at the cannon */
    G.step_timer = 1;
    tick_held(0);
    CHECK(G.phase == FW_GAME_OVER && G.lives == 3);
}

/* ------------------------------------------------------------ drawing */

static FwRgb panel[64][128];
static void fb_pixel(void *ctx, int x, int y, FwRgb c){ (void)ctx; panel[y][x] = c; }
static int lit(void){
    int n = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x) n += panel[y][x].r || panel[y][x].g || panel[y][x].b;
    return n;
}

static void test_draw(void){
    FwSurface s = {NULL, 128, 64, fb_pixel, NULL};
    start(17);
    memset(panel, 0, sizeof panel);
    fw_invaders_draw(&G, &s);
    CHECK(lit() > 800);                                       /* formation, shields, cannon, HUD */
    CHECK(panel[FW_INVADERS_CANNON_Y + 4][64].g > 150);       /* the cannon, green */
    CHECK(panel[FW_INVADERS_SHIELD_Y + 2][fw_invaders_shield_x(&G, 0) + 6].g > 150);
    CHECK(panel[11][13].r > 200);                             /* top-row invader, pink */
    G.phase = FW_GAME_OVER;
    memset(panel, 0, sizeof panel);
    fw_invaders_draw(&G, &s);
    CHECK(lit() > 500);                                       /* banner over the field */
}

/* ------------------------------------------------------------ soak */

static uint32_t rng_state = 12345;
static uint32_t rnd(void){ rng_state = rng_state * 1664525u + 1013904223u; return rng_state >> 16; }

static void test_soak(void){
    /* random play: invariants hold, and the same seed replays identically */
    static FwInvaders other;
    int games = 0;
    start(99);
    for (int t = 0; t < 200000; ++t) {
        FwGamePlayer p = idle();
        int bits = 0;
        p.held = (uint8_t)(rnd() & (FW_HELD_LEFT | FW_HELD_RIGHT | FW_HELD_ATTACK));
        if (G.phase == FW_GAME_OVER) { p.held = FW_HELD_ATTACK; ++games; }
        tick_in(p);
        for (int r = 0; r < FW_INVADERS_ROWS; ++r)
            for (int c = 0; c < FW_INVADERS_COLS; ++c) bits += (G.alive[r] >> c) & 1;
        CHECK(bits == G.alive_count);
        CHECK(G.cannon_x >= 0 && G.cannon_x <= (128 - 11) * 256);
        CHECK(G.lives >= 0 && G.lives <= 6 && G.level >= 1);
        for (int r = 0; r < FW_INVADERS_ROWS; ++r)
            for (int c = 0; c < FW_INVADERS_COLS; ++c)
                if (G.alive[r] & (1u << c)) {
                    int ix = fw_invaders_invader_x(&G, c);
                    CHECK(ix >= 0 && ix + 7 <= 128);
                }
        if (G.shot_active) CHECK(G.shot_y >= 0 && G.shot_y < 64 * 256);
        for (int i = 0; i < 4; ++i)
            if (G.eshot[i].active) CHECK(G.eshot[i].y >= 0 && G.eshot[i].y < 64 * 256);
    }
    CHECK(games > 0);                                         /* random play does end games */
    /* determinism: two games, one seed, one input stream, same bytes */
    fw_invaders_init(&G, 128, 64, 4242);
    fw_invaders_init(&other, 128, 64, 4242);
    rng_state = 777;
    for (int t = 0; t < 20000; ++t) {
        FwGameInput in;
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].held = (uint8_t)(rnd() & (FW_HELD_LEFT | FW_HELD_RIGHT | FW_HELD_ATTACK));
        fw_invaders_tick(&G, &in);
        fw_invaders_tick(&other, &in);
    }
    CHECK(memcmp(&G, &other, sizeof G) == 0);
    printf("invaders struct: %u bytes\n", (unsigned)sizeof(FwInvaders));
}

/* ------------------------------------------------------------ arcade */

static void test_arcade_wiring(void){
    static FwArcade A;
    char st[160];
    fw_arcade_init(&A, 128, 64, 5);
    CHECK(fw_arcade_join(&A, 0) == 0);
    CHECK(fw_arcade_message(&A, 0, "G i", 3, 0) && A.game == FW_ARCADE_INVADERS);
    fw_arcade_status(&A, 0, st, sizeof st);
    CHECK_STR(st, "{\"game\":\"invaders\",\"phase\":\"ready\",\"you\":0,\"players\":1,"
                  "\"score\":0,\"lives\":3,\"level\":1}");
    /* big held buttons: right + fire in one mask */
    CHECK(fw_arcade_message(&A, 0, "B 18", 4, 0));
    for (uint32_t t = 0; t <= 400; t += 20) fw_arcade_advance(&A, t);
    CHECK(A.invaders.phase == FW_GAME_PLAYING);
    CHECK(A.invaders.cannon_x > 58 * 256);                    /* moved right */
    CHECK(A.invaders.shot_active || A.invaders.score > 0);    /* and fired */
    fw_arcade_status(&A, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"invaders\"") != NULL);
    CHECK(fw_arcade_message(&A, 0, "X", 1, 500) && !fw_arcade_active(&A));
}

int main(void){
    test_setup_and_march();
    test_cannon_and_fire();
    test_kills_and_score();
    test_shields();
    test_enemy_fire_and_death();
    test_mystery_and_levels();
    test_draw();
    test_soak();
    test_arcade_wiring();
    printf("PASS: %d invaders checks\n", checks);
    return 0;
}
