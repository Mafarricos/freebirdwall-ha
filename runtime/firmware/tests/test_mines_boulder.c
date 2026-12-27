/* Desktop tests for Minesweeper and Boulder Dash and their arcade
 * wiring. Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define BANNER_WAIT_GUARD 200   /* comfortably past any banner */
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwGameInput input(void){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    return in;
}

/* ------------------------------------------------------------ Minesweeper */

static FwMinesweeper M;

static void m_key(uint8_t key){
    FwGameInput in = input();
    in.p[0].key = key;
    fw_minesweeper_tick(&M, &in);
}
static void m_action(void){
    FwGameInput in = input();
    in.p[0].action = true;
    fw_minesweeper_tick(&M, &in);
}
static void m_reveal_at(int x, int y){
    M.cursor_x = x;
    M.cursor_y = y;
    m_key(FW_KEY_DROP);
}
static int m_count(uint8_t bit){
    int n = 0;
    for (int y = 0; y < FW_MINES_ROWS; ++y)
        for (int x = 0; x < FW_MINES_COLS; ++x)
            if (M.cell[y][x] & bit) ++n;
    return n;
}

static void test_mines_first_click(void){
    CHECK(fw_minesweeper_mines_for(0) == 12);
    CHECK(fw_minesweeper_mines_for(1) == 20);
    CHECK(fw_minesweeper_mines_for(2) == 28);
    CHECK(fw_minesweeper_mines_for(99) == 28 && fw_minesweeper_mines_for(-1) == 12);
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        fw_minesweeper_init(&M, 128, 64, seed * 7919u);
        CHECK(M.phase == FW_GAME_PLAYING && !M.placed && M.mines == 12);
        m_reveal_at(9, 4);
        CHECK(M.placed && M.phase == FW_GAME_PLAYING);
        CHECK(m_count(FW_MINE_BIT) == M.mines);
        CHECK(M.revealed > 1);                    /* the safe 3x3 opens an area */
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                CHECK(!(M.cell[4 + dy][9 + dx] & FW_MINE_BIT));
        /* revealed count and adjacency agree with the board */
        CHECK(M.revealed == m_count(FW_MINE_REVEALED));
        for (int y = 0; y < FW_MINES_ROWS; ++y)
            for (int x = 0; x < FW_MINES_COLS; ++x) {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if ((dx || dy) && x + dx >= 0 && x + dx < FW_MINES_COLS &&
                            y + dy >= 0 && y + dy < FW_MINES_ROWS &&
                            (M.cell[y + dy][x + dx] & FW_MINE_BIT))
                            ++n;
                CHECK(fw_minesweeper_adjacent(&M, x, y) == n);
            }
    }
    /* a corner first click is safe too */
    fw_minesweeper_init(&M, 128, 64, 42);
    m_reveal_at(0, 0);
    CHECK(M.phase == FW_GAME_PLAYING && !(M.cell[0][0] & FW_MINE_BIT));
    CHECK(!(M.cell[0][1] & FW_MINE_BIT) && !(M.cell[1][0] & FW_MINE_BIT) &&
          !(M.cell[1][1] & FW_MINE_BIT));
}

static void test_mines_cursor_flag_difficulty(void){
    fw_minesweeper_init(&M, 128, 64, 7);
    for (int i = 0; i < 30; ++i) m_key(FW_KEY_LEFT);
    CHECK(M.cursor_x == 0);
    for (int i = 0; i < 30; ++i) m_key(FW_KEY_DOWN);
    CHECK(M.cursor_y == FW_MINES_ROWS - 1);
    for (int i = 0; i < 30; ++i) m_key(FW_KEY_RIGHT);
    for (int i = 0; i < 30; ++i) m_key(FW_KEY_UP);
    CHECK(M.cursor_x == FW_MINES_COLS - 1 && M.cursor_y == 0);
    /* flag toggles, and a flagged cell does not reveal */
    m_key(FW_KEY_FLAG);
    CHECK(M.flags == 1 && (M.cell[0][FW_MINES_COLS - 1] & FW_MINE_FLAGGED));
    m_key(FW_KEY_DROP);
    CHECK(M.revealed == 0 && M.phase == FW_GAME_PLAYING);
    m_key(FW_KEY_FLAG);
    CHECK(M.flags == 0);
    /* difficulty cycles 12 -> 20 -> 28 -> 12, fresh board each time */
    m_key(FW_KEY_MODE);
    CHECK(M.difficulty == 1 && M.mines == 20 && M.revealed == 0 && M.flags == 0);
    m_key(FW_KEY_MODE);
    CHECK(M.difficulty == 2 && M.mines == 28);
    m_key(FW_KEY_MODE);
    CHECK(M.difficulty == 0 && M.mines == 12);
    /* restart keeps the difficulty */
    m_key(FW_KEY_MODE);
    m_reveal_at(9, 4);
    CHECK(M.revealed > 0);
    m_key(FW_KEY_RESTART);
    CHECK(M.difficulty == 1 && M.mines == 20 && M.revealed == 0 && !M.placed);
}

static void test_mines_lose_and_win(void){
    int mx = -1, my = -1;
    fw_minesweeper_init(&M, 128, 64, 1234);
    m_reveal_at(9, 4);
    for (int y = 0; y < FW_MINES_ROWS && mx < 0; ++y)
        for (int x = 0; x < FW_MINES_COLS; ++x)
            if (M.cell[y][x] & FW_MINE_BIT) { mx = x; my = y; break; }
    CHECK(mx >= 0);
    m_reveal_at(mx, my);
    CHECK(M.phase == FW_GAME_OVER && !M.won);
    CHECK(M.exploded_x == mx && M.exploded_y == my);
    CHECK(m_count(FW_MINE_REVEALED) >= M.mines);  /* every mine shown */
    m_action();                                   /* Serve restarts */
    CHECK(M.phase == FW_GAME_PLAYING && M.revealed == 0 && !M.placed);

    /* reveal every safe cell: a win, mines auto-flagged */
    m_reveal_at(9, 4);
    for (int y = 0; y < FW_MINES_ROWS; ++y)
        for (int x = 0; x < FW_MINES_COLS; ++x)
            if (!(M.cell[y][x] & FW_MINE_BIT) && !(M.cell[y][x] & FW_MINE_REVEALED))
                m_reveal_at(x, y);
    CHECK(M.phase == FW_GAME_OVER && M.won);
    CHECK(M.revealed == FW_MINES_COLS * FW_MINES_ROWS - M.mines);
    CHECK(M.flags == M.mines);
}

static void test_mines_chord(void){
    fw_minesweeper_init(&M, 128, 64, 5);
    m_reveal_at(9, 4);                            /* place, then hand-build a board */
    memset(M.cell, 0, sizeof M.cell);
    M.cell[0][0] = FW_MINE_BIT;
    M.mines = 1;
    M.revealed = 0;
    M.flags = 0;
    M.phase = FW_GAME_PLAYING;
    m_reveal_at(1, 1);                            /* a lone "1" */
    CHECK(M.revealed == 1 && fw_minesweeper_adjacent(&M, 1, 1) == 1);
    m_reveal_at(1, 1);                            /* no flag yet: chord does nothing */
    CHECK(M.revealed == 1 && M.phase == FW_GAME_PLAYING);
    M.cursor_x = 0;
    M.cursor_y = 0;
    m_key(FW_KEY_FLAG);
    CHECK(M.flags == 1);
    m_reveal_at(1, 1);                            /* satisfied: opens the rest and wins */
    CHECK(M.phase == FW_GAME_OVER && M.won);
}

/* ------------------------------------------------------------ Boulder Dash */

static FwBoulder B;

static void b_tick(uint8_t held, uint8_t key, bool action){
    FwGameInput in = input();
    in.p[0].held = held;
    in.p[0].key = key;
    in.p[0].action = action;
    fw_boulder_tick(&B, &in);
}
static void b_ticks(uint8_t held, int n){ while (n-- > 0) b_tick(held, FW_KEY_NONE, false); }
static void b_step(uint8_t held){ b_ticks(held, FW_BOULDER_STEP_TICKS); }
static void b_start(uint32_t seed){
    fw_boulder_init(&B, 128, 64, seed);
    b_tick(0, FW_KEY_NONE, true);                 /* skip the READY banner */
    CHECK(B.phase == FW_GAME_PLAYING && B.banner == 0);
}
static uint8_t b_tile(int x, int y){ return (uint8_t)(B.cell[y][x] & ~FW_BD_FALLING); }

static void test_boulder_levels(void){
    for (int level = 0; level < FW_BOULDER_LEVELS; ++level) {
        int players = 0, exits = 0, diamonds = 0, enemies = 0;
        for (int y = 0; y < FW_BOULDER_ROWS; ++y)
            for (int x = 0; x < FW_BOULDER_COLS; ++x) {
                char c = fw_boulder_map_char(level, x, y);
                CHECK(c != 0);
                CHECK(strchr("#W. RDEPFB", c) != NULL);
                if (x == 0 || y == 0 || x == FW_BOULDER_COLS - 1 || y == FW_BOULDER_ROWS - 1)
                    CHECK(c == '#');
                players += c == 'P';
                exits += c == 'E';
                diamonds += c == 'D';
                enemies += c == 'F' || c == 'B';
            }
        CHECK(players == 1 && exits == 1 && enemies >= 1);
        CHECK(diamonds > fw_boulder_quota_for(level));   /* slack for buried diamonds */
    }
    CHECK(fw_boulder_map_char(9, 0, 0) == 0 && fw_boulder_map_char(0, -1, 0) == 0);
    b_start(3);
    CHECK(B.level == 0 && B.lives == FW_BOULDER_LIVES && B.quota == fw_boulder_quota_for(0));
    CHECK(B.px == 1 && B.py == 1);
}

static void test_boulder_dig_collect_exit(void){
    b_start(3);
    b_step(FW_HELD_LEFT);                         /* steel border blocks */
    CHECK(B.px == 1 && B.py == 1);
    b_step(FW_HELD_RIGHT);                        /* dig the dirt */
    CHECK(B.px == 2 && B.py == 1 && b_tile(2, 1) == FW_BD_EMPTY);
    /* a diamond ahead is collected */
    B.cell[1][3] = FW_BD_DIAMOND;
    b_step(FW_HELD_RIGHT);
    CHECK(B.px == 3 && B.diamonds == 1 && B.score == 10);
    /* the exit is shut until the quota, then clears the cave */
    B.cell[1][4] = FW_BD_EXIT;
    b_step(FW_HELD_RIGHT);
    CHECK(B.px == 3 && B.level == 0);
    B.diamonds = B.quota;
    b_step(FW_HELD_RIGHT);
    CHECK(B.level == 1 && B.banner > 0 && B.banner_kind == 2);
    CHECK(B.score > 10);                          /* time bonus banked */
    b_ticks(0, BANNER_WAIT_GUARD);
    CHECK(B.phase == FW_GAME_PLAYING && B.banner == 0 && B.level == 1);
    CHECK(B.diamonds == 0 && B.quota == fw_boulder_quota_for(1));
}

static void test_boulder_push_and_gravity(void){
    b_start(3);
    /* push a rock sideways into empty space */
    B.cell[1][2] = FW_BD_ROCK;
    B.cell[1][3] = FW_BD_EMPTY;
    b_step(FW_HELD_RIGHT);
    CHECK(B.px == 2 && b_tile(3, 1) == FW_BD_ROCK);
    /* ...but not into a wall */
    B.cell[1][4] = FW_BD_WALL;
    b_step(FW_HELD_RIGHT);
    CHECK(B.px == 2 && b_tile(3, 1) == FW_BD_ROCK);
    /* a rock falls one cell a step and lands on dirt */
    for (int y = 2; y <= 6; ++y) B.cell[y][8] = FW_BD_EMPTY;
    B.cell[7][8] = FW_BD_DIRT;
    B.cell[2][8] = FW_BD_ROCK;
    b_step(0);
    CHECK(b_tile(8, 3) == FW_BD_ROCK && (B.cell[3][8] & FW_BD_FALLING));
    b_ticks(0, FW_BOULDER_STEP_TICKS * 4);
    CHECK(b_tile(8, 6) == FW_BD_ROCK && !(B.cell[6][8] & FW_BD_FALLING));
    /* a rock resting on a rock rolls off sideways */
    for (int y = 3; y <= 6; ++y)
        for (int x = 10; x <= 12; ++x) B.cell[y][x] = FW_BD_EMPTY;
    B.cell[6][11] = FW_BD_ROCK;
    B.cell[5][11] = FW_BD_ROCK;
    b_step(0);
    CHECK(b_tile(11, 5) == FW_BD_EMPTY);
    CHECK(b_tile(10, 5) == FW_BD_ROCK || b_tile(12, 5) == FW_BD_ROCK);
}

static void test_boulder_death_and_enemies(void){
    /* a rock resting on the miner's head is safe; a falling one kills */
    b_start(3);
    B.px = 5;
    B.py = 5;
    B.cell[5][5] = FW_BD_EMPTY;
    B.cell[4][5] = FW_BD_ROCK;
    b_ticks(0, FW_BOULDER_STEP_TICKS * 3);
    CHECK(B.lives == FW_BOULDER_LIVES && B.banner == 0);
    B.cell[4][5] = (uint8_t)(FW_BD_ROCK | FW_BD_FALLING);
    b_step(0);
    CHECK(B.lives == FW_BOULDER_LIVES - 1 && B.banner > 0 && B.banner_kind == 1);
    b_ticks(0, BANNER_WAIT_GUARD);                /* cave retries, life stays spent */
    CHECK(B.phase == FW_GAME_PLAYING && B.lives == FW_BOULDER_LIVES - 1 && B.px == 1);

    /* walking into an enemy kills */
    b_start(3);
    B.enemy[0].x = 2;
    B.enemy[0].y = 1;
    B.enemy[0].alive = true;
    B.enemies = 1;
    b_step(FW_HELD_RIGHT);
    CHECK(B.lives == FW_BOULDER_LIVES - 1);

    /* a falling rock on a butterfly blows it into diamonds */
    b_start(3);
    B.enemies = 1;
    B.enemy[0].x = 12;
    B.enemy[0].y = 6;
    B.enemy[0].kind = 1;
    B.enemy[0].alive = true;
    for (int y = 4; y <= 7; ++y)
        for (int x = 11; x <= 13; ++x) B.cell[y][x] = FW_BD_EMPTY;
    B.cell[5][12] = (uint8_t)(FW_BD_ROCK | FW_BD_FALLING);
    b_step(0);
    CHECK(!B.enemy[0].alive);
    CHECK(b_tile(11, 5) == FW_BD_DIAMOND && b_tile(13, 7) == FW_BD_DIAMOND);

    /* ...and on a firefly, into empty space */
    b_start(3);
    B.enemies = 1;
    B.enemy[0].x = 12;
    B.enemy[0].y = 6;
    B.enemy[0].kind = 0;
    B.enemy[0].alive = true;
    for (int y = 4; y <= 7; ++y)
        for (int x = 11; x <= 13; ++x) B.cell[y][x] = FW_BD_DIRT;
    B.cell[5][12] = (uint8_t)(FW_BD_ROCK | FW_BD_FALLING);
    b_step(0);
    CHECK(!B.enemy[0].alive && b_tile(11, 5) == FW_BD_EMPTY);

    /* the clock running out costs a life; the last life ends the game */
    b_start(3);
    B.time_left = 1;
    b_tick(0, FW_KEY_NONE, false);
    CHECK(B.lives == FW_BOULDER_LIVES - 1);
    b_start(3);
    B.lives = 1;
    B.time_left = 1;
    b_tick(0, FW_KEY_NONE, false);
    CHECK(B.phase == FW_GAME_OVER && !B.won && B.lives == 0);
    b_tick(0, FW_KEY_NONE, true);                 /* Serve restarts */
    CHECK(B.phase == FW_GAME_PLAYING && B.lives == FW_BOULDER_LIVES && B.level == 0);

    /* clearing the last cave wins */
    b_start(3);
    B.level = FW_BOULDER_LEVELS - 1;
    B.diamonds = B.quota;
    B.cell[1][2] = FW_BD_EXIT;
    b_step(FW_HELD_RIGHT);
    CHECK(B.phase == FW_GAME_OVER && B.won);
}

/* ------------------------------------------------------------ drawing + soak */

static uint8_t fb[128 * 64 * 3];
static void put_pixel(void *ctx, int x, int y, FwRgb c){
    uint8_t *p = ctx;
    p[(y * 128 + x) * 3] = c.r;
    p[(y * 128 + x) * 3 + 1] = c.g;
    p[(y * 128 + x) * 3 + 2] = c.b;
}
static int lit_pixels(void){
    int n = 0;
    for (int i = 0; i < 128 * 64; ++i)
        if (fb[i * 3] || fb[i * 3 + 1] || fb[i * 3 + 2]) ++n;
    return n;
}

static void test_draw_and_soak(void){
    FwSurface s = {fb, 128, 64, put_pixel, NULL};
    uint32_t rng = 0x12345678u;
    fw_minesweeper_init(&M, 128, 64, 99);
    memset(fb, 0, sizeof fb);
    fw_minesweeper_draw(&M, &s);
    CHECK(lit_pixels() > 2000);                   /* the covered board */
    m_reveal_at(9, 4);
    memset(fb, 0, sizeof fb);
    fw_minesweeper_draw(&M, &s);
    CHECK(lit_pixels() > 2000);
    for (int i = 0; i < 20000; ++i) {             /* random play keeps its invariants */
        static const uint8_t keys[] = {FW_KEY_LEFT, FW_KEY_RIGHT, FW_KEY_UP, FW_KEY_DOWN,
                                       FW_KEY_DROP, FW_KEY_FLAG};
        rng = rng * 1664525u + 1013904223u;
        if (M.phase == FW_GAME_OVER) m_action();
        else m_key(keys[(rng >> 16) % 6]);
        CHECK(M.flags == m_count(FW_MINE_FLAGGED));
        CHECK(M.revealed <= FW_MINES_COLS * FW_MINES_ROWS - M.mines);
        CHECK(M.cursor_x >= 0 && M.cursor_x < FW_MINES_COLS);
        CHECK(M.cursor_y >= 0 && M.cursor_y < FW_MINES_ROWS);
    }
    /* same seed and inputs, same bytes */
    {
        FwMinesweeper other;
        fw_minesweeper_init(&M, 128, 64, 4242);
        fw_minesweeper_init(&other, 128, 64, 4242);
        m_reveal_at(9, 4);
        {
            FwGameInput in = input();
            in.p[0].key = FW_KEY_DROP;
            other.cursor_x = 9;
            other.cursor_y = 4;
            fw_minesweeper_tick(&other, &in);
        }
        CHECK(memcmp(&M, &other, sizeof M) == 0);
    }

    fw_boulder_init(&B, 128, 64, 99);
    memset(fb, 0, sizeof fb);
    fw_boulder_draw(&B, &s);
    CHECK(lit_pixels() > 2000);                   /* the cave window + banner */
    b_start(99);
    memset(fb, 0, sizeof fb);
    fw_boulder_draw(&B, &s);
    CHECK(lit_pixels() > 2000);
    for (int i = 0; i < 30000; ++i) {             /* random held directions */
        rng = rng * 1664525u + 1013904223u;
        if (B.phase == FW_GAME_OVER) b_tick(0, FW_KEY_NONE, true);
        else b_tick((uint8_t)(1u << ((rng >> 16) % 4)), FW_KEY_NONE, false);
        CHECK(B.px >= 0 && B.px < FW_BOULDER_COLS && B.py >= 0 && B.py < FW_BOULDER_ROWS);
        CHECK(B.lives >= 0 && B.lives <= FW_BOULDER_LIVES);
        CHECK(B.level >= 0 && B.level < FW_BOULDER_LEVELS);
        for (int e = 0; e < B.enemies; ++e)
            CHECK(B.enemy[e].x >= 0 && B.enemy[e].x < FW_BOULDER_COLS &&
                  B.enemy[e].y >= 0 && B.enemy[e].y < FW_BOULDER_ROWS);
    }
}

/* ------------------------------------------------------------ arcade wiring */

static void test_arcade_wiring(void){
    FwArcade a;
    char st[256];
    fw_arcade_init(&a, 128, 64, 2026);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(!fw_arcade_message(&a, 0, "G x", 3, 0));
    CHECK(!fw_arcade_message(&a, 0, "K q", 3, 0));

    CHECK(fw_arcade_message(&a, 0, "G i", 3, 0));
    CHECK(a.game == FW_ARCADE_MINESWEEPER && fw_arcade_active(&a));
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"minesweeper\"") != NULL);
    CHECK(strstr(st, "\"mines\":12") != NULL);
    CHECK(fw_arcade_message(&a, 0, "K z", 3, 0));         /* flag the cursor cell */
    fw_arcade_advance(&a, 20);
    CHECK(a.minesweeper.flags == 1);
    CHECK(fw_arcade_message(&a, 0, "K z", 3, 20));
    CHECK(fw_arcade_message(&a, 0, "K f", 3, 20));        /* unflag, then reveal */
    fw_arcade_advance(&a, 60);
    CHECK(a.minesweeper.flags == 0 && a.minesweeper.revealed > 0);
    CHECK(fw_arcade_message(&a, 0, "K e", 3, 60));        /* difficulty up */
    fw_arcade_advance(&a, 80);
    CHECK(a.minesweeper.difficulty == 1 && a.minesweeper.mines == 20);
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"difficulty\":1") != NULL);

    CHECK(fw_arcade_message(&a, 0, "G d", 3, 100));
    CHECK(a.game == FW_ARCADE_BOULDER);
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"boulder\"") != NULL);
    CHECK(strstr(st, "\"quota\":5") != NULL);
    CHECK(fw_arcade_message(&a, 0, "B 2", 3, 100));       /* hold right: dig */
    for (uint32_t t = 120; t <= 100 + 20 * 20; t += 20) fw_arcade_advance(&a, t);
    CHECK(a.boulder.phase == FW_GAME_PLAYING && a.boulder.px > 1);
    CHECK(fw_arcade_message(&a, 0, "B 0", 3, 520));
    CHECK(fw_arcade_message(&a, 0, "K n", 3, 520));       /* restart */
    fw_arcade_advance(&a, 540);
    CHECK(a.boulder.level == 0 && a.boulder.px == 1 && a.boulder.lives == FW_BOULDER_LIVES);
    CHECK(fw_arcade_message(&a, 0, "X", 1, 540));
    CHECK(!fw_arcade_active(&a));
}

int main(void){
    test_mines_first_click();
    test_mines_cursor_flag_difficulty();
    test_mines_lose_and_win();
    test_mines_chord();
    test_boulder_levels();
    test_boulder_dig_collect_exit();
    test_boulder_push_and_gravity();
    test_boulder_death_and_enemies();
    test_draw_and_soak();
    test_arcade_wiring();
    printf("test_mines_boulder: %d checks OK (FwMinesweeper %zu B, FwBoulder %zu B, "
           "FwArcade %zu B)\n",
           checks, sizeof(FwMinesweeper), sizeof(FwBoulder), sizeof(FwArcade));
    return 0;
}
