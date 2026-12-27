/* Pac-Man: a 32x14 maze of 4 px cells under an 8 px HUD strip, a side
 * tunnel, a ghost house and four ghosts with the classic personalities.
 * Positions in 1/256 cell, turns on cell centres, fixed 20 ms ticks.
 * Sprites are drawn procedurally for this project. No allocation: the
 * maze and the eyes' way home are string/table constants in flash and
 * the dots are one 32-bit mask a row. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define DEATH_WAIT 50                 /* death animation, then READY again */
#define LEVEL_WAIT 75
#define FRUIT_TICKS 450               /* 9 s */
#define EYES_SPEED 64                 /* 1/4 cell a tick */
#define HOUSE_COL 15                  /* door / exit column (door is 15-16) */
#define DOOR_ROW 6
#define EXIT_ROW 5                    /* corridor above the door */
#define SPAWN_COL 15
#define SPAWN_ROW 9
#define FRUIT_ROW 10

static const char *const MAZE[FW_PACMAN_ROWS] = {
    "################################",
    "#o..........###..###..........o#",
    "#.####.####.###..###.####.####.#",
    "#......##..............##......#",
    "#.##.####.###.####.###.####.##.#",
    "#.##........................##.#",
    "#.####.###.####--####.###.####.#",
    "      .....#        #.....      ",
    "#.####.###.##########.###.####.#",
    "#......###............###......#",
    "#.####.####.##....##.####.####.#",
    "#.####.####.###..###.####.####.#",
    "#o..........###..###..........o#",
    "################################",
};

/* Steps from each corridor cell to the ghost-house door (255 = wall),
 * so eaten ghosts' eyes always find the shortest way home without a
 * search (or a scratch buffer) at run time. The host tests check that
 * every corridor cell has a neighbour one step closer. */
static const uint8_t HOUSE_DIST[FW_PACMAN_ROWS][FW_PACMAN_COLS] = {
    {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
    {255, 19, 18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 255, 255, 255, 9, 9, 255, 255, 255, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 255},
    {255, 18, 255, 255, 255, 255, 15, 255, 255, 255, 255, 8, 255, 255, 255, 8, 8, 255, 255, 255, 8, 255, 255, 255, 255, 15, 255, 255, 255, 255, 18, 255},
    {255, 17, 16, 15, 14, 15, 16, 255, 255, 9, 8, 7, 6, 5, 6, 7, 7, 6, 5, 6, 7, 8, 9, 255, 255, 16, 15, 14, 15, 16, 17, 255},
    {255, 18, 255, 255, 13, 255, 255, 255, 255, 8, 255, 255, 255, 4, 255, 255, 255, 255, 4, 255, 255, 255, 8, 255, 255, 255, 255, 13, 255, 255, 18, 255},
    {255, 19, 255, 255, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 255, 255, 19, 255},
    {255, 18, 255, 255, 255, 255, 11, 255, 255, 255, 7, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 7, 255, 255, 255, 11, 255, 255, 255, 255, 18, 255},
    {18, 17, 16, 15, 14, 13, 12, 11, 10, 9, 8, 255, 4, 3, 2, 1, 1, 2, 3, 4, 255, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18},
    {255, 18, 255, 255, 255, 255, 13, 255, 255, 255, 9, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 9, 255, 255, 255, 13, 255, 255, 255, 255, 18, 255},
    {255, 19, 18, 17, 16, 15, 14, 255, 255, 255, 10, 11, 12, 13, 14, 15, 15, 14, 13, 12, 11, 10, 255, 255, 255, 14, 15, 16, 17, 18, 19, 255},
    {255, 20, 255, 255, 255, 255, 15, 255, 255, 255, 255, 12, 255, 255, 15, 16, 16, 15, 255, 255, 12, 255, 255, 255, 255, 15, 255, 255, 255, 255, 20, 255},
    {255, 21, 255, 255, 255, 255, 16, 255, 255, 255, 255, 13, 255, 255, 255, 17, 17, 255, 255, 255, 13, 255, 255, 255, 255, 16, 255, 255, 255, 255, 21, 255},
    {255, 22, 21, 20, 19, 18, 17, 18, 17, 16, 15, 14, 255, 255, 255, 18, 18, 255, 255, 255, 14, 15, 16, 17, 18, 17, 18, 19, 20, 21, 22, 255},
    {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
};

static const int8_t DX[4] = {0, -1, 0, 1};    /* UP LEFT DOWN RIGHT */
static const int8_t DY[4] = {-1, 0, 1, 0};
static const FwRgb GHOST_COLOR[FW_PACMAN_GHOSTS] = {
    {255, 40, 40}, {255, 150, 200}, {60, 220, 230}, {255, 160, 60},
};
static const int8_t SCATTER[FW_PACMAN_GHOSTS][2] = {
    {30, 1}, {1, 1}, {30, 12}, {1, 12},       /* chaser, ambusher, flanker, shy */
};
static const FwRgb WALL = {10, 10, 90}, WALL_EDGE = {70, 90, 255};
static const FwRgb DOT = {255, 220, 170}, PAC = {255, 230, 0};
static const FwRgb HUD = {150, 150, 150}, BANNER = {255, 200, 0};
static const FwRgb FRIGHT = {40, 40, 220}, FRIGHT_FLASH = {240, 240, 240};
static const FwRgb DOOR = {255, 170, 200};

char fw_pacman_tile(int col, int row){
    if (row == 7 && (col < 0 || col >= FW_PACMAN_COLS)) return ' ';   /* tunnel mouths */
    if (col < 0 || col >= FW_PACMAN_COLS || row < 0 || row >= FW_PACMAN_ROWS) return '#';
    return MAZE[row][col];
}

int fw_pacman_pac_speed(int level){
    int s = 30 + 2 * level;                   /* level 1: 32/256 cell a tick, 6.25 cells/s */
    return s > 44 ? 44 : s;
}

int fw_pacman_ghost_speed(int level){
    int s = 28 + 2 * level;                   /* a shade slower than Pac-Man */
    return s > 42 ? 42 : s;
}

int fw_pacman_fright_ticks(int level){
    int t = 400 - 50 * level;                 /* level 1: 7 s */
    return t < 100 ? 100 : t;
}

static int cell_of(int32_t pos){              /* nearest cell centre */
    int32_t v = pos + 128;
    return (int)(v >= 0 ? v >> 8 : -((-v + 255) >> 8));
}

static bool in_house(int col, int row){
    return row == 7 && col >= 12 && col <= 19;
}

/* Can an actor in this state enter the cell? Pac-Man passes -1. */
static bool passable(int col, int row, int ghost_state){
    char t;
    if (row == 7 && (col < 0 || col >= FW_PACMAN_COLS)) return true;   /* tunnel wrap */
    t = fw_pacman_tile(col, row);
    if (t == '#') return false;
    if (t == '-' || in_house(col, row))
        return ghost_state == FW_PAC_GHOST_LEAVING || ghost_state == FW_PAC_GHOST_EYES ||
               ghost_state == FW_PAC_GHOST_ENTERING;
    return true;
}

static void add_score(FwPacman *g, uint32_t points){
    g->score += points;
    if (!g->extra_life && g->score >= FW_PACMAN_EXTRA_LIFE) {
        g->extra_life = true;
        if (g->lives < 5) ++g->lives;
    }
}

static void reset_positions(FwPacman *g){
    static const int8_t house_col[FW_PACMAN_GHOSTS] = {15, 15, 13, 18};
    static const int release[FW_PACMAN_GHOSTS] = {0, 0, 100, 250};
    int cut = 25 * (g->level - 1);
    g->pac_x = SPAWN_COL * 256;
    g->pac_y = SPAWN_ROW * 256;
    g->pac_dir = g->want_dir = FW_PAC_LEFT;
    g->pac_stopped = false;
    for (int i = 0; i < FW_PACMAN_GHOSTS; ++i) {
        FwPacGhost *gh = &g->ghost[i];
        gh->x = house_col[i] * 256;
        gh->y = 7 * 256;
        gh->timer = release[i] > cut ? release[i] - cut : 0;
        if (i == 0) {                         /* the chaser starts outside */
            gh->y = EXIT_ROW * 256;
            gh->dir = FW_PAC_LEFT;
            gh->state = FW_PAC_GHOST_ACTIVE;
        } else {
            gh->dir = house_col[i] < HOUSE_COL ? FW_PAC_RIGHT : FW_PAC_LEFT;
            gh->state = gh->timer ? FW_PAC_GHOST_HOUSE : FW_PAC_GHOST_LEAVING;
        }
    }
    g->frightened = 0;
    g->chain = 0;
    g->mode = 0;                              /* scatter first, as in the arcade */
    g->mode_index = 0;
    g->mode_timer = g->level >= 3 ? 250 : 350;
    g->dying = 0;
    g->fruit_timer = 0;
}

static void fill_dots(FwPacman *g){
    g->dots_left = 0;
    for (int r = 0; r < FW_PACMAN_ROWS; ++r) {
        uint32_t mask = 0;
        for (int c = 0; c < FW_PACMAN_COLS; ++c)
            if (MAZE[r][c] == '.' || MAZE[r][c] == 'o') mask |= 1u << c;
        g->dots[r] = mask;
    }
    g->dots[SPAWN_ROW] &= ~(3u << SPAWN_COL); /* Pac-Man / fruit stand here */
    for (int r = 0; r < FW_PACMAN_ROWS; ++r)
        for (int c = 0; c < FW_PACMAN_COLS; ++c)
            g->dots_left += (int)((g->dots[r] >> c) & 1u);
    g->fruit_shown = 0;
}

void fw_pacman_init(FwPacman *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
    g->lives = FW_PACMAN_LIVES;
    g->level = 1;
    fill_dots(g);
    reset_positions(g);
}

/* ------------------------------------------------------------ movement */

/* Distance from pos to the next cell centre along dir (1..256). */
static int to_centre(int32_t x, int32_t y, int dir){
    int32_t along = (dir == FW_PAC_LEFT || dir == FW_PAC_RIGHT) ? x : y;
    int off = (int)((along % 256 + 256) % 256);
    if (dir == FW_PAC_RIGHT || dir == FW_PAC_DOWN) return off ? 256 - off : 256;
    return off ? off : 256;
}

static void wrap(int32_t *x){
    if (*x < -128) *x += FW_PACMAN_COLS * 256;
    else if (*x > (FW_PACMAN_COLS - 1) * 256 + 128) *x -= FW_PACMAN_COLS * 256;
}

static bool at_centre(int32_t x, int32_t y){ return x % 256 == 0 && y % 256 == 0; }

/* Where a ghost is heading this tick. */
static void ghost_target(const FwPacman *g, int i, int *tx, int *ty){
    const FwPacGhost *gh = &g->ghost[i];
    int px = cell_of(g->pac_x), py = cell_of(g->pac_y);
    if (gh->state == FW_PAC_GHOST_LEAVING) { *tx = HOUSE_COL; *ty = EXIT_ROW; return; }
    if (gh->state == FW_PAC_GHOST_ENTERING) { *tx = HOUSE_COL; *ty = 7; return; }
    if (g->mode == 0 && !(i == 0 && g->dots_left <= 20)) {   /* scatter (chaser stays keen late) */
        *tx = SCATTER[i][0];
        *ty = SCATTER[i][1];
        return;
    }
    switch (i) {
    case 0:                                   /* chaser: straight at Pac-Man */
        *tx = px; *ty = py;
        break;
    case 1:                                   /* ambusher: four cells ahead of him */
        *tx = px + 4 * DX[g->pac_dir]; *ty = py + 4 * DY[g->pac_dir];
        break;
    case 2: {                                 /* flanker: mirror of the chaser through
                                                 the point two cells ahead of Pac-Man */
        int vx = px + 2 * DX[g->pac_dir], vy = py + 2 * DY[g->pac_dir];
        *tx = 2 * vx - cell_of(g->ghost[0].x);
        *ty = 2 * vy - cell_of(g->ghost[0].y);
        break;
    }
    default: {                                /* shy: chase from afar, peel off up close */
        int dx = cell_of(gh->x) - px, dy = cell_of(gh->y) - py;
        if (dx * dx + dy * dy > 64) { *tx = px; *ty = py; }
        else { *tx = SCATTER[i][0]; *ty = SCATTER[i][1]; }
        break;
    }
    }
}

/* Picks the ghost's heading on a cell centre: the passable neighbour
 * (never back the way it came, unless that is the only way) closest to
 * its target; frightened ghosts choose at random, eyes follow the
 * distance table home. Handles house door transitions. */
static void ghost_decide(FwPacman *g, int i){
    FwPacGhost *gh = &g->ghost[i];
    int col = cell_of(gh->x), row = cell_of(gh->y);
    int back = (gh->dir + 2) % 4;
    int options[4], n = 0;
    if (gh->state == FW_PAC_GHOST_EYES && fw_pacman_tile(col, row) == '-') {
        gh->state = FW_PAC_GHOST_ENTERING;
    }
    if (gh->state == FW_PAC_GHOST_ENTERING && col == HOUSE_COL && row == 7) {
        gh->state = FW_PAC_GHOST_LEAVING;     /* revived: straight back out */
        gh->dir = FW_PAC_UP;
        return;
    }
    if (gh->state == FW_PAC_GHOST_LEAVING && col == HOUSE_COL && row == EXIT_ROW) {
        gh->state = FW_PAC_GHOST_ACTIVE;
        gh->dir = FW_PAC_LEFT;
        return;
    }
    for (int d = 0; d < 4; ++d)
        if (d != back && passable(col + DX[d], row + DY[d], gh->state)) options[n++] = d;
    if (!n) { gh->dir = (int8_t)back; return; }
    if (gh->state == FW_PAC_GHOST_ACTIVE && g->frightened > 0) {
        gh->dir = (int8_t)options[game_rand(&g->rng) % (uint32_t)n];
        return;
    }
    if (gh->state == FW_PAC_GHOST_EYES) {
        int best = 256, pick = options[0];
        for (int k = 0; k < n; ++k) {
            int nc = (col + DX[options[k]] + FW_PACMAN_COLS) % FW_PACMAN_COLS;
            int dist = HOUSE_DIST[row + DY[options[k]]][nc];
            if (dist < best) { best = dist; pick = options[k]; }
        }
        gh->dir = (int8_t)pick;
        return;
    }
    {
        int tx, ty, best = 1 << 30, pick = options[0];
        ghost_target(g, i, &tx, &ty);
        for (int k = 0; k < n; ++k) {         /* options are in preference order */
            int dx = col + DX[options[k]] - tx, dy = row + DY[options[k]] - ty;
            int dist = dx * dx + dy * dy;
            if (dist < best) { best = dist; pick = options[k]; }
        }
        gh->dir = (int8_t)pick;
    }
}

static int ghost_speed(const FwPacman *g, int i){
    const FwPacGhost *gh = &g->ghost[i];
    int s;
    if (gh->state == FW_PAC_GHOST_EYES || gh->state == FW_PAC_GHOST_ENTERING) return EYES_SPEED;
    if (gh->state == FW_PAC_GHOST_ACTIVE && g->frightened > 0) {
        s = 16 + 2 * g->level;
        return s > 26 ? 26 : s;
    }
    s = fw_pacman_ghost_speed(g->level) + (i == 0 ? 1 : i == 3 ? -1 : 0);
    if (i == 0 && g->dots_left <= 20) s += 2;         /* the chaser quickens late */
    if (cell_of(gh->y) == 7 && (cell_of(gh->x) < 6 || cell_of(gh->x) > 25))
        s = s * 2 / 3;                                /* ghosts crawl in the tunnel */
    return s;
}

static void move_ghost(FwPacman *g, int i){
    FwPacGhost *gh = &g->ghost[i];
    int left = ghost_speed(g, i);
    while (left > 0) {
        int step;
        if (at_centre(gh->x, gh->y)) ghost_decide(g, i);
        step = to_centre(gh->x, gh->y, gh->dir);
        if (step > left) step = left;
        gh->x += DX[gh->dir] * step;
        gh->y += DY[gh->dir] * step;
        wrap(&gh->x);
        left -= step;
    }
}

/* Eats what is under Pac-Man on a cell centre. */
static void pac_eat(FwPacman *g){
    int col = cell_of(g->pac_x), row = cell_of(g->pac_y);
    int eaten;
    if (col < 0 || col >= FW_PACMAN_COLS || row < 0 || row >= FW_PACMAN_ROWS) return;
    if (g->fruit_timer > 0 && row == FRUIT_ROW && (col == SPAWN_COL || col == SPAWN_COL + 1)) {
        int points = 100 * g->level;
        add_score(g, (uint32_t)(points > 1000 ? 1000 : points));
        g->fruit_timer = 0;
    }
    if (!(g->dots[row] & (1u << col))) return;
    g->dots[row] &= ~(1u << col);
    --g->dots_left;
    if (MAZE[row][col] == 'o') {
        add_score(g, 50);
        g->frightened = fw_pacman_fright_ticks(g->level);
        g->chain = 0;
        for (int i = 0; i < FW_PACMAN_GHOSTS; ++i)
            if (g->ghost[i].state == FW_PAC_GHOST_ACTIVE)
                g->ghost[i].dir = (int8_t)((g->ghost[i].dir + 2) % 4);   /* they turn tail */
    } else {
        add_score(g, 10);
    }
    eaten = FW_PACMAN_DOTS - g->dots_left;
    if ((eaten == 70 || eaten == 140) && g->fruit_shown < 2) {
        ++g->fruit_shown;
        g->fruit_timer = FRUIT_TICKS;
    }
}

static void move_pac(FwPacman *g){
    int left = fw_pacman_pac_speed(g->level);
    while (left > 0) {
        int col, row, step;
        if (at_centre(g->pac_x, g->pac_y)) {
            col = cell_of(g->pac_x);
            row = cell_of(g->pac_y);
            pac_eat(g);
            if (passable(col + DX[g->want_dir], row + DY[g->want_dir], -1))
                g->pac_dir = g->want_dir;
            g->pac_stopped = !passable(col + DX[g->pac_dir], row + DY[g->pac_dir], -1);
            if (g->pac_stopped) return;
        }
        step = to_centre(g->pac_x, g->pac_y, g->pac_dir);
        if (step > left) step = left;
        g->pac_x += DX[g->pac_dir] * step;
        g->pac_y += DY[g->pac_dir] * step;
        wrap(&g->pac_x);
        left -= step;
    }
}

/* Scatter/chase waves; frightened time does not count against them. */
static void advance_mode(FwPacman *g){
    static const int waves[6] = {350, 1000, 350, 1000, 250, 0};   /* 0 = chase for good */
    if (g->frightened > 0 || g->mode_index >= 5) return;
    if (--g->mode_timer > 0) return;
    ++g->mode_index;
    g->mode = g->mode_index % 2;
    g->mode_timer = waves[g->mode_index];
    if (g->level >= 3 && g->mode == 0) g->mode_timer = 250;
    for (int i = 0; i < FW_PACMAN_GHOSTS; ++i)
        if (g->ghost[i].state == FW_PAC_GHOST_ACTIVE)
            g->ghost[i].dir = (int8_t)((g->ghost[i].dir + 2) % 4);
}

static bool touching(const FwPacman *g, const FwPacGhost *gh){
    int32_t dx = g->pac_x - gh->x, dy = g->pac_y - gh->y;
    if (dx > FW_PACMAN_COLS * 128) dx -= FW_PACMAN_COLS * 256;        /* tunnel wrap */
    if (dx < -FW_PACMAN_COLS * 128) dx += FW_PACMAN_COLS * 256;
    return dx * dx + dy * dy < 128 * 128;
}

void fw_pacman_tick(FwPacman *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    uint8_t held = (uint8_t)(p->held & (FW_HELD_LEFT | FW_HELD_RIGHT | FW_HELD_UP | FW_HELD_DOWN));
    uint8_t pressed = (uint8_t)(held & ~g->prev_held);
    int want = -1;
    ++g->ticks;
    /* a held D-pad direction is the joystick; a key press also buffers a turn */
    if (pressed & FW_HELD_LEFT) want = FW_PAC_LEFT;
    else if (pressed & FW_HELD_RIGHT) want = FW_PAC_RIGHT;
    else if (pressed & FW_HELD_UP) want = FW_PAC_UP;
    else if (pressed & FW_HELD_DOWN) want = FW_PAC_DOWN;
    else if (held == FW_HELD_LEFT) want = FW_PAC_LEFT;
    else if (held == FW_HELD_RIGHT) want = FW_PAC_RIGHT;
    else if (held == FW_HELD_UP) want = FW_PAC_UP;
    else if (held == FW_HELD_DOWN) want = FW_PAC_DOWN;
    switch (p->key) {
    case FW_KEY_LEFT: want = FW_PAC_LEFT; break;
    case FW_KEY_RIGHT: want = FW_PAC_RIGHT; break;
    case FW_KEY_UP: want = FW_PAC_UP; break;
    case FW_KEY_DOWN: want = FW_PAC_DOWN; break;
    default: break;
    }
    g->prev_held = held;
    if (want >= 0) {
        g->want_dir = (int8_t)want;
        if (want == (g->pac_dir + 2) % 4) {          /* reversing is instant */
            g->pac_dir = (int8_t)want;
            g->pac_stopped = false;
        }
    }
    switch (g->phase) {
    case FW_GAME_READY:
        if (p->action || p->key != FW_KEY_NONE || held || --g->wait <= 0)
            g->phase = FW_GAME_PLAYING;
        return;
    case FW_GAME_OVER:
        if (p->action || p->key != FW_KEY_NONE) {
            uint32_t rng = g->rng;
            fw_pacman_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;               /* straight back in */
        }
        return;
    case FW_GAME_PLAYING:
        break;
    }
    if (g->dying > 0) {
        if (--g->dying == 0) {
            if (g->lives > 0) {
                reset_positions(g);
                g->phase = FW_GAME_READY;
                g->wait = READY_WAIT;
            } else {
                g->phase = FW_GAME_OVER;
            }
        }
        return;
    }
    advance_mode(g);
    if (g->frightened > 0) --g->frightened;
    if (g->fruit_timer > 0) --g->fruit_timer;
    move_pac(g);
    if (g->dots_left == 0) {                          /* level cleared */
        ++g->level;
        fill_dots(g);
        reset_positions(g);
        g->phase = FW_GAME_READY;
        g->wait = LEVEL_WAIT;
        return;
    }
    for (int i = 0; i < FW_PACMAN_GHOSTS; ++i) {
        FwPacGhost *gh = &g->ghost[i];
        if (gh->state == FW_PAC_GHOST_HOUSE) {
            if (--gh->timer <= 0) gh->state = FW_PAC_GHOST_LEAVING;
            continue;
        }
        move_ghost(g, i);
    }
    for (int i = 0; i < FW_PACMAN_GHOSTS; ++i) {
        FwPacGhost *gh = &g->ghost[i];
        if (gh->state != FW_PAC_GHOST_ACTIVE || !touching(g, gh)) continue;
        if (g->frightened > 0) {
            add_score(g, (uint32_t)(200 << g->chain));   /* 200 400 800 1600 */
            if (g->chain < 3) ++g->chain;
            gh->state = FW_PAC_GHOST_EYES;
        } else {
            --g->lives;
            g->dying = DEATH_WAIT;
            g->frightened = 0;
            break;
        }
    }
}

/* ------------------------------------------------------------ drawing */

static int px_of(int32_t pos){ return (int)(pos / 64) + 1; }   /* cell centre, panel px */

static void draw_pac(const FwPacman *g, const FwSurface *s){
    int cx = px_of(g->pac_x), cy = FW_PACMAN_TOP + px_of(g->pac_y);
    int mouth = g->pac_stopped ? 1 : (int)((g->ticks / 4) % 4);   /* 0 shut .. 2 wide */
    int open = mouth == 2 ? 2 : mouth == 3 ? 1 : mouth;                            /* wedge half-angle, px */
    if (g->dying > 0) open = 3 - g->dying * 3 / DEATH_WAIT + 3;   /* the wedge swallows him */
    for (int dy = -3; dy <= 3; ++dy)
        for (int dx = -3; dx <= 3; ++dx) {
            int along, across;
            if (dx * dx + dy * dy > 10) continue;
            along = dx * DX[g->pac_dir] + dy * DY[g->pac_dir];
            across = dx * DY[g->pac_dir] - dy * DX[g->pac_dir];
            if (along > 0 && (across < 0 ? -across : across) <= open - along + 1) continue;
            fw_fill_rect(s, cx + dx, cy + dy, 1, 1, PAC);
        }
}

static void draw_ghost(const FwPacman *g, const FwSurface *s, int i){
    const FwPacGhost *gh = &g->ghost[i];
    int cx = px_of(gh->x), cy = FW_PACMAN_TOP + px_of(gh->y);
    bool fright = gh->state == FW_PAC_GHOST_ACTIVE && g->frightened > 0;
    bool eyes_only = gh->state == FW_PAC_GHOST_EYES || gh->state == FW_PAC_GHOST_ENTERING;
    FwRgb body = fright ? (g->frightened < 75 && (g->ticks / 10) % 2 ? FRIGHT_FLASH : FRIGHT)
                        : GHOST_COLOR[i];
    if (gh->state == FW_PAC_GHOST_HOUSE) cy += (int)((g->ticks / 12 + (uint32_t)i) % 2) ? 1 : -1;
    if (!eyes_only)
        for (int dy = -3; dy <= 3; ++dy)
            for (int dx = -3; dx <= 3; ++dx) {
                if (dy < 0 && dx * dx + dy * dy > 10) continue;              /* dome */
                if (dy == 3 && ((dx + 3 + (int)(g->ticks / 6)) % 2)) continue; /* skirt */
                fw_fill_rect(s, cx + dx, cy + dy, 1, 1, body);
            }
    if (fright) {                         /* pale face: two eyes and a wavy mouth */
        FwRgb face = g->frightened < 75 && (g->ticks / 10) % 2 ? (FwRgb){255, 60, 60}
                                                                : (FwRgb){255, 220, 200};
        fw_fill_rect(s, cx - 2, cy - 1, 1, 1, face);
        fw_fill_rect(s, cx + 1, cy - 1, 1, 1, face);
        for (int dx = -2; dx <= 2; ++dx)
            fw_fill_rect(s, cx + dx, cy + 1 + ((dx & 1) ? 1 : 0), 1, 1, face);
        return;
    }
    for (int e = 0; e < 2; ++e) {         /* eyes look where the ghost goes */
        int ex = cx + (e ? 1 : -2) + DX[gh->dir];
        int ey = cy - 2 + DY[gh->dir];
        fw_fill_rect(s, ex, ey, 2, 2, (FwRgb){255, 255, 255});
        fw_fill_rect(s, ex + (DX[gh->dir] > 0 ? 1 : 0), ey + (DY[gh->dir] > 0 ? 1 : 0),
                     1, 1, (FwRgb){40, 40, 255});
    }
}

static void draw_fruit(const FwPacman *g, const FwSurface *s){
    static const FwRgb colors[4] = {{255, 40, 60}, {255, 120, 160}, {255, 160, 40}, {120, 230, 80}};
    FwRgb c = colors[(g->level - 1) % 4];
    int cx = SPAWN_COL * FW_PACMAN_CELL + 3, cy = FW_PACMAN_TOP + FRUIT_ROW * FW_PACMAN_CELL + 1;
    fw_fill_rect(s, cx + 1, cy - 2, 1, 2, (FwRgb){80, 200, 80});      /* stem */
    fw_fill_rect(s, cx - 2, cy, 3, 3, c);                             /* two cherries */
    fw_fill_rect(s, cx + 1, cy + 1, 3, 3, c);
    fw_fill_rect(s, cx - 2, cy, 1, 1, (FwRgb){255, 255, 255});
}

void fw_pacman_draw(const FwPacman *g, const FwSurface *s){
    char text[24];
    fw_clear(s);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "L%d", g->level);
    fw_text_draw(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 0, text, HUD, 1);
    for (int i = 0; i < g->lives && i < 5; ++i) {     /* lives as little Pac-Men */
        int cx = g->width - 4 - i * 8;
        fw_fill_rect(s, cx - 2, 2, 4, 4, PAC);
        fw_fill_rect(s, cx - 2, 2, 1, 1, (FwRgb){0, 0, 0});
        fw_fill_rect(s, cx - 2, 5, 1, 1, (FwRgb){0, 0, 0});
        fw_fill_rect(s, cx + 1, 3, 1, 2, (FwRgb){0, 0, 0});
    }
    for (int r = 0; r < FW_PACMAN_ROWS; ++r) {        /* walls: dark runs, bright edges */
        int c = 0;
        while (c < FW_PACMAN_COLS) {
            int start;
            if (MAZE[r][c] != '#') { ++c; continue; }
            start = c;
            while (c < FW_PACMAN_COLS && MAZE[r][c] == '#') ++c;
            fw_fill_rect(s, start * FW_PACMAN_CELL, FW_PACMAN_TOP + r * FW_PACMAN_CELL,
                         (c - start) * FW_PACMAN_CELL, FW_PACMAN_CELL, WALL);
        }
        for (c = 0; c < FW_PACMAN_COLS; ++c) {
            int x, y;
            if (MAZE[r][c] != '#') continue;
            x = c * FW_PACMAN_CELL;
            y = FW_PACMAN_TOP + r * FW_PACMAN_CELL;
            if (fw_pacman_tile(c, r - 1) != '#') fw_hline(s, x, y, FW_PACMAN_CELL, WALL_EDGE);
            if (fw_pacman_tile(c, r + 1) != '#')
                fw_hline(s, x, y + FW_PACMAN_CELL - 1, FW_PACMAN_CELL, WALL_EDGE);
            if (fw_pacman_tile(c - 1, r) != '#') fw_vline(s, x, y, FW_PACMAN_CELL, WALL_EDGE);
            if (fw_pacman_tile(c + 1, r) != '#')
                fw_vline(s, x + FW_PACMAN_CELL - 1, y, FW_PACMAN_CELL, WALL_EDGE);
        }
    }
    fw_hline(s, HOUSE_COL * FW_PACMAN_CELL, FW_PACMAN_TOP + DOOR_ROW * FW_PACMAN_CELL + 1,
             2 * FW_PACMAN_CELL, DOOR);
    for (int r = 0; r < FW_PACMAN_ROWS; ++r)
        for (int c = 0; c < FW_PACMAN_COLS; ++c) {
            if (!(g->dots[r] & (1u << c))) continue;
            if (MAZE[r][c] == 'o') {
                if ((g->ticks / 12) % 2) continue;    /* power pellets blink */
                fw_fill_rect(s, c * FW_PACMAN_CELL, FW_PACMAN_TOP + r * FW_PACMAN_CELL + 1,
                             3, 3, DOT);
            } else {
                fw_fill_rect(s, c * FW_PACMAN_CELL + 1, FW_PACMAN_TOP + r * FW_PACMAN_CELL + 1,
                             1, 1, DOT);
            }
        }
    if (g->fruit_timer > 0) draw_fruit(g, s);
    if (g->dying == 0)
        for (int i = 0; i < FW_PACMAN_GHOSTS; ++i) draw_ghost(g, s, i);
    draw_pac(g, s);
    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_OVER ? "GAME OVER" : "READY!";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
