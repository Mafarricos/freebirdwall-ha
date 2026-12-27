/* Desktop tests for Bomberman (fw_bomberman) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwBomberman G;

static void tick2(uint8_t held0, uint8_t held1, bool present1){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].present = true;
    in.p[0].held = held0;
    in.p[1].present = present1;
    in.p[1].held = held1;
    fw_bomberman_tick(&G, &in);
}
static void tick(uint8_t held0){ tick2(held0, 0, true); }
static void ticks(uint8_t held0, int n){ while (n-- > 0) tick(held0); }

/* fresh match, past the READY banner */
static void start(uint32_t seed){
    FwGameInput in;
    fw_bomberman_init(&G, 128, 64, seed);
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].present = in.p[1].present = true;
    in.p[0].action = true;
    fw_bomberman_tick(&G, &in);
    CHECK(G.phase == FW_GAME_PLAYING);
}

/* an empty arena (border + pillars kept) with both players at spawn */
static void clear_arena(void){
    for (int row = 0; row < FW_BOMBER_ROWS; ++row)
        for (int col = 0; col < FW_BOMBER_COLS; ++col)
            if (G.cell[row * FW_BOMBER_COLS + col] == FW_BOMBER_BLOCK)
                G.cell[row * FW_BOMBER_COLS + col] = FW_BOMBER_EMPTY;
    memset(G.power, 0, sizeof G.power);
    memset(G.flame, 0, sizeof G.flame);
    memset(G.bomb, 0, sizeof G.bomb);
    G.player[0].x = (1 * 8 + 4) * 256;  G.player[0].y = (8 + 1 * 8 + 4) * 256;
    G.player[1].x = (14 * 8 + 4) * 256; G.player[1].y = (8 + 5 * 8 + 4) * 256;
    G.player[0].alive = G.player[1].alive = true;
    G.player[0].prev_held = G.player[1].prev_held = 0;
    G.phase = FW_GAME_PLAYING;
    G.round_over = false;
    G.time_left = 100000;
}

static void put(int who, int col, int row){
    G.player[who].x = (col * 8 + 4) * 256;
    G.player[who].y = (8 + row * 8 + 4) * 256;
}
static int bombs_active(void){
    int n = 0;
    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i) n += G.bomb[i].active;
    return n;
}

static void test_arena(void){
    FwBomberman other;
    int blocks = 0, powers = 0, kinds[4] = {0, 0, 0, 0};
    fw_bomberman_init(&G, 128, 64, 42);
    fw_bomberman_init(&other, 128, 64, 42);
    CHECK(memcmp(&G, &other, sizeof G) == 0);          /* one seed, one arena */
    CHECK(G.phase == FW_GAME_READY && G.round == 1);
    CHECK(G.score[0] == 0 && G.score[1] == 0);
    CHECK(G.player[0].bombs == 1 && G.player[0].range == 2 && G.player[0].speed == 0);
    for (int col = 0; col < FW_BOMBER_COLS; ++col) {
        CHECK(fw_bomberman_cell(&G, col, 0) == '#');
        CHECK(fw_bomberman_cell(&G, col, FW_BOMBER_ROWS - 1) == '#');
    }
    for (int row = 0; row < FW_BOMBER_ROWS; ++row) {
        CHECK(fw_bomberman_cell(&G, 0, row) == '#');
        CHECK(fw_bomberman_cell(&G, FW_BOMBER_COLS - 1, row) == '#');
    }
    CHECK(fw_bomberman_cell(&G, 2, 2) == '#' && fw_bomberman_cell(&G, 12, 4) == '#');
    CHECK(fw_bomberman_cell(&G, -1, 3) == '#' && fw_bomberman_cell(&G, 3, 99) == '#');
    /* both spawn corners are clear, with room to step out */
    CHECK(fw_bomberman_cell(&G, 1, 1) == '.' && fw_bomberman_cell(&G, 2, 1) == '.' &&
          fw_bomberman_cell(&G, 1, 2) == '.');
    CHECK(fw_bomberman_cell(&G, 14, 5) == '.' && fw_bomberman_cell(&G, 13, 5) == '.' &&
          fw_bomberman_cell(&G, 14, 4) == '.');
    for (int i = 0; i < FW_BOMBER_COLS * FW_BOMBER_ROWS; ++i) {
        blocks += G.cell[i] == FW_BOMBER_BLOCK;
        if (G.power[i]) {
            ++powers;
            ++kinds[G.power[i]];
            CHECK(G.cell[i] == FW_BOMBER_BLOCK);       /* hidden until it burns */
        }
    }
    CHECK(blocks > 15);
    CHECK(powers == 9 && kinds[1] == 3 && kinds[2] == 3 && kinds[3] == 3);
    CHECK(fw_bomberman_speed(0) < fw_bomberman_speed(1) &&
          fw_bomberman_speed(1) < fw_bomberman_speed(2) &&
          fw_bomberman_speed(2) < fw_bomberman_speed(3));
    CHECK(fw_bomberman_speed(-1) == fw_bomberman_speed(0));
    CHECK(fw_bomberman_speed(99) == fw_bomberman_speed(3));
}

static void test_movement(void){
    int x0, y0;
    start(7);
    clear_arena();
    x0 = G.player[0].x;
    ticks(FW_HELD_RIGHT, 20);
    CHECK(G.player[0].x > x0 + 6 * 256);               /* ~0.375 px a tick */
    CHECK(G.player[0].face_x == 1);
    ticks(FW_HELD_LEFT, 300);                          /* into the west wall */
    CHECK(G.player[0].x >= 8 * 256 && G.player[0].x < 13 * 256);
    /* cornering help: off-lane, running right eases back to the lane */
    put(0, 3, 1);
    G.player[0].y += 3 * 256;
    y0 = G.player[0].y;
    ticks(FW_HELD_RIGHT, 20);
    CHECK(G.player[0].y < y0);
    CHECK(G.player[0].y == (8 + 1 * 8 + 4) * 256);
    /* a pillar blocks: row 2 is solid at even columns */
    put(0, 1, 2);
    x0 = G.player[0].x;
    ticks(FW_HELD_RIGHT, 60);
    CHECK(G.player[0].x > x0 && G.player[0].x < 2 * 8 * 256);
    /* both players move at once */
    clear_arena();
    for (int i = 0; i < 20; ++i) tick2(FW_HELD_RIGHT, FW_HELD_LEFT, true);
    CHECK(G.player[0].x > 12 * 256 && G.player[1].x < 116 * 256);
}

static void test_bombs(void){
    start(9);
    clear_arena();
    put(0, 3, 3);
    put(1, 14, 5);
    tick(FW_HELD_ATTACK);                              /* drop one */
    CHECK(bombs_active() == 1);
    CHECK(G.bomb[0].col == 3 && G.bomb[0].row == 3);
    ticks(FW_HELD_ATTACK, 10);                         /* holding drops no more */
    CHECK(bombs_active() == 1);
    tick(0);
    tick(FW_HELD_ATTACK);                              /* capacity is 1 */
    G.bomb[0].fuse = 300;                              /* time to walk around it */
    CHECK(bombs_active() == 1);
    /* walk off it, then it is solid: no walking back through */
    ticks(FW_HELD_RIGHT, 25);
    CHECK(G.player[0].x > 4 * 8 * 256);
    ticks(FW_HELD_LEFT, 20);
    CHECK(G.player[0].x >= 35 * 256);                  /* flush with the bomb */
    ticks(FW_HELD_RIGHT, 30);
    ticks(FW_HELD_DOWN, 25);                           /* out of the cross */
    /* it explodes in a cross of range 2 and then is gone */
    for (int i = 0; i < 200 && bombs_active(); ++i) tick(0);
    CHECK(bombs_active() == 0);
    CHECK(G.flame[3 * FW_BOMBER_COLS + 3] > 0);        /* centre */
    CHECK(G.flame[3 * FW_BOMBER_COLS + 5] > 0);        /* two to the right */
    CHECK(G.flame[3 * FW_BOMBER_COLS + 6] == 0);       /* but not three */
    CHECK(G.flame[1 * FW_BOMBER_COLS + 3] > 0);        /* two up */
    CHECK(G.player[0].alive);                          /* P1 had stepped clear */
}

static void test_explosion_rules(void){
    start(11);
    clear_arena();
    put(0, 3, 3);
    put(1, 14, 5);
    /* a block burns, stops the flame, and reveals its power-up */
    G.cell[3 * FW_BOMBER_COLS + 4] = FW_BOMBER_BLOCK;
    G.power[3 * FW_BOMBER_COLS + 4] = FW_BOMBER_POWER_RANGE;
    G.cell[3 * FW_BOMBER_COLS + 5] = FW_BOMBER_BLOCK;
    G.power[1 * FW_BOMBER_COLS + 3] = FW_BOMBER_POWER_SPEED;   /* revealed: burns */
    tick(FW_HELD_ATTACK);
    ticks(FW_HELD_LEFT, 45);                           /* step out of the cross */
    ticks(FW_HELD_UP, 25);
    for (int i = 0; i < 200 && bombs_active(); ++i) tick(0);
    CHECK(G.cell[3 * FW_BOMBER_COLS + 4] == FW_BOMBER_EMPTY);
    CHECK(G.power[3 * FW_BOMBER_COLS + 4] == FW_BOMBER_POWER_RANGE);
    CHECK(G.cell[3 * FW_BOMBER_COLS + 5] == FW_BOMBER_BLOCK);  /* shielded */
    CHECK(G.flame[3 * FW_BOMBER_COLS + 5] == 0);
    CHECK(G.power[1 * FW_BOMBER_COLS + 3] == FW_BOMBER_POWER_NONE);
    CHECK(G.player[0].alive && G.player[1].alive);
    /* a pillar stops the flame cold */
    clear_arena();
    put(0, 3, 2);
    put(1, 14, 5);
    tick(FW_HELD_ATTACK);                              /* bomb at (3,2), pillar (4,2) */
    ticks(FW_HELD_LEFT, 25);
    ticks(FW_HELD_UP, 25);
    for (int i = 0; i < 200 && bombs_active(); ++i) tick(0);
    CHECK(G.flame[2 * FW_BOMBER_COLS + 4] == 0);
    CHECK(G.flame[2 * FW_BOMBER_COLS + 5] == 0);
    /* chain reaction: a second bomb in the flame goes off at once */
    clear_arena();
    G.player[0].bombs = 2;
    put(0, 3, 3);
    put(1, 14, 5);
    tick(FW_HELD_ATTACK); tick(0);                     /* bomb A at (3,3) */
    ticks(FW_HELD_RIGHT, 22);                          /* to about (4,3) */
    tick(FW_HELD_ATTACK); tick(0);                     /* bomb B beside A */
    CHECK(bombs_active() == 2);
    ticks(FW_HELD_RIGHT, 25);                          /* hide below-right */
    ticks(FW_HELD_DOWN, 25);
    for (int i = 0; i < 160 && bombs_active(); ++i) tick(0);
    CHECK(bombs_active() == 0);                        /* B did not wait its fuse */
    CHECK(G.player[0].alive);
}

static void test_powerups(void){
    start(13);
    clear_arena();
    G.power[1 * FW_BOMBER_COLS + 2] = FW_BOMBER_POWER_RANGE;
    ticks(FW_HELD_RIGHT, 30);
    CHECK(G.player[0].range == 3);
    CHECK(G.power[1 * FW_BOMBER_COLS + 2] == FW_BOMBER_POWER_NONE);
    clear_arena();
    G.player[0].range = 3;                             /* clear_arena keeps stats */
    G.power[1 * FW_BOMBER_COLS + 2] = FW_BOMBER_POWER_BOMBS;
    ticks(FW_HELD_RIGHT, 30);
    CHECK(G.player[0].bombs == 2);
    clear_arena();
    G.power[1 * FW_BOMBER_COLS + 2] = FW_BOMBER_POWER_SPEED;
    ticks(FW_HELD_RIGHT, 30);
    CHECK(G.player[0].speed == 1);
    /* caps: range 5, bombs 4, speed 3 */
    G.player[0].range = 5; G.player[0].bombs = 4; G.player[0].speed = 3;
    clear_arena();
    G.player[0].range = 5; G.player[0].bombs = 4; G.player[0].speed = 3;
    G.power[1 * FW_BOMBER_COLS + 2] = FW_BOMBER_POWER_RANGE;
    ticks(FW_HELD_RIGHT, 30);
    CHECK(G.player[0].range == 5 && G.player[0].bombs == 4 && G.player[0].speed == 3);
}

static void kill_p2(void){
    clear_arena();
    put(0, 3, 3);
    put(1, 5, 3);                                      /* in the flame line */
    tick(FW_HELD_ATTACK);
    ticks(FW_HELD_LEFT, 45);
    ticks(FW_HELD_UP, 25);
    for (int i = 0; i < 200 && G.player[1].alive; ++i) tick(0);
    CHECK(!G.player[1].alive && G.player[0].alive);
    CHECK(G.round_over);
}

static void test_rounds_and_match(void){
    start(17);
    G.player[0].range = 4;                             /* stats survive rounds */
    kill_p2();
    ticks(0, 100);                                     /* pause, then next round */
    CHECK(G.score[0] == 1 && G.score[1] == 0);
    CHECK(G.round == 2 && G.phase == FW_GAME_READY && G.banner == 1);
    CHECK(G.player[0].range == 4);
    CHECK(G.player[0].alive && G.player[1].alive);
    tick(FW_HELD_RIGHT);                               /* any button starts it */
    CHECK(G.phase == FW_GAME_PLAYING);
    /* a draw scores nobody and replays the round */
    clear_arena();
    put(0, 3, 3);
    put(1, 5, 3);
    tick(FW_HELD_ATTACK);                              /* P1 stays in the cross */
    for (int i = 0; i < 200 && (G.player[0].alive || G.player[1].alive); ++i) tick(0);
    CHECK(!G.player[0].alive && !G.player[1].alive);
    ticks(0, 100);
    CHECK(G.score[0] == 1 && G.score[1] == 0 && G.banner == 3);
    tick(0);
    ticks(0, 100);                                     /* READY times out alone */
    CHECK(G.phase == FW_GAME_PLAYING);
    /* time out is a draw too */
    clear_arena();
    G.time_left = 5;
    ticks(0, 10);
    CHECK(G.round_over && G.player[0].alive && G.player[1].alive);
    ticks(0, 100);
    CHECK(G.score[0] == 1 && G.banner == 3);
    /* first to FW_BOMBER_WIN takes the match; action restarts it */
    G.score[0] = FW_BOMBER_WIN - 1;
    tick(FW_HELD_RIGHT);
    kill_p2();
    ticks(0, 100);
    CHECK(G.phase == FW_GAME_OVER && G.winner == 0 && G.score[0] == FW_BOMBER_WIN);
    {
        FwGameInput in;
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].present = in.p[1].present = true;
        in.p[0].action = true;
        fw_bomberman_tick(&G, &in);
    }
    CHECK(G.phase == FW_GAME_READY && G.round == 1 && G.score[0] == 0);
    CHECK(G.player[0].range == 2 && G.player[0].bombs == 1);   /* stats reset */
}

static void test_computer(void){
    int seen_bomb = 0;
    /* it hunts a block, bombs it, and gets out of its own way */
    start(19);
    clear_arena();
    G.cell[5 * FW_BOMBER_COLS + 13] = FW_BOMBER_BLOCK; /* beside P2's spawn */
    for (int i = 0; i < 600; ++i) {
        tick2(0, 0, false);                            /* P1 idle, P2 is the CPU */
        seen_bomb += bombs_active() > 0;
        if (G.cell[5 * FW_BOMBER_COLS + 13] == FW_BOMBER_EMPTY) break;
    }
    CHECK(G.player[1].cpu);
    CHECK(seen_bomb);
    CHECK(G.cell[5 * FW_BOMBER_COLS + 13] == FW_BOMBER_EMPTY);
    for (int i = 0; i < 200; ++i) tick2(0, 0, false);
    CHECK(G.player[1].alive);                          /* it fled its own bomb */
    /* it runs from somebody else's bomb */
    start(23);
    clear_arena();
    put(0, 1, 1);
    G.bomb[0].active = true;                           /* a bomb beside the CPU */
    G.bomb[0].col = 13; G.bomb[0].row = 5;
    G.bomb[0].owner = 0; G.bomb[0].range = 2; G.bomb[0].fuse = 60;
    for (int i = 0; i < 200; ++i) tick2(0, 0, false);
    CHECK(G.player[1].alive);
    /* with no blocks it comes looking for P1 */
    start(29);
    clear_arena();
    {
        int before = abs(G.player[1].x - G.player[0].x) + abs(G.player[1].y - G.player[0].y);
        int after;
        for (int i = 0; i < 400; ++i) tick2(0, 0, false);
        after = abs(G.player[1].x - G.player[0].x) + abs(G.player[1].y - G.player[0].y);
        CHECK(after < before);
    }
    /* a second phone takes P2 over mid-round, and hands it back */
    start(31);
    for (int i = 0; i < 50; ++i) tick2(0, 0, false);
    CHECK(G.player[1].cpu);
    {
        int round = G.round, x = G.player[1].x;
        for (int i = 0; i < 20; ++i) tick2(0, FW_HELD_LEFT, true);
        CHECK(!G.player[1].cpu);                       /* human now, no restart */
        CHECK(G.round == round && G.phase == FW_GAME_PLAYING);
        CHECK(G.player[1].x < x);
        tick2(0, 0, false);
        CHECK(G.player[1].cpu);                        /* computer takes it back */
    }
}

static void test_soak(void){
    /* computer against computer: invariants hold and rounds progress */
    FwGameInput in;
    int progress = 0;
    fw_bomberman_init(&G, 128, 64, 1234);
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;   /* nobody present */
    for (int i = 0; i < 200000; ++i) {
        fw_bomberman_tick(&G, &in);
        if (G.phase == FW_GAME_OVER) in.p[0].action = true;   /* rematch */
        else in.p[0].action = false;
        if (i % 997 == 0) {
            for (int j = 0; j < 2; ++j) {
                CHECK(G.player[j].x >= 0 && G.player[j].x < 128 * 256);
                CHECK(G.player[j].y >= 8 * 256 && G.player[j].y < 64 * 256);
                CHECK(G.player[j].bombs >= 1 && G.player[j].bombs <= 4);
                CHECK(G.player[j].range >= 2 && G.player[j].range <= 5);
                CHECK(G.player[j].speed <= 3);
            }
            CHECK(G.score[0] <= FW_BOMBER_WIN && G.score[1] <= FW_BOMBER_WIN);
            CHECK(bombs_active() <= FW_BOMBER_MAX_BOMBS);
            progress += G.round + G.score[0] + G.score[1];
        }
    }
    CHECK(progress > 10);                              /* rounds really turned over */
    /* deterministic: same seed and inputs, same bytes */
    {
        FwBomberman a, b;
        fw_bomberman_init(&a, 128, 64, 99);
        fw_bomberman_init(&b, 128, 64, 99);
        for (int i = 0; i < 20000; ++i) {
            fw_bomberman_tick(&a, &in);
            fw_bomberman_tick(&b, &in);
        }
        CHECK(memcmp(&a, &b, sizeof a) == 0);
    }
    printf("sizeof(FwBomberman) = %d bytes\n", (int)sizeof(FwBomberman));
}

static uint32_t fb[128 * 64];
static void put_px(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    fb[y * 128 + x] = ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
}

static void test_draw_and_arcade(void){
    FwSurface s = {NULL, 128, 64, put_px, NULL};
    FwArcade a;
    char buf[192];
    int lit = 0;
    start(37);
    memset(fb, 0, sizeof fb);
    fw_bomberman_draw(&G, &s);
    for (int i = 0; i < 128 * 64; ++i) lit += fb[i] != 0;
    CHECK(lit > 4000);                                 /* the arena fills the panel */
    /* arcade wiring: G o starts it, a second phone joins P2 live */
    fw_arcade_init(&a, 128, 64, 5);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(fw_arcade_message(&a, 0, "G o", 3, 0));
    CHECK(a.game == FW_ARCADE_BOMBERMAN);
    CHECK(!fw_arcade_message(&a, 0, "G x", 3, 0));
    CHECK(fw_arcade_advance(&a, 1000));
    fw_arcade_status(&a, 0, buf, sizeof buf);
    CHECK(strstr(buf, "\"game\":\"bomberman\"") != NULL);
    CHECK(strstr(buf, "\"cpu\":true") != NULL);
    CHECK(strstr(buf, "\"round\":1") != NULL);
    {
        int round = a.bomberman.round;
        uint8_t s0 = a.bomberman.score[0], s1 = a.bomberman.score[1];
        CHECK(fw_arcade_join(&a, 1000) == 1);          /* second phone, mid-game */
        CHECK(fw_arcade_message(&a, 1, "B 1", 3, 1000));   /* hold left */
        CHECK(fw_arcade_advance(&a, 2000));
        CHECK(a.bomberman.round == round);             /* no restart */
        CHECK(a.bomberman.score[0] == s0 && a.bomberman.score[1] == s1);
        CHECK(!a.bomberman.player[1].cpu);
        fw_arcade_status(&a, 1, buf, sizeof buf);
        CHECK(strstr(buf, "\"you\":1") != NULL && strstr(buf, "\"cpu\":false") != NULL);
        fw_arcade_leave(&a, 1, 2000);
        CHECK(fw_arcade_advance(&a, 2100));
        CHECK(a.bomberman.player[1].cpu);              /* computer back on P2 */
    }
    memset(fb, 0, sizeof fb);
    fw_arcade_draw(&a, &s);
    lit = 0;
    for (int i = 0; i < 128 * 64; ++i) lit += fb[i] != 0;
    CHECK(lit > 4000);
    printf("sizeof(FwArcade) = %d bytes\n", (int)sizeof(FwArcade));
}

int main(void){
    test_arena();
    test_movement();
    test_bombs();
    test_explosion_rules();
    test_powerups();
    test_rounds_and_match();
    test_computer();
    test_soak();
    test_draw_and_arcade();
    printf("test_bomberman: %d checks OK\n", checks);
    return 0;
}
