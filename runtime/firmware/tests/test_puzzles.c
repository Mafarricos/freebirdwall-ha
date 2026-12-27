/* Desktop tests for Sokoban and 2048 and their arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

/* framebuffer surface */
static FwRgb fb[128 * 64];
static void px(void *ctx, int x, int y, FwRgb c){ (void)ctx; fb[y * 128 + x] = c; }
static const FwSurface SURF = {NULL, 128, 64, px, NULL};
static int lit(void){
    int n = 0;
    for (int i = 0; i < 128 * 64; ++i) n += fb[i].r || fb[i].g || fb[i].b;
    return n;
}

static FwSokoban S;
static Fw2048 T;

static void soko_key(uint8_t key){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].key = key;
    fw_sokoban_tick(&S, &in);
}
static void soko_action(void){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].action = true;
    fw_sokoban_tick(&S, &in);
}
static uint8_t key_of(char c){
    switch (c) {
    case 'l': return FW_KEY_LEFT;
    case 'r': return FW_KEY_RIGHT;
    case 'u': return FW_KEY_UP;
    default: return FW_KEY_DOWN;
    }
}

/* One known solution per level (found by search, replayed here so the
 * levels can never silently become unsolvable). */
static const char *const SOLUTION[FW_SOKOBAN_LEVELS] = {
    "rrlldrr",
    "urdrullldlu",
    "rrrrurruddluldluullullddru",
    "urluulurdrrddrrrurdrdlruuurul",
    "lllrruullullddrudddurrrrrrrlluurrurrddluddd",
    "uullldludddrdrrrrrrrurrulluurul",
};

static void test_sokoban_levels(void){
    fw_sokoban_init(&S, 128, 64, 1);
    CHECK(S.phase == FW_GAME_PLAYING && S.level == 0 && S.boxes == 2 && S.on_target == 0);
    for (int level = 0; level < FW_SOKOBAN_LEVELS; ++level) {
        int targets = 0;
        fw_sokoban_load(&S, level);
        CHECK(S.cols <= FW_SOKOBAN_COLS && S.rows <= FW_SOKOBAN_ROWS);
        CHECK(S.boxes >= 2 && S.boxes <= FW_SOKOBAN_BOXES);
        for (int y = 0; y < S.rows; ++y)
            for (int x = 0; x < S.cols; ++x) targets += fw_sokoban_target_at(&S, x, y);
        CHECK(targets == S.boxes);                    /* one target per crate */
        CHECK(!fw_sokoban_wall_at(&S, S.px, S.py));
        CHECK(!fw_sokoban_box_at(&S, S.px, S.py));
        CHECK(!fw_sokoban_stuck(&S));
        for (const char *c = SOLUTION[level]; *c; ++c) soko_key(key_of(*c));
        CHECK(S.on_target == S.boxes);
        CHECK(S.phase == (level + 1 < FW_SOKOBAN_LEVELS ? FW_GAME_READY : FW_GAME_OVER));
        CHECK(S.moves == (int)strlen(SOLUTION[level]));
        CHECK(S.pushes > 0 && S.pushes <= S.moves);
    }
    CHECK(S.total_moves > 0 && S.total_pushes > 0);
}

static void test_sokoban_moves(void){
    int px0, py0;
    fw_sokoban_init(&S, 128, 64, 1);
    px0 = S.px; py0 = S.py;
    soko_key(FW_KEY_LEFT);                            /* free floor */
    CHECK(S.px == px0 - 1 && S.py == py0 && S.moves == 1 && S.pushes == 0);
    soko_key(FW_KEY_LEFT);                            /* wall: no move, no history */
    CHECK(S.px == px0 - 1 && S.moves == 1 && S.history_count == 1);
    soko_key(FW_KEY_UNDO);
    CHECK(S.px == px0 && S.moves == 0 && S.history_count == 0);
    soko_key(FW_KEY_UNDO);                            /* nothing to undo: no-op */
    CHECK(S.px == px0 && S.moves == 0);
    /* push a crate, then undo the push */
    soko_key(FW_KEY_RIGHT);
    CHECK(S.pushes == 1 && S.moves == 1 && fw_sokoban_box_at(&S, px0 + 2, py0));
    soko_key(FW_KEY_UNDO);
    CHECK(S.pushes == 0 && S.moves == 0 && fw_sokoban_box_at(&S, px0 + 1, py0));
    CHECK(S.px == px0 && S.py == py0);
    /* restart (key and action) resets the level */
    soko_key(FW_KEY_RIGHT);
    soko_key(FW_KEY_RESTART);
    CHECK(S.moves == 0 && S.pushes == 0 && S.px == px0 && S.history_count == 0);
    soko_key(FW_KEY_RIGHT);
    soko_action();
    CHECK(S.moves == 0 && S.px == px0);
    /* skip to the next level, but not past the last */
    soko_key(FW_KEY_ROTATE);
    CHECK(S.level == 1 && S.phase == FW_GAME_PLAYING);
    fw_sokoban_load(&S, FW_SOKOBAN_LEVELS - 1);
    soko_key(FW_KEY_ROTATE);
    CHECK(S.level == FW_SOKOBAN_LEVELS - 1);
    /* a crate pushed into a corner off target is stuck (and red) */
    fw_sokoban_load(&S, 0);
    S.box[0][0] = 1; S.box[0][1] = 1;                /* top-left corner */
    CHECK(fw_sokoban_stuck(&S));
    /* level-clear banner advances by itself and on a key */
    fw_sokoban_init(&S, 128, 64, 1);
    for (const char *c = SOLUTION[0]; *c; ++c) soko_key(key_of(*c));
    CHECK(S.phase == FW_GAME_READY);
    for (int i = 0; i < 200 && S.phase == FW_GAME_READY; ++i) soko_key(FW_KEY_NONE);
    CHECK(S.level == 1 && S.phase == FW_GAME_PLAYING);
    /* drawing lights the panel at every level, banners included */
    for (int level = 0; level < FW_SOKOBAN_LEVELS; ++level) {
        fw_sokoban_load(&S, level);
        memset(fb, 0, sizeof fb);
        fw_sokoban_draw(&S, &SURF);
        CHECK(lit() > 500);
    }
    S.phase = FW_GAME_OVER;
    memset(fb, 0, sizeof fb);
    fw_sokoban_draw(&S, &SURF);
    CHECK(lit() > 500);
}

static void tile2048_key(uint8_t key){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].key = key;
    fw_2048_tick(&T, &in);
}
static int tiles(void){
    int n = 0;
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) n += T.cell[y][x] != 0;
    return n;
}
static void set_row(int y, int a, int b, int c, int d){
    T.cell[y][0] = (uint8_t)a; T.cell[y][1] = (uint8_t)b;
    T.cell[y][2] = (uint8_t)c; T.cell[y][3] = (uint8_t)d;
}

static void test_2048_rules(void){
    fw_2048_init(&T, 128, 64, 42);
    CHECK(T.phase == FW_GAME_PLAYING && tiles() == 2 && T.score == 0 && T.best == 0);
    CHECK(T.max_exp == 1 || T.max_exp == 2);
    /* same seed, same board */
    {
        Fw2048 other;
        fw_2048_init(&other, 128, 64, 42);
        CHECK(!memcmp(T.cell, other.cell, sizeof T.cell));
    }
    /* merge once per move: 2 2 2 2 -> 4 4 (+spawn), score 8 */
    memset(T.cell, 0, sizeof T.cell);
    set_row(0, 1, 1, 1, 1);
    CHECK(fw_2048_slide(&T, -1, 0));
    CHECK(T.cell[0][0] == 2 && T.cell[0][1] == 2 && T.score == 8);
    CHECK(tiles() == 3);                              /* two merged + one spawn */
    /* no chain merge: 4 4 8 -> 8 8, not 16 */
    memset(T.cell, 0, sizeof T.cell);
    set_row(0, 2, 2, 3, 0);
    T.score = 0;
    CHECK(fw_2048_slide(&T, -1, 0));
    CHECK(T.cell[0][0] == 3 && T.cell[0][1] == 3 && T.score == 8);
    /* slide right / up / down pack against the far edge */
    memset(T.cell, 0, sizeof T.cell);
    set_row(0, 1, 0, 2, 0);
    CHECK(fw_2048_slide(&T, 1, 0));
    CHECK(T.cell[0][3] == 2 && T.cell[0][2] == 1);
    memset(T.cell, 0, sizeof T.cell);
    T.cell[0][0] = 1; T.cell[2][0] = 1;
    CHECK(fw_2048_slide(&T, 0, 1));
    CHECK(T.cell[3][0] == 2);
    memset(T.cell, 0, sizeof T.cell);
    T.cell[1][0] = 3; T.cell[3][0] = 3;
    CHECK(fw_2048_slide(&T, 0, -1));
    CHECK(T.cell[0][0] == 4);
    /* a slide that changes nothing spawns nothing and scores nothing */
    memset(T.cell, 0, sizeof T.cell);
    set_row(0, 1, 2, 3, 4);
    T.score = 100; T.moves = 7;
    CHECK(!fw_2048_slide(&T, -1, 0));
    CHECK(tiles() == 4 && T.score == 100 && T.moves == 7);
    CHECK(!fw_2048_slide(&T, 0, 0) && !fw_2048_slide(&T, 1, 1));
    /* making 2048 wins and play carries on */
    memset(T.cell, 0, sizeof T.cell);
    set_row(0, 10, 10, 0, 0);
    T.won = false;
    CHECK(fw_2048_slide(&T, -1, 0));
    CHECK(T.cell[0][0] == 11 && T.won && T.max_exp >= 11 && T.phase == FW_GAME_PLAYING);
    /* full board with no equal neighbours: game over after the last slide */
    {
        static const uint8_t full[4][4] = {{1,2,1,2},{2,1,2,1},{1,2,1,2},{2,1,2,0}};
        memcpy(T.cell, full, sizeof T.cell);
        T.phase = FW_GAME_PLAYING;
        CHECK(fw_2048_can_move(&T));
        CHECK(fw_2048_slide(&T, 1, 0));               /* spawn fills the last hole */
        CHECK(tiles() == 16);
        if (!fw_2048_can_move(&T)) CHECK(T.phase == FW_GAME_OVER);
    }
    memset(T.cell, 0, sizeof T.cell);
    {
        static const uint8_t dead[4][4] = {{1,2,1,2},{2,1,2,1},{1,2,1,2},{2,1,2,1}};
        memcpy(T.cell, dead, sizeof T.cell);
        CHECK(!fw_2048_can_move(&T));
        CHECK(!fw_2048_slide(&T, -1, 0) && !fw_2048_slide(&T, 0, 1));
    }
    /* restart keeps the session best */
    fw_2048_init(&T, 128, 64, 7);
    T.score = 500; T.best = 500;
    tile2048_key(FW_KEY_RESTART);
    CHECK(T.score == 0 && T.best == 500 && tiles() == 2 && T.phase == FW_GAME_PLAYING);
    T.score = 900;
    {
        FwGameInput in;
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].action = true;
        fw_2048_tick(&T, &in);
    }
    CHECK(T.score == 0 && T.best == 500);
    /* keys slide; drawing lights the panel, game-over banner included */
    tile2048_key(FW_KEY_LEFT);
    memset(fb, 0, sizeof fb);
    fw_2048_draw(&T, &SURF);
    CHECK(lit() > 1000);
    T.phase = FW_GAME_OVER;
    memset(fb, 0, sizeof fb);
    fw_2048_draw(&T, &SURF);
    CHECK(lit() > 1000);
    /* random soak: tiles are powers of two, score/best never go backwards */
    fw_2048_init(&T, 128, 64, 99);
    {
        uint32_t rng = 12345, best = 0;
        static const uint8_t keys[4] = {FW_KEY_LEFT, FW_KEY_RIGHT, FW_KEY_UP, FW_KEY_DOWN};
        for (int i = 0; i < 20000; ++i) {
            rng = rng * 1664525u + 1013904223u;
            if (T.phase == FW_GAME_OVER) tile2048_key(FW_KEY_RESTART);
            else tile2048_key(keys[(rng >> 16) & 3]);
            CHECK(T.best >= best);
            best = T.best;
            CHECK(T.score <= T.best || T.best == 0);
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 4; ++x) CHECK(T.cell[y][x] <= 17);
            if (T.phase == FW_GAME_OVER) CHECK(!fw_2048_can_move(&T));
        }
    }
}

static void test_arcade_wiring(void){
    FwArcade a;
    char buf[256];
    fw_arcade_init(&a, 128, 64, 5);
    CHECK(fw_arcade_join(&a, 0) == 0);
    /* Sokoban starts, steps on K, undoes on K z, status carries the level */
    CHECK(fw_arcade_message(&a, 0, "G k", 3, 0));
    CHECK(a.game == FW_ARCADE_SOKOBAN && fw_arcade_active(&a));
    CHECK(fw_arcade_message(&a, 0, "K r", 3, 0));
    CHECK(fw_arcade_advance(&a, 0));
    CHECK(a.sokoban.moves == 1 && a.sokoban.pushes == 1);
    CHECK(fw_arcade_message(&a, 0, "K z", 3, 20));
    CHECK(fw_arcade_advance(&a, 20));
    CHECK(a.sokoban.moves == 0 && a.sokoban.pushes == 0);
    fw_arcade_status(&a, 0, buf, sizeof buf);
    CHECK(strstr(buf, "\"game\":\"sokoban\"") && strstr(buf, "\"level\":1"));
    CHECK(strstr(buf, "\"levels\":6") && strstr(buf, "\"boxes\":2"));
    memset(fb, 0, sizeof fb);
    fw_arcade_draw(&a, &SURF);
    CHECK(lit() > 500);
    /* 2048 starts with two tiles; the session best survives a restart
     * through the arcade (start again) */
    CHECK(fw_arcade_message(&a, 0, "G 2", 3, 40));
    CHECK(a.game == FW_ARCADE_2048);
    a.game2048.score = 1234;
    a.game2048.best = 1234;
    CHECK(fw_arcade_advance(&a, 40));
    CHECK(a.best_2048 == 1234);
    CHECK(fw_arcade_message(&a, 0, "G 2", 3, 60));
    CHECK(a.game2048.score == 0 && a.game2048.best == 1234);
    CHECK(fw_arcade_message(&a, 0, "K l", 3, 60));
    CHECK(fw_arcade_advance(&a, 60));
    fw_arcade_status(&a, 0, buf, sizeof buf);
    CHECK(strstr(buf, "\"game\":\"2048\"") && strstr(buf, "\"best\":1234"));
    memset(fb, 0, sizeof fb);
    fw_arcade_draw(&a, &SURF);
    CHECK(lit() > 1000);
    /* rejects */
    CHECK(!fw_arcade_message(&a, 0, "G x", 3, 80));
    CHECK(!fw_arcade_message(&a, 0, "K q", 3, 80));
    CHECK(fw_arcade_message(&a, 0, "X", 1, 80));
    CHECK(!fw_arcade_active(&a));
}

int main(void){
    test_sokoban_levels();
    test_sokoban_moves();
    test_2048_rules();
    test_arcade_wiring();
    printf("%d checks\n", checks);
    return 0;
}
