/* Desktop tests for Centipede (fw_centipede) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwCentipede G;

static void tick_held(uint8_t held){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].held = held;
    fw_centipede_tick(&G, &in);
}
static void ticks_held(uint8_t held, int n){ while (n-- > 0) tick_held(held); }

/* fresh game, straight into PLAYING, visitors held off */
static void start(uint32_t seed){
    FwGameInput in;
    fw_centipede_init(&G, 128, 64, seed);
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].action = true;
    fw_centipede_tick(&G, &in);
    CHECK(G.phase == FW_GAME_PLAYING);
    G.spider.timer = G.flea.timer = G.scorpion.timer = 100000;
}

/* one lone segment, everything else cleared away */
static void lone_segment(int x, int y, int dir, int vy){
    memset(G.seg, 0, sizeof G.seg);
    memset(G.mush, 0, sizeof G.mush);
    G.seg[0].x = (int8_t)x;
    G.seg[0].y = (int8_t)y;
    G.seg[0].dir = (int8_t)dir;
    G.seg[0].vy = (int8_t)vy;
    G.seg[0].head = true;
    G.seg[0].alive = true;
    G.step = 0;
}

/* advance exactly one centipede step */
static void step_once(void){
    int n = fw_centipede_step_ticks(G.level, fw_centipede_segments_left(&G));
    G.step = 0;
    ticks_held(0, n);
}

static int bullets_alive(void){
    int n = 0;
    for (int i = 0; i < FW_CENTIPEDE_BULLETS; ++i) n += G.bullet[i].alive;
    return n;
}

/* fire once and let the bullet finish */
static void shoot(void){
    tick_held(FW_HELD_ATTACK);
    for (int i = 0; i < 60 && bullets_alive(); ++i) tick_held(0);
    ticks_held(0, 6);                   /* fire cooldown */
}

static void test_init(void){
    int mushrooms = 0, heads = 0;
    fw_centipede_init(&G, 128, 64, 7);
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.score == 0);
    CHECK(fw_centipede_segments_left(&G) == FW_CENTIPEDE_SEGMENTS);
    for (int i = 0; i < FW_CENTIPEDE_MAX_SEGMENTS; ++i) heads += G.seg[i].alive && G.seg[i].head;
    CHECK(heads == 1 && G.seg[0].head && G.seg[0].y == 0 && G.seg[0].dir == 1);
    for (int r = 0; r < FW_CENTIPEDE_ROWS; ++r)
        for (int c = 0; c < FW_CENTIPEDE_COLS; ++c) {
            int nibble = fw_centipede_mushroom(&G, c, r);
            CHECK((nibble & 7) <= FW_CENTIPEDE_MUSHROOM_HP && !(nibble & FW_CENTIPEDE_POISON));
            mushrooms += (nibble & 7) > 0;
            if (r == 0) CHECK(nibble == 0);     /* the entry row stays clear */
        }
    CHECK(mushrooms >= 30 && mushrooms <= 36);
    CHECK(fw_centipede_mushroom(&G, -1, 0) == 0 && fw_centipede_mushroom(&G, 0, 99) == 0);
    fw_centipede_set_mushroom(&G, -1, 0, 4);    /* ignored, no crash */
    CHECK(fw_centipede_step_ticks(1, 12) == 6);
    CHECK(fw_centipede_step_ticks(2, 12) == 5);
    CHECK(fw_centipede_step_ticks(1, 1) == 4);  /* thins out, speeds up */
    CHECK(fw_centipede_step_ticks(9, 1) == 2);  /* floor */
    /* READY starts on its own */
    ticks_held(0, 60);
    CHECK(G.phase == FW_GAME_PLAYING);
}

static void test_centipede_movement(void){
    start(7);
    lone_segment(10, 5, 1, 1);
    step_once();
    CHECK(G.seg[0].x == 11 && G.seg[0].y == 5 && G.seg[0].dir == 1);
    /* a mushroom ahead: reverse and drop a row, same column */
    fw_centipede_set_mushroom(&G, 12, 5, FW_CENTIPEDE_MUSHROOM_HP);
    step_once();
    CHECK(G.seg[0].x == 11 && G.seg[0].y == 6 && G.seg[0].dir == -1);
    /* the wall does the same */
    lone_segment(0, 3, -1, 1);
    step_once();
    CHECK(G.seg[0].x == 0 && G.seg[0].y == 4 && G.seg[0].dir == 1);
    /* bottom of the player zone: bounce back up */
    lone_segment(31, 13, 1, 1);
    step_once();
    CHECK(G.seg[0].x == 31 && G.seg[0].y == 12 && G.seg[0].vy == -1 && G.seg[0].dir == -1);
    /* top of the player zone while bouncing: turn back down */
    lone_segment(31, 10, 1, -1);
    step_once();
    CHECK(G.seg[0].x == 31 && G.seg[0].y == 11 && G.seg[0].vy == 1);
    /* a poisoned mushroom: dive straight down to the bottom */
    lone_segment(10, 5, 1, 1);
    fw_centipede_set_mushroom(&G, 11, 5, FW_CENTIPEDE_MUSHROOM_HP | FW_CENTIPEDE_POISON);
    step_once();
    CHECK(G.seg[0].x == 10 && G.seg[0].y == 6 && G.seg[0].diving);
    step_once();
    CHECK(G.seg[0].x == 10 && G.seg[0].y == 7 && G.seg[0].diving);
    G.seg[0].y = 12;
    step_once();
    CHECK(G.seg[0].y == 13 && !G.seg[0].diving && G.seg[0].vy == -1);
}

static void test_player_movement(void){
    start(7);
    lone_segment(0, 0, 1, 1);
    G.seg[0].delay = 200;               /* frozen, out of the way */
    ticks_held(FW_HELD_LEFT | FW_HELD_UP, 200);
    CHECK(G.player_x == 0);
    CHECK(G.player_y == (FW_CENTIPEDE_TOP + FW_CENTIPEDE_PLAYER_ROW * FW_CENTIPEDE_CELL) * 256);
    ticks_held(FW_HELD_RIGHT | FW_HELD_DOWN, 200);
    CHECK(G.player_x == (128 - 5) * 256 && G.player_y == (64 - 4) * 256);
}

static void test_shooting_mushroom(void){
    start(7);
    lone_segment(0, 0, 1, 1);
    G.seg[0].delay = 200;
    /* a mushroom right above the centred player (bullet column 15) */
    fw_centipede_set_mushroom(&G, 15, 9, FW_CENTIPEDE_MUSHROOM_HP);
    shoot();
    CHECK(fw_centipede_mushroom(&G, 15, 9) == 3 && G.score == 0);
    shoot();
    shoot();
    CHECK(fw_centipede_mushroom(&G, 15, 9) == 1);
    shoot();
    CHECK(fw_centipede_mushroom(&G, 15, 9) == 0 && G.score == 1);
    /* held fire keeps shooting, never more than the bullet pool */
    ticks_held(FW_HELD_ATTACK, 40);
    CHECK(bullets_alive() <= FW_CENTIPEDE_BULLETS);
}

/* a three-segment chain just above the player zone, head first */
static void chain_above_player(void){
    memset(G.seg, 0, sizeof G.seg);
    memset(G.mush, 0, sizeof G.mush);
    for (int i = 0; i < 3; ++i) {
        G.seg[i].x = (int8_t)(12 - i);
        G.seg[i].y = 9;
        G.seg[i].dir = 1;
        G.seg[i].vy = 1;
        G.seg[i].head = i == 0;
        G.seg[i].alive = true;
    }
    G.step = 0;
}

static void aim_at_col(int col){
    G.player_x = (col * FW_CENTIPEDE_CELL - 1) * 256;   /* bullet lands in the column */
    G.player_y = (64 - 4) * 256;
}

static void test_split_and_scoring(void){
    start(7);
    chain_above_player();
    aim_at_col(11);                     /* the middle segment */
    shoot();
    CHECK(G.score == 10);               /* body segment */
    CHECK(!G.seg[1].alive && fw_centipede_segments_left(&G) == 2);
    CHECK(fw_centipede_mushroom(&G, 11, 9) == FW_CENTIPEDE_MUSHROOM_HP);
    CHECK(G.seg[2].head);               /* the tail chain has a new head */
    CHECK(G.phase == FW_GAME_PLAYING);

    start(7);
    chain_above_player();
    aim_at_col(12);                     /* the head */
    shoot();
    CHECK(G.score == 100);
    CHECK(G.seg[1].head && fw_centipede_segments_left(&G) == 2);
}

static void test_visitors(void){
    start(7);
    lone_segment(0, 0, 1, 1);
    G.seg[0].delay = 200;

    /* spider in the bullet's path, mid range: 600 */
    G.spider.alive = true;
    G.spider.x = 60 * 256;
    G.spider.y = 40 * 256;
    G.spider.vx = 0;
    G.spider.vy = 0;
    shoot();
    CHECK(!G.spider.alive && G.score == 600);
    /* the spider eats mushrooms it crosses */
    fw_centipede_set_mushroom(&G, 16, 11, FW_CENTIPEDE_MUSHROOM_HP);
    G.spider.alive = true;
    G.spider.x = 62 * 256;
    G.spider.y = 52 * 256;
    G.spider.vx = 0;
    G.spider.vy = 0;
    tick_held(0);
    CHECK(fw_centipede_mushroom(&G, 16, 11) == 0);
    G.spider.alive = false;

    /* flea: two hits, the first speeds it up */
    G.flea.alive = true;
    G.flea.hp = 2;
    G.flea.x = 62 * 256;
    G.flea.y = 30 * 256;
    G.flea.vy = 0;
    shoot();
    CHECK(G.flea.alive && G.flea.hp == 1 && G.flea.vy == 2 * 256);
    memset(G.mush, 0, sizeof G.mush);   /* clear its mushroom trail */
    G.flea.alive = true;                /* it may have dropped out meanwhile */
    G.flea.hp = 1;
    G.flea.x = 62 * 256;
    G.flea.y = 30 * 256;
    G.flea.vy = 0;
    shoot();
    CHECK(!G.flea.alive && G.score == 800);
    /* a flea comes when the player's zone is short of mushrooms */
    G.flea.timer = 1;
    tick_held(0);
    CHECK(G.flea.alive);
    G.flea.alive = false;
    G.flea.timer = 100000;

    /* scorpion poisons what it crosses, and is worth 1000 */
    fw_centipede_set_mushroom(&G, 16, 5, FW_CENTIPEDE_MUSHROOM_HP);
    G.scorpion.alive = true;
    G.scorpion.x = 60 * 256;
    G.scorpion.y = (FW_CENTIPEDE_TOP + 5 * FW_CENTIPEDE_CELL) * 256;
    G.scorpion.vx = 0;
    tick_held(0);
    CHECK(fw_centipede_mushroom(&G, 16, 5) ==
          (FW_CENTIPEDE_MUSHROOM_HP | FW_CENTIPEDE_POISON));
    G.scorpion.x = 60 * 256;
    G.scorpion.y = 40 * 256;
    shoot();
    CHECK(!G.scorpion.alive && G.score == 1800);
}

static void test_death_and_game_over(void){
    start(7);
    lone_segment(15, 13, 1, 1);         /* on top of the centred player */
    tick_held(0);
    CHECK(G.lives == 2 && G.phase == FW_GAME_READY);
    CHECK(fw_centipede_segments_left(&G) == FW_CENTIPEDE_SEGMENTS);
    ticks_held(0, 80);
    CHECK(G.phase == FW_GAME_PLAYING);

    G.lives = 1;
    lone_segment(15, 13, 1, 1);
    G.score = 500;
    tick_held(0);
    CHECK(G.lives == 0 && G.phase == FW_GAME_OVER);
    tick_held(FW_HELD_ATTACK);          /* fire restarts */
    CHECK(G.phase == FW_GAME_PLAYING && G.lives == 3 && G.score == 0 && G.level == 1);
}

static void test_level_clear_and_extra_life(void){
    start(7);
    chain_above_player();
    G.seg[1].alive = G.seg[2].alive = false;
    fw_centipede_set_mushroom(&G, 3, 5, 2);     /* damaged: restored for 5 */
    G.score = 9900;
    aim_at_col(12);
    shoot();                                    /* head: 100, over 10000 */
    CHECK(G.level == 2 && G.phase == FW_GAME_READY);
    CHECK(G.lives == 4);                        /* extra life */
    CHECK(G.score == 9900 + 100 + 5);
    CHECK(fw_centipede_mushroom(&G, 3, 5) == FW_CENTIPEDE_MUSHROOM_HP);
    CHECK(fw_centipede_segments_left(&G) == FW_CENTIPEDE_SEGMENTS);
    {
        int heads = 0;
        for (int i = 0; i < FW_CENTIPEDE_MAX_SEGMENTS; ++i)
            heads += G.seg[i].alive && G.seg[i].head;
        CHECK(heads == 2);                      /* shorter body + a lone head */
    }
}

static uint32_t soak_rng = 12345;
static uint32_t soak_rand(void){
    soak_rng ^= soak_rng << 13;
    soak_rng ^= soak_rng >> 17;
    soak_rng ^= soak_rng << 5;
    return soak_rng;
}

static void test_determinism_and_soak(void){
    static FwCentipede other;
    uint32_t saved = soak_rng;
    start(99);
    for (int i = 0; i < 30000; ++i) {
        uint8_t held = (uint8_t)(soak_rand() & 31);
        tick_held(held);
        for (int s = 0; s < FW_CENTIPEDE_MAX_SEGMENTS; ++s)
            if (G.seg[s].alive)
                CHECK(G.seg[s].x >= 0 && G.seg[s].x < FW_CENTIPEDE_COLS &&
                      G.seg[s].y >= 0 && G.seg[s].y < FW_CENTIPEDE_ROWS);
        CHECK(G.player_x >= 0 && G.player_x <= (128 - 5) * 256);
        CHECK(G.player_y >= (FW_CENTIPEDE_TOP + FW_CENTIPEDE_PLAYER_ROW * 4) * 256 &&
              G.player_y <= (64 - 4) * 256);
        CHECK(G.lives >= 0 && G.lives <= 9 && G.level >= 1);
    }
    /* the same seed and inputs replay byte for byte */
    memcpy(&other, &G, sizeof G);
    soak_rng = saved;
    start(99);
    for (int i = 0; i < 30000; ++i) tick_held((uint8_t)(soak_rand() & 31));
    CHECK(memcmp(&other, &G, sizeof G) == 0);
}

/* a simple gunner: track the lowest segment, keep firing, dodge nothing;
 * it must score and clear ground before the centipede gets it */
static void test_gunner(void){
    int best_level = 1;
    start(2026);
    for (int i = 0; i < 60000 && G.phase != FW_GAME_OVER; ++i) {
        uint8_t held = FW_HELD_ATTACK;
        int target = -1, lowest = -1;
        for (int s = 0; s < FW_CENTIPEDE_MAX_SEGMENTS; ++s)
            if (G.seg[s].alive && !G.seg[s].delay && G.seg[s].y > lowest) {
                lowest = G.seg[s].y;
                target = G.seg[s].x * FW_CENTIPEDE_CELL + 1;
            }
        if (target >= 0) {
            int px = G.player_x / 256 + 2;
            if (px < target - 1) held |= FW_HELD_RIGHT;
            else if (px > target + 1) held |= FW_HELD_LEFT;
        }
        if (G.player_y < (64 - 4) * 256) held |= FW_HELD_DOWN;
        tick_held(held);
        if (G.level > best_level) best_level = G.level;
    }
    CHECK(G.score > 500);
    printf("gunner: score %lu level %d lives %d phase %d\n",
           (unsigned long)G.score, best_level, G.lives, (int)G.phase);
}

static FwRgb fb[64][128];
static void fb_pixel(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    fb[y][x] = c;
}
static int fb_count(int r, int g, int b){
    int n = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            n += fb[y][x].r == r && fb[y][x].g == g && fb[y][x].b == b;
    return n;
}

static void test_draw(void){
    FwSurface s = {NULL, 128, 64, fb_pixel, NULL};
    int lit = 0;
    start(5);
    G.spider.alive = true;
    G.spider.x = 20 * 256;
    G.spider.y = 50 * 256;
    memset(fb, 0, sizeof fb);
    fw_centipede_draw(&G, &s);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            lit += (fb[y][x].r | fb[y][x].g | fb[y][x].b) != 0;
    CHECK(lit > 400);
    CHECK(fb_count(70, 220, 90) > 20);          /* green body */
    CHECK(fb_count(255, 210, 40) >= 8);         /* yellow head */
    CHECK(fb_count(255, 60, 60) > 20);          /* level-1 red caps */
    CHECK(fb_count(60, 220, 255) >= 5);         /* the player */
    CHECK(fb_count(200, 80, 255) >= 5);         /* the spider */
    fw_centipede_init(&G, 128, 64, 5);          /* READY banner */
    memset(fb, 0, sizeof fb);
    fw_centipede_draw(&G, &s);
    CHECK(fb_count(255, 200, 0) > 30);
    G.phase = FW_GAME_OVER;
    memset(fb, 0, sizeof fb);
    fw_centipede_draw(&G, &s);
    CHECK(fb_count(255, 200, 0) > 30);
}

static void test_arcade_wiring(void){
    static FwArcade a;
    char st[192];
    fw_arcade_init(&a, 128, 64, 42);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(!fw_arcade_message(&a, 0, "G q", 3, 0));  /* not a game */
    CHECK(fw_arcade_message(&a, 0, "G e", 3, 0));
    CHECK(a.game == FW_ARCADE_CENTIPEDE && fw_arcade_active(&a));
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"centipede\"") != NULL);
    CHECK(strstr(st, "\"score\":0") != NULL && strstr(st, "\"lives\":3") != NULL &&
          strstr(st, "\"level\":1") != NULL);
    /* hold right + fire from the second phone alone */
    CHECK(fw_arcade_join(&a, 0) == 1);
    CHECK(fw_arcade_message(&a, 1, "B 18", 4, 10));
    for (uint32_t now = 10; now <= 10 + 80 * FW_GAME_TICK_MS; now += FW_GAME_TICK_MS)
        fw_arcade_advance(&a, now);
    CHECK(a.centipede.phase == FW_GAME_PLAYING);
    CHECK(a.centipede.player_x > 70 * 256);     /* moved right */
    CHECK(fw_arcade_message(&a, 0, "X", 1, 2000));
    CHECK(!fw_arcade_active(&a));
    printf("sizeof(FwCentipede)=%zu sizeof(FwArcade)=%zu\n",
           sizeof(FwCentipede), sizeof(FwArcade));
}

int main(void){
    test_init();
    test_centipede_movement();
    test_player_movement();
    test_shooting_mushroom();
    test_split_and_scoring();
    test_visitors();
    test_death_and_game_over();
    test_level_clear_and_extra_life();
    test_determinism_and_soak();
    test_gunner();
    test_draw();
    test_arcade_wiring();
    printf("test_centipede: %d checks OK\n", checks);
    return 0;
}
