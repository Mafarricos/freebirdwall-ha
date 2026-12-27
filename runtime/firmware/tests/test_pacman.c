/* Desktop tests for Pac-Man (fw_pacman) and its arcade wiring.
 * Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwPacman G;

static void tick_in(uint8_t held, uint8_t key, bool action){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].held = held;
    in.p[0].key = key;
    in.p[0].action = action;
    fw_pacman_tick(&G, &in);
}
static void ticks(int n){ while (n-- > 0) tick_in(0, FW_KEY_NONE, false); }

/* fresh game, already playing */
static void start(uint32_t seed){
    fw_pacman_init(&G, 128, 64, seed);
    tick_in(0, FW_KEY_NONE, true);
    CHECK(G.phase == FW_GAME_PLAYING);
}

/* every ghost parked in the house, so a test can stage one actor */
static void park_ghosts(void){
    for (int i = 0; i < FW_PACMAN_GHOSTS; ++i) {
        G.ghost[i].state = FW_PAC_GHOST_HOUSE;
        G.ghost[i].timer = 100000;
        G.ghost[i].x = (13 + i) * 256;
        G.ghost[i].y = 7 * 256;
    }
}

static void place_pac(int col, int row, int dir){
    G.pac_x = col * 256;
    G.pac_y = row * 256;
    G.pac_dir = G.want_dir = (int8_t)dir;
    G.pac_stopped = false;
}

static void test_maze(void){
    int dots = 0, power = 0;
    CHECK(fw_pacman_tile(0, 0) == '#' && fw_pacman_tile(15, 6) == '-');
    CHECK(fw_pacman_tile(1, 1) == 'o' && fw_pacman_tile(30, 12) == 'o');
    CHECK(fw_pacman_tile(-1, 7) == ' ' && fw_pacman_tile(32, 7) == ' ');   /* tunnel */
    CHECK(fw_pacman_tile(-1, 3) == '#' && fw_pacman_tile(3, 99) == '#');
    for (int r = 0; r < FW_PACMAN_ROWS; ++r)
        for (int c = 0; c < FW_PACMAN_COLS; ++c) {
            char t = fw_pacman_tile(c, r);
            CHECK(t == fw_pacman_tile(FW_PACMAN_COLS - 1 - c, r));        /* symmetric */
            dots += t == '.' || t == 'o';
            power += t == 'o';
        }
    CHECK(power == 4);
    CHECK(dots - 2 == FW_PACMAN_DOTS);    /* Pac-Man's two spawn cells hold no dot */
    /* every dot reachable from the spawn without the ghost-house door,
     * and no dot cell is a dead end */
    {
        static const int8_t dx[4] = {0, -1, 0, 1}, dy[4] = {-1, 0, 1, 0};
        uint8_t seen[FW_PACMAN_ROWS][FW_PACMAN_COLS];
        int queue[FW_PACMAN_ROWS * FW_PACMAN_COLS][2], head = 0, tail = 0;
        memset(seen, 0, sizeof seen);
        seen[10][15] = 1;
        queue[tail][0] = 15; queue[tail++][1] = 10;
        while (head < tail) {
            int c = queue[head][0], r = queue[head++][1];
            for (int d = 0; d < 4; ++d) {
                int nc = c + dx[d], nr = r + dy[d];
                char t;
                if (nr == 7 && nc < 0) nc = FW_PACMAN_COLS - 1;
                if (nr == 7 && nc >= FW_PACMAN_COLS) nc = 0;
                if (nc < 0 || nc >= FW_PACMAN_COLS || nr < 0 || nr >= FW_PACMAN_ROWS) continue;
                t = fw_pacman_tile(nc, nr);
                if (t == '#' || t == '-' || seen[nr][nc]) continue;
                if (nr == 7 && nc >= 12 && nc <= 19) continue;           /* the house */
                seen[nr][nc] = 1;
                queue[tail][0] = nc; queue[tail++][1] = nr;
            }
        }
        for (int r = 0; r < FW_PACMAN_ROWS; ++r)
            for (int c = 0; c < FW_PACMAN_COLS; ++c) {
                char t = fw_pacman_tile(c, r);
                int degree = 0;
                if (t != '.' && t != 'o') continue;
                CHECK(seen[r][c]);
                for (int d = 0; d < 4; ++d) {
                    int nc = c + dx[d], nr = r + dy[d];
                    char nt;
                    if (nr == 7 && nc < 0) nc = FW_PACMAN_COLS - 1;
                    if (nr == 7 && nc >= FW_PACMAN_COLS) nc = 0;
                    nt = fw_pacman_tile(nc, nr);
                    degree += nt != '#' && nt != '-';
                }
                CHECK(degree >= 2);
            }
    }
}

static void test_init_and_speeds(void){
    fw_pacman_init(&G, 128, 64, 7);
    CHECK(G.phase == FW_GAME_READY && G.lives == 3 && G.level == 1 && G.score == 0);
    CHECK(G.dots_left == FW_PACMAN_DOTS);
    CHECK(G.ghost[0].state == FW_PAC_GHOST_ACTIVE && G.ghost[0].y == 5 * 256);
    CHECK(G.ghost[1].state == FW_PAC_GHOST_LEAVING);
    CHECK(G.ghost[2].state == FW_PAC_GHOST_HOUSE && G.ghost[2].timer == 100);
    CHECK(G.ghost[3].state == FW_PAC_GHOST_HOUSE && G.ghost[3].timer == 250);
    CHECK(fw_pacman_pac_speed(1) == 32 && fw_pacman_ghost_speed(1) == 30);
    CHECK(fw_pacman_pac_speed(5) > fw_pacman_pac_speed(1));
    CHECK(fw_pacman_pac_speed(99) == 44 && fw_pacman_ghost_speed(99) == 42);
    CHECK(fw_pacman_ghost_speed(3) < fw_pacman_pac_speed(3));
    CHECK(fw_pacman_fright_ticks(1) == 350);
    CHECK(fw_pacman_fright_ticks(3) < fw_pacman_fright_ticks(1));
    CHECK(fw_pacman_fright_ticks(99) == 100);
    ticks(60);                            /* READY times out into play */
    CHECK(G.phase == FW_GAME_PLAYING);
}

static void test_move_eat_and_turns(void){
    int x0;
    start(7);
    park_ghosts();
    x0 = G.pac_x;
    ticks(16);                            /* heading left from the spawn */
    CHECK(G.pac_x < x0 - 400);
    CHECK(G.score >= 10 && G.dots_left < FW_PACMAN_DOTS);
    /* a buffered turn is taken at the next centre that allows it */
    place_pac(14, 10, FW_PAC_LEFT);
    tick_in(FW_HELD_UP, FW_KEY_NONE, false);
    CHECK(G.want_dir == FW_PAC_UP);
    ticks(12);
    CHECK(G.pac_dir == FW_PAC_UP && G.pac_y < 10 * 256);
    /* reversing is instant, even mid-cell */
    tick_in(FW_HELD_DOWN, FW_KEY_NONE, false);
    CHECK(G.pac_dir == FW_PAC_DOWN);
    /* a key press buffers a turn too */
    tick_in(0, FW_KEY_LEFT, false);
    CHECK(G.want_dir == FW_PAC_LEFT);
    /* walls stop him */
    place_pac(1, 1, FW_PAC_LEFT);
    ticks(4);
    CHECK(G.pac_stopped && G.pac_x == 256);
    tick_in(FW_HELD_RIGHT, FW_KEY_NONE, false);
    ticks(4);
    CHECK(!G.pac_stopped && G.pac_x > 256);
    /* the tunnel wraps */
    place_pac(0, 7, FW_PAC_LEFT);
    ticks(20);
    CHECK(G.pac_x > 28 * 256);
}

static void test_power_and_chain(void){
    start(7);
    park_ghosts();
    G.ghost[0].state = FW_PAC_GHOST_ACTIVE;         /* mid-corridor, heading right */
    G.ghost[0].x = 20 * 256 + 128;
    G.ghost[0].y = 5 * 256;
    G.ghost[0].dir = FW_PAC_RIGHT;
    place_pac(1, 1, FW_PAC_RIGHT);                  /* on the power pellet */
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.frightened > 300 && G.score == 50);
    CHECK(G.ghost[0].dir == FW_PAC_LEFT);           /* it turned tail */
    /* eating frightened ghosts scores the chain */
    G.ghost[0].x = G.pac_x; G.ghost[0].y = G.pac_y;
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.score == 250 && G.ghost[0].state == FW_PAC_GHOST_EYES && G.chain == 1);
    G.ghost[1].state = FW_PAC_GHOST_ACTIVE;
    G.ghost[1].x = G.pac_x; G.ghost[1].y = G.pac_y;
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.score == 650 && G.ghost[1].state == FW_PAC_GHOST_EYES && G.chain == 2);
}

static void test_death_lives_and_restart(void){
    int dots;
    start(7);
    ticks(30);
    dots = G.dots_left;
    G.ghost[0].state = FW_PAC_GHOST_ACTIVE;
    G.ghost[0].x = G.pac_x; G.ghost[0].y = G.pac_y;
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.lives == 2 && G.dying > 0);
    ticks(60);
    CHECK(G.phase == FW_GAME_READY && G.dots_left == dots);   /* dots survive a death */
    CHECK(G.pac_x == 15 * 256 && G.pac_y == 9 * 256);
    /* last life: game over, then action restarts fresh */
    tick_in(0, FW_KEY_NONE, true);
    G.lives = 1;
    G.ghost[0].state = FW_PAC_GHOST_ACTIVE;
    G.ghost[0].x = G.pac_x; G.ghost[0].y = G.pac_y;
    tick_in(0, FW_KEY_NONE, false);
    ticks(60);
    CHECK(G.phase == FW_GAME_OVER && G.lives == 0);
    tick_in(0, FW_KEY_NONE, true);
    CHECK(G.phase == FW_GAME_PLAYING && G.lives == 3 && G.score == 0 &&
          G.dots_left == FW_PACMAN_DOTS && G.level == 1);
}

static void test_release(void){
    start(7);
    for (int i = 0; i < 320; ++i) {
        G.frightened = 100;               /* nobody can kill Pac-Man meanwhile */
        place_pac(1, 12, FW_PAC_RIGHT);
        tick_in(0, FW_KEY_NONE, false);
        if (i == 110) CHECK(G.ghost[2].state != FW_PAC_GHOST_HOUSE);
    }
    CHECK(G.ghost[3].state != FW_PAC_GHOST_HOUSE);
    CHECK(G.ghost[1].state != FW_PAC_GHOST_HOUSE);
}

/* One ghost staged at an intersection in chase mode; returns its choice. */
static int ai_choice(int ghost, int pac_col, int pac_row, int pac_dir, int blinky_col){
    start(7);
    park_ghosts();
    G.mode = 1;
    G.mode_timer = 10000;
    if (ghost != 0) {
        G.ghost[0].state = FW_PAC_GHOST_ACTIVE;
        G.ghost[0].x = blinky_col * 256;
        G.ghost[0].y = 3 * 256;
        G.ghost[0].dir = FW_PAC_RIGHT;
    }
    G.ghost[ghost].state = FW_PAC_GHOST_ACTIVE;
    G.ghost[ghost].x = 13 * 256;
    G.ghost[ghost].y = 5 * 256;
    G.ghost[ghost].dir = FW_PAC_RIGHT;    /* came from the left: up or right */
    place_pac(pac_col, pac_row, pac_dir);
    tick_in(0, FW_KEY_NONE, false);
    return G.ghost[ghost].dir;
}

static void test_ghost_personalities(void){
    /* chaser heads straight at Pac-Man; ambusher aims four ahead of him,
     * which here is behind the ghost, so it turns up instead */
    CHECK(ai_choice(0, 15, 5, FW_PAC_LEFT, 13) == FW_PAC_RIGHT);
    CHECK(ai_choice(1, 15, 5, FW_PAC_LEFT, 13) == FW_PAC_UP);
    /* flanker mirrors the chaser through the point ahead of Pac-Man */
    CHECK(ai_choice(2, 18, 3, FW_PAC_RIGHT, 25) == FW_PAC_UP);
    CHECK(ai_choice(0, 18, 3, FW_PAC_RIGHT, 13) == FW_PAC_RIGHT);
    /* shy peels off to its corner when Pac-Man is close */
    CHECK(ai_choice(3, 18, 3, FW_PAC_RIGHT, 13) == FW_PAC_UP);
    /* scatter sends them to their own corners */
    start(7);
    park_ghosts();
    G.mode = 0;
    G.mode_timer = 10000;
    G.ghost[1].state = FW_PAC_GHOST_ACTIVE;
    G.ghost[1].x = 13 * 256; G.ghost[1].y = 5 * 256; G.ghost[1].dir = FW_PAC_RIGHT;
    place_pac(15, 10, FW_PAC_LEFT);
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.ghost[1].dir == FW_PAC_UP);   /* towards the top-left corner */
}

static void test_waves(void){
    start(7);
    park_ghosts();
    G.ghost[0].state = FW_PAC_GHOST_ACTIVE;
    G.ghost[0].x = 20 * 256 + 128; G.ghost[0].y = 5 * 256; G.ghost[0].dir = FW_PAC_RIGHT;
    G.mode_timer = 1;
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.mode == 1 && G.ghost[0].dir == FW_PAC_LEFT);   /* wave change reverses them */
    G.frightened = 50;
    G.mode_timer = 1;
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.mode == 1 && G.mode_index == 1);               /* frightened pauses the waves */
}

static void test_eyes_find_home(void){
    static const int8_t corners[5][2] = {{1, 1}, {30, 1}, {1, 12}, {30, 12}, {0, 7}};
    for (int k = 0; k < 5; ++k) {
        int i;
        start(7);
        park_ghosts();
        G.ghost[0].state = FW_PAC_GHOST_EYES;
        G.ghost[0].x = corners[k][0] * 256;
        G.ghost[0].y = corners[k][1] * 256;
        G.ghost[0].dir = FW_PAC_RIGHT;
        for (i = 0; i < 600 && G.ghost[0].state != FW_PAC_GHOST_ACTIVE; ++i)
            tick_in(0, FW_KEY_NONE, false);
        CHECK(G.ghost[0].state == FW_PAC_GHOST_ACTIVE);    /* home, revived, back out */
    }
}

static void test_level_fruit_and_extra_life(void){
    start(7);
    park_ghosts();
    memset(G.dots, 0, sizeof G.dots);
    G.dots[10] = 1u << 14;
    G.dots_left = 1;
    place_pac(14, 10, FW_PAC_LEFT);
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.level == 2 && G.dots_left == FW_PACMAN_DOTS && G.phase == FW_GAME_READY);
    /* fruit at 70 dots, worth 100 x level */
    start(7);
    park_ghosts();
    memset(G.dots, 0, sizeof G.dots);
    G.dots[10] = 1u << 14;
    G.dots_left = FW_PACMAN_DOTS - 69;
    place_pac(14, 10, FW_PAC_LEFT);
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.fruit_timer > 0);
    place_pac(15, 10, FW_PAC_LEFT);
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.fruit_timer == 0 && G.score == 110);
    /* extra life at 10000, once */
    G.score = 9990;
    memset(G.dots, 0, sizeof G.dots);
    G.dots[10] = 1u << 14;
    G.dots_left = 50;
    place_pac(14, 10, FW_PAC_LEFT);
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.lives == 4 && G.extra_life);
    G.dots[10] = 1u << 14;
    place_pac(14, 10, FW_PAC_LEFT);
    tick_in(0, FW_KEY_NONE, false);
    CHECK(G.lives == 4);
}

static uint8_t pixels[64][128][3];
static void put_pixel(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    pixels[y][x][0] = c.r; pixels[y][x][1] = c.g; pixels[y][x][2] = c.b;
}

static void test_draw(void){
    FwSurface s = {NULL, 128, 64, put_pixel, NULL};
    int yellow = 0, blue = 0, red = 0;
    start(7);
    memset(pixels, 0, sizeof pixels);
    fw_pacman_draw(&G, &s);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x) {
            yellow += pixels[y][x][0] > 200 && pixels[y][x][1] > 180 && pixels[y][x][2] < 80;
            blue += pixels[y][x][2] > 150 && pixels[y][x][0] < 120;
            red += pixels[y][x][0] > 200 && pixels[y][x][1] < 100 && pixels[y][x][2] < 100;
        }
    CHECK(yellow > 10);                   /* Pac-Man and the lives */
    CHECK(blue > 100);                    /* the maze walls */
    CHECK(red > 5);                       /* the chaser */
    G.frightened = 200;
    G.ghost[1].state = FW_PAC_GHOST_EYES;
    G.fruit_timer = 100;
    fw_pacman_draw(&G, &s);               /* frightened, eyes and fruit draw too */
    G.dying = 25;
    fw_pacman_draw(&G, &s);
    G.phase = FW_GAME_OVER;
    fw_pacman_draw(&G, &s);
}

static void test_soak_and_determinism(void){
    static FwPacman other;
    uint32_t rng = 12345;
    uint8_t held = 0;
    start(99);
    fw_pacman_init(&other, 128, 64, 99);
    {
        FwGameInput in;
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].action = true;
        fw_pacman_tick(&other, &in);
    }
    for (int i = 0; i < 30000; ++i) {
        FwGameInput in;
        int col, row, counted = 0;
        if (i % 17 == 0) {
            rng = rng * 1664525u + 1013904223u;
            held = (uint8_t)(1u << ((rng >> 16) % 4));
        }
        memset(&in, 0, sizeof in);
        in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
        in.p[0].held = held;
        in.p[0].action = G.phase == FW_GAME_OVER;
        fw_pacman_tick(&G, &in);
        in.p[0].action = other.phase == FW_GAME_OVER;
        fw_pacman_tick(&other, &in);
        col = (int)((G.pac_x + 128) >> 8);
        row = (int)((G.pac_y + 128) >> 8);
        CHECK(fw_pacman_tile(col, row) != '#');
        CHECK(G.lives >= 0 && G.lives <= 5 && G.frightened >= 0 && G.dots_left >= 0);
        for (int k = 0; k < FW_PACMAN_GHOSTS; ++k) {
            int gc = (int)((G.ghost[k].x + 128) >> 8), gr = (int)((G.ghost[k].y + 128) >> 8);
            CHECK(fw_pacman_tile(gc, gr) != '#');
        }
        if (i % 500 == 0) {
            for (int r = 0; r < FW_PACMAN_ROWS; ++r)
                for (int c = 0; c < FW_PACMAN_COLS; ++c)
                    counted += (int)((G.dots[r] >> c) & 1u);
            CHECK(counted == G.dots_left);
        }
    }
    CHECK(G.score == other.score && G.lives == other.lives && G.level == other.level);
    CHECK(G.pac_x == other.pac_x && G.pac_y == other.pac_y && G.dots_left == other.dots_left);
    for (int k = 0; k < FW_PACMAN_GHOSTS; ++k)
        CHECK(G.ghost[k].x == other.ghost[k].x && G.ghost[k].y == other.ghost[k].y);
}

static void test_arcade_wiring(void){
    static FwArcade a;
    char buf[160];
    fw_arcade_init(&a, 128, 64, 42);
    CHECK(fw_arcade_join(&a, 1000) == 0);
    CHECK(!fw_arcade_message(&a, 0, "G x", 3, 1000));
    CHECK(fw_arcade_message(&a, 0, "G c", 3, 1000));
    CHECK(a.game == FW_ARCADE_PACMAN && fw_arcade_active(&a));
    fw_arcade_status(&a, 0, buf, sizeof buf);
    CHECK(strstr(buf, "\"game\":\"pacman\"") && strstr(buf, "\"lives\":3") &&
          strstr(buf, "\"level\":1") && strstr(buf, "\"score\":0"));
    CHECK(fw_arcade_message(&a, 0, "B 4", 3, 1100));       /* D-pad held up */
    CHECK(fw_arcade_advance(&a, 1200));
    CHECK(a.pacman.phase == FW_GAME_PLAYING && a.pacman.want_dir == FW_PAC_UP);
    CHECK(fw_arcade_message(&a, 0, "B 0", 3, 1200));
    CHECK(fw_arcade_message(&a, 0, "K l", 3, 1200));       /* key press queues too */
    CHECK(fw_arcade_advance(&a, 1400));
    CHECK(a.pacman.want_dir == FW_PAC_LEFT);
    CHECK(fw_arcade_message(&a, 0, "X", 1, 1400));
    CHECK(!fw_arcade_active(&a));
}

int main(void){
    test_maze();
    test_init_and_speeds();
    test_move_eat_and_turns();
    test_power_and_chain();
    test_death_lives_and_restart();
    test_release();
    test_ghost_personalities();
    test_waves();
    test_eyes_find_home();
    test_level_fruit_and_extra_life();
    test_draw();
    test_soak_and_determinism();
    test_arcade_wiring();
    printf("%d checks, FwPacman %d bytes, FwArcade %d bytes",
           checks, (int)sizeof(FwPacman), (int)sizeof(FwArcade));
    return 0;
}
