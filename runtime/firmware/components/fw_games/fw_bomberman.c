/* Bomberman: a two-player bomb arena (see fw_games.h). Rounds in a
 * 16x7 grid of 8 px cells under the HUD strip; destructible blocks hide
 * power-ups, explosions burn in a cross and chain, first to
 * FW_BOMBER_WIN rounds takes the match. A side with no phone is played
 * by the computer, so a second phone joins mid-round as P2 (and the
 * computer takes the side back if it leaves), exactly as in Pong.
 * No allocation, per frame or otherwise. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define COLS FW_BOMBER_COLS
#define ROWS FW_BOMBER_ROWS
#define CELLS (COLS * ROWS)
#define HALF (3 * Q)                  /* the player is a 6x6 px box */
#define READY_WAIT 75                 /* 1.5 s of "ROUND n" */
#define END_WAIT 75                   /* bombs may still settle a draw */
#define BLOCK_PCT 62                  /* destructible blocks, % of free cells */
#define POWERS 9                      /* hidden power-ups a round */
#define AI_THINK 6                    /* ticks between computer decisions */
#define AI_COOL 50                    /* ticks before it bombs again */

static const FwRgb HUD = {150, 160, 175}, BANNER = {255, 200, 0};
static const FwRgb FLOOR_A = {18, 46, 26}, FLOOR_B = {14, 36, 21};
static const FwRgb PILLAR = {92, 102, 118}, PILLAR_HI = {140, 152, 170},
                   PILLAR_LO = {52, 60, 74};
static const FwRgb BRICK = {172, 94, 42}, BRICK_LO = {110, 56, 24};
static const FwRgb POWER_BG = {26, 30, 44};
static const FwRgb FLAME_OUT = {255, 110, 0}, FLAME_IN = {255, 214, 64};
static const FwRgb BOMB = {24, 26, 34}, BOMB_HI = {210, 220, 235},
                   SPARK = {255, 190, 40};
static const FwRgb BODY[2] = {{240, 244, 248}, {244, 114, 182}};
static const FwRgb TRIM[2] = {{14, 165, 233}, {190, 24, 93}};
static const FwRgb DARK = {20, 22, 30};

static int idx(int col, int row){ return row * COLS + col; }
static bool inside(int col, int row){ return col >= 0 && col < COLS && row >= 0 && row < ROWS; }
static int cell_x(int col){ return col * FW_BOMBER_CELL + FW_BOMBER_CELL / 2; }
static int cell_y(int row){ return FW_BOMBER_TOP + row * FW_BOMBER_CELL + FW_BOMBER_CELL / 2; }

int fw_bomberman_speed(int level){
    static const int speeds[4] = {96, 112, 128, 144};   /* 1/256 px a tick */
    return speeds[level < 0 ? 0 : level > 3 ? 3 : level];
}

char fw_bomberman_cell(const FwBomberman *g, int col, int row){
    if (!inside(col, row)) return '#';
    switch (g->cell[idx(col, row)]) {
    case FW_BOMBER_SOLID: return '#';
    case FW_BOMBER_BLOCK: return 'x';
    default: return '.';
    }
}

/* ------------------------------------------------------------ arena */

static bool spawn_safe(int col, int row){
    return (col == 1 && row <= 2) || (col == 2 && row == 1) ||  /* P1 corner */
           (col == COLS - 2 && row >= ROWS - 3) || (col == COLS - 3 && row == ROWS - 2);
}

static void new_round(FwBomberman *g){
    static const int spawn[2][2] = {{1, 1}, {COLS - 2, ROWS - 2}};
    int blocks = 0;
    memset(g->cell, 0, sizeof g->cell);
    memset(g->power, 0, sizeof g->power);
    memset(g->flame, 0, sizeof g->flame);
    memset(g->bomb, 0, sizeof g->bomb);
    for (int row = 0; row < ROWS; ++row)
        for (int col = 0; col < COLS; ++col) {
            uint8_t *c = &g->cell[idx(col, row)];
            if (col == 0 || row == 0 || col == COLS - 1 || row == ROWS - 1 ||
                (col % 2 == 0 && row % 2 == 0 && !spawn_safe(col, row)))
                *c = FW_BOMBER_SOLID;
            else if (!spawn_safe(col, row) && (int)(game_rand(&g->rng) % 100) < BLOCK_PCT) {
                *c = FW_BOMBER_BLOCK;
                g->bfs_queue[blocks++] = (uint8_t)idx(col, row);
            }
        }
    /* hide the power-ups under random blocks, three of each kind */
    for (int i = 0; i < POWERS && i < blocks; ++i) {
        int j = i + (int)(game_rand(&g->rng) % (uint32_t)(blocks - i));
        uint8_t tmp = g->bfs_queue[i];
        g->bfs_queue[i] = g->bfs_queue[j];
        g->bfs_queue[j] = tmp;
        g->power[g->bfs_queue[i]] = (uint8_t)(FW_BOMBER_POWER_RANGE + i % 3);
    }
    for (int i = 0; i < 2; ++i) {
        FwBomberPlayer *p = &g->player[i];
        p->x = cell_x(spawn[i][0]) * Q;
        p->y = cell_y(spawn[i][1]) * Q;
        p->face_x = i ? -1 : 1;
        p->face_y = 0;
        p->alive = true;
        p->moving = false;
        p->ai_held = 0;
        p->ai_timer = 0;
        p->ai_cool = 0;
    }
    g->time_left = FW_BOMBER_ROUND_S * 1000 / FW_GAME_TICK_MS;
    g->round_over = false;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

void fw_bomberman_init(FwBomberman *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->round = 1;
    g->banner = 0;
    for (int i = 0; i < 2; ++i) {
        g->player[i].bombs = 1;
        g->player[i].range = 2;
        g->player[i].speed = 0;
        g->player[i].cpu = i == 1;
    }
    new_round(g);
}

/* ------------------------------------------------------------ movement */

static FwBomberBomb *bomb_at(FwBomberman *g, int col, int row){
    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i)
        if (g->bomb[i].active && g->bomb[i].col == col && g->bomb[i].row == row)
            return &g->bomb[i];
    return NULL;
}

static bool solid_for(FwBomberman *g, int col, int row, int who){
    FwBomberBomb *b;
    if (!inside(col, row)) return true;
    if (g->cell[idx(col, row)] != FW_BOMBER_EMPTY) return true;
    b = bomb_at(g, col, row);
    return b && !(b->pass & (1 << who));
}

static bool can_stand(FwBomberman *g, int32_t x, int32_t y, int who){
    int c0 = (int)((x - HALF) / (FW_BOMBER_CELL * Q));
    int c1 = (int)((x + HALF - 1) / (FW_BOMBER_CELL * Q));
    int r0 = (int)((y - FW_BOMBER_TOP * Q - HALF) / (FW_BOMBER_CELL * Q));
    int r1 = (int)((y - FW_BOMBER_TOP * Q + HALF - 1) / (FW_BOMBER_CELL * Q));
    for (int row = r0; row <= r1; ++row)
        for (int col = c0; col <= c1; ++col)
            if (solid_for(g, col, row, who)) return false;
    return true;
}

/* Move one axis as far as the arena allows (flush against a wall). */
static int32_t slide(FwBomberman *g, FwBomberPlayer *p, int who, int32_t dx, int32_t dy){
    int32_t step = dx ? dx : dy;
    while (step) {
        int32_t nx = p->x + (dx ? step : 0), ny = p->y + (dy ? step : 0);
        if (can_stand(g, nx, ny, who)) {
            p->x = nx;
            p->y = ny;
            return step;
        }
        step = step > 0 ? step - 8 : step + 8;    /* 1/32 px at a time */
        if ((dx && (step < 0) != (dx < 0)) || (dy && (step < 0) != (dy < 0))) step = 0;
    }
    return 0;
}

static void move_player(FwBomberman *g, int who, uint8_t held){
    FwBomberPlayer *p = &g->player[who];
    int32_t speed = fw_bomberman_speed(p->speed);
    int32_t dx = (held & FW_HELD_RIGHT ? speed : 0) - (held & FW_HELD_LEFT ? speed : 0);
    int32_t dy = (held & FW_HELD_DOWN ? speed : 0) - (held & FW_HELD_UP ? speed : 0);
    int32_t moved = 0;
    p->moving = false;
    if (dx && dy) { dx = dx * 3 / 4; dy = dy * 3 / 4; }
    /* Cornering help: running along one axis eases onto that lane's
     * centre line, so turns into side corridors do not snag. */
    if (dx && !dy) {
        int row = (int)((p->y / Q - FW_BOMBER_TOP) / FW_BOMBER_CELL);
        int32_t want = cell_y(row) * Q;
        int32_t align = clamp32(want - p->y, -speed, speed);
        if (align) moved += abs32(slide(g, p, who, 0, align));
    } else if (dy && !dx) {
        int col = (int)(p->x / Q / FW_BOMBER_CELL);
        int32_t want = cell_x(col) * Q;
        int32_t align = clamp32(want - p->x, -speed, speed);
        if (align) moved += abs32(slide(g, p, who, align, 0));
    }
    if (dx) { moved += abs32(slide(g, p, who, dx, 0)); p->face_x = dx > 0 ? 1 : -1; p->face_y = 0; }
    if (dy) { moved += abs32(slide(g, p, who, 0, dy)); p->face_y = dy > 0 ? 1 : -1; p->face_x = 0; }
    p->moving = moved > 0;
}

/* ------------------------------------------------------------ bombs */

static int player_col(const FwBomberPlayer *p){ return (int)(p->x / Q / FW_BOMBER_CELL); }
static int player_row(const FwBomberPlayer *p){
    return (int)((p->y / Q - FW_BOMBER_TOP) / FW_BOMBER_CELL);
}

static void place_bomb(FwBomberman *g, int who){
    FwBomberPlayer *p = &g->player[who];
    int col = player_col(p), row = player_row(p), own = 0;
    if (bomb_at(g, col, row)) return;
    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i)
        own += g->bomb[i].active && g->bomb[i].owner == who;
    if (own >= p->bombs) return;
    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i)
        if (!g->bomb[i].active) {
            FwBomberBomb *b = &g->bomb[i];
            b->active = true;
            b->col = (uint8_t)col;
            b->row = (uint8_t)row;
            b->owner = (uint8_t)who;
            b->range = p->range;
            b->fuse = FW_BOMBER_FUSE;
            b->pass = 0;
            /* whoever is standing on it may walk off; then it is solid */
            for (int j = 0; j < 2; ++j)
                if (g->player[j].alive &&
                    abs32(g->player[j].x - cell_x(col) * Q) < FW_BOMBER_CELL * Q &&
                    abs32(g->player[j].y - cell_y(row) * Q) < FW_BOMBER_CELL * Q)
                    b->pass |= (uint8_t)(1 << j);
            return;
        }
}

static void explode(FwBomberman *g, FwBomberBomb *b){
    static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    b->active = false;
    g->flame[idx(b->col, b->row)] = FW_BOMBER_FLAME;
    for (int d = 0; d < 4; ++d)
        for (int step = 1; step <= b->range; ++step) {
            int col = b->col + dir[d][0] * step, row = b->row + dir[d][1] * step;
            int at;
            FwBomberBomb *other;
            if (!inside(col, row)) break;
            at = idx(col, row);
            if (g->cell[at] == FW_BOMBER_SOLID) break;
            g->flame[at] = FW_BOMBER_FLAME;
            if (g->cell[at] == FW_BOMBER_BLOCK) {
                g->cell[at] = FW_BOMBER_EMPTY;   /* a hidden power-up survives */
                break;
            }
            if (g->power[at]) g->power[at] = FW_BOMBER_POWER_NONE;   /* burnt */
            other = bomb_at(g, col, row);
            if (other && other->fuse > 3) other->fuse = 3;           /* chain */
        }
}

static void pick_up(FwBomberman *g, int who){
    FwBomberPlayer *p = &g->player[who];
    int at = idx(player_col(p), player_row(p));
    if (g->cell[at] != FW_BOMBER_EMPTY || !g->power[at]) return;
    switch (g->power[at]) {
    case FW_BOMBER_POWER_RANGE: if (p->range < 5) ++p->range; break;
    case FW_BOMBER_POWER_BOMBS: if (p->bombs < 4) ++p->bombs; break;
    case FW_BOMBER_POWER_SPEED: if (p->speed < 3) ++p->speed; break;
    default: break;
    }
    g->power[at] = FW_BOMBER_POWER_NONE;
}

/* ------------------------------------------------------------ computer */

/* Would fire reach (col,row) now, counting a bomb about to be dropped
 * at (extra_col,extra_row) with extra_range (extra_col < 0: none)? */
static bool in_danger(FwBomberman *g, int col, int row,
                      int extra_col, int extra_row, int extra_range){
    static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    if (g->flame[idx(col, row)]) return true;
    for (int i = -1; i < FW_BOMBER_MAX_BOMBS; ++i) {
        int bc, br, range;
        if (i < 0) {
            if (extra_col < 0) continue;
            bc = extra_col; br = extra_row; range = extra_range;
        } else {
            if (!g->bomb[i].active) continue;
            bc = g->bomb[i].col; br = g->bomb[i].row; range = g->bomb[i].range;
        }
        if (bc == col && br == row) return true;
        for (int d = 0; d < 4; ++d)
            for (int step = 1; step <= range; ++step) {
                int c = bc + dir[d][0] * step, r = br + dir[d][1] * step;
                if (!inside(c, r) || g->cell[idx(c, r)] == FW_BOMBER_SOLID) break;
                if (c == col && r == row) return true;
                if (g->cell[idx(c, r)] == FW_BOMBER_BLOCK) break;
            }
    }
    return false;
}

enum { AI_SAFE, AI_BLOCK, AI_OPPONENT };

static bool ai_target(FwBomberman *g, int who, int mode, int col, int row){
    static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    if (mode == AI_SAFE) return !in_danger(g, col, row, -1, 0, 0);
    if (mode == AI_OPPONENT)
        return col == player_col(&g->player[1 - who]) && row == player_row(&g->player[1 - who]);
    for (int d = 0; d < 4; ++d) {           /* next to a destructible block */
        int c = col + dir[d][0], r = row + dir[d][1];
        if (inside(c, r) && g->cell[idx(c, r)] == FW_BOMBER_BLOCK) return true;
    }
    return false;
}

/* Breadth-first over passable cells to the nearest target cell.
 * Returns the first cell to step onto, the start cell when already
 * there, or -1 when unreachable. avoid_danger keeps the path out of
 * every blast (the start cell itself may be in one). */
static int ai_path(FwBomberman *g, int who, int mode, bool avoid_danger,
                   int extra_col, int extra_row, int extra_range){
    static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int start = idx(player_col(&g->player[who]), player_row(&g->player[who]));
    int head = 0, tail = 0, found = -1;
    for (int i = 0; i < CELLS; ++i) g->bfs_prev[i] = -1;
    g->bfs_queue[tail++] = (uint8_t)start;
    g->bfs_prev[start] = (int8_t)start;
    g->bfs_dist[start] = 0;
    while (head < tail) {
        int at = g->bfs_queue[head++];
        int col = at % COLS, row = at / COLS;
        bool target = mode == AI_SAFE
            ? !in_danger(g, col, row, extra_col, extra_row, extra_range)
            : ai_target(g, who, mode, col, row);
        if (target) { found = at; break; }
        for (int d = 0; d < 4; ++d) {
            int c = col + dir[d][0], r = row + dir[d][1], next;
            if (!inside(c, r)) continue;
            next = idx(c, r);
            if (g->bfs_prev[next] != -1 || g->cell[next] != FW_BOMBER_EMPTY) continue;
            if (bomb_at(g, c, r)) continue;
            if (avoid_danger && in_danger(g, c, r, extra_col, extra_row, extra_range))
                continue;
            g->bfs_prev[next] = (int8_t)at;
            g->bfs_dist[next] = (uint8_t)(g->bfs_dist[at] + 1);
            g->bfs_queue[tail++] = (uint8_t)next;
        }
    }
    if (found < 0) return -1;
    if (found == start) return start;
    while (g->bfs_prev[found] != start) found = g->bfs_prev[found];
    return found;
}

/* Buttons that walk towards a cell's centre. */
static uint8_t ai_towards(FwBomberman *g, int who, int at){
    FwBomberPlayer *p = &g->player[who];
    int32_t dx = cell_x(at % COLS) * Q - p->x;
    int32_t dy = cell_y(at / COLS) * Q - p->y;
    if (abs32(dx) <= Q / 2 && abs32(dy) <= Q / 2) return 0;
    if (abs32(dx) >= abs32(dy)) return dx > 0 ? FW_HELD_RIGHT : FW_HELD_LEFT;
    return dy > 0 ? FW_HELD_DOWN : FW_HELD_UP;
}

static bool ai_wants_bomb(FwBomberman *g, int who){
    FwBomberPlayer *p = &g->player[who], *foe = &g->player[1 - who];
    int col = player_col(p), row = player_row(p), own = 0;
    static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    if (p->ai_cool > 0 || bomb_at(g, col, row)) return false;
    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i)
        own += g->bomb[i].active && g->bomb[i].owner == who;
    if (own >= p->bombs) return false;
    for (int d = 0; d < 4; ++d) {           /* a block in reach */
        int c = col + dir[d][0], r = row + dir[d][1];
        if (inside(c, r) && g->cell[idx(c, r)] == FW_BOMBER_BLOCK) return true;
    }
    if (!foe->alive) return false;
    for (int d = 0; d < 4; ++d)             /* the foe in the flame line */
        for (int step = 1; step <= p->range; ++step) {
            int c = col + dir[d][0] * step, r = row + dir[d][1] * step;
            if (!inside(c, r) || g->cell[idx(c, r)] != FW_BOMBER_EMPTY) break;
            if (c == player_col(foe) && r == player_row(foe)) return true;
        }
    return false;
}

static uint8_t ai_decide(FwBomberman *g, int who){
    FwBomberPlayer *p = &g->player[who];
    int col = player_col(p), row = player_row(p), next;
    if (!p->alive) return 0;
    if (in_danger(g, col, row, -1, 0, 0)) {         /* run first */
        next = ai_path(g, who, AI_SAFE, false, -1, 0, 0);
        return next < 0 ? 0 : ai_towards(g, who, next);
    }
    if (ai_wants_bomb(g, who)) {
        /* only with a way out of its own blast */
        next = ai_path(g, who, AI_SAFE, false, col, row, p->range);
        if (next >= 0 && next != idx(col, row)) {
            p->ai_cool = AI_COOL;
            return FW_HELD_ATTACK;
        }
    }
    next = ai_path(g, who, AI_BLOCK, true, -1, 0, 0);
    if (next < 0 || next == idx(col, row))
        next = ai_path(g, who, AI_OPPONENT, true, -1, 0, 0);
    if (next < 0 || next == idx(col, row)) {
        /* boxed in or already there: shuffle to a safe neighbour */
        static const int dir[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int start = (int)(game_rand(&g->rng) % 4);
        for (int d = 0; d < 4; ++d) {
            int c = col + dir[(start + d) % 4][0], r = row + dir[(start + d) % 4][1];
            if (inside(c, r) && g->cell[idx(c, r)] == FW_BOMBER_EMPTY && !bomb_at(g, c, r) &&
                !in_danger(g, c, r, -1, 0, 0))
                return ai_towards(g, who, idx(c, r));
        }
        return 0;
    }
    return ai_towards(g, who, next);
}

/* ------------------------------------------------------------ tick */

static void end_round(FwBomberman *g){
    int alive0 = g->player[0].alive, alive1 = g->player[1].alive;
    if (alive0 == alive1) {
        g->banner = 3;
    } else {
        int scorer = alive0 ? 0 : 1;
        ++g->score[scorer];
        g->banner = scorer + 1;
        if (g->score[scorer] >= FW_BOMBER_WIN) {
            g->phase = FW_GAME_OVER;
            g->winner = (uint8_t)scorer;
            g->round_over = false;
            return;
        }
    }
    ++g->round;
    new_round(g);
}

void fw_bomberman_tick(FwBomberman *g, const FwGameInput *in){
    uint8_t held[2];
    bool action = in->p[0].action || in->p[1].action;
    ++g->ticks;
    for (int i = 0; i < 2; ++i) g->player[i].cpu = !in->p[i].present;

    if (g->phase == FW_GAME_OVER) {
        bool again = action;
        for (int i = 0; i < 2; ++i)
            again = again || (!g->player[i].cpu &&
                              (in->p[i].held & FW_HELD_ATTACK) &&
                              !(g->player[i].prev_held & FW_HELD_ATTACK));
        for (int i = 0; i < 2; ++i) g->player[i].prev_held = in->p[i].held;
        if (again) {
            uint32_t rng = g->rng;
            fw_bomberman_init(g, g->width, g->height, rng);
        }
        return;
    }
    if (g->phase == FW_GAME_READY) {
        bool go = action;
        for (int i = 0; i < 2; ++i) {
            go = go || (!g->player[i].cpu && in->p[i].held);
            g->player[i].prev_held = in->p[i].held;
        }
        if (go || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        return;
    }

    /* PLAYING (the round-end pause included: bombs still burn) */
    for (int i = 0; i < 2; ++i) {
        FwBomberPlayer *p = &g->player[i];
        if (p->ai_cool > 0) --p->ai_cool;
        if (p->cpu) {
            if (--p->ai_timer <= 0) {
                p->ai_held = g->round_over ? 0 : ai_decide(g, i);
                p->ai_timer = AI_THINK;
            }
            held[i] = p->ai_held;
        } else {
            held[i] = in->p[i].held;
        }
    }
    if (!g->round_over) {
        for (int i = 0; i < 2; ++i) {
            FwBomberPlayer *p = &g->player[i];
            if (!p->alive) continue;
            move_player(g, i, held[i]);
            if ((held[i] & FW_HELD_ATTACK) && !(p->prev_held & FW_HELD_ATTACK))
                place_bomb(g, i);
            pick_up(g, i);
        }
        if (--g->time_left <= 0) {          /* time: a draw, replayed */
            g->round_over = true;
            g->wait = END_WAIT;
        }
    }
    for (int i = 0; i < 2; ++i) g->player[i].prev_held = held[i];

    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i) {
        FwBomberBomb *b = &g->bomb[i];
        if (!b->active) continue;
        for (int j = 0; j < 2; ++j)         /* walked off: solid from now on */
            if ((b->pass & (1 << j)) &&
                (abs32(g->player[j].x - cell_x(b->col) * Q) >= FW_BOMBER_CELL * Q ||
                 abs32(g->player[j].y - cell_y(b->row) * Q) >= FW_BOMBER_CELL * Q))
                b->pass &= (uint8_t)~(1 << j);
        if (--b->fuse <= 0) explode(g, b);
    }
    for (int i = 0; i < 2; ++i) {
        FwBomberPlayer *p = &g->player[i];
        if (p->alive && g->flame[idx(player_col(p), player_row(p))]) {
            p->alive = false;
            p->moving = false;
            if (!g->round_over) {
                g->round_over = true;
                g->wait = END_WAIT;
            }
        }
    }
    for (int i = 0; i < CELLS; ++i)
        if (g->flame[i]) --g->flame[i];
    if (g->round_over && --g->wait <= 0) end_round(g);
}

/* ------------------------------------------------------------ draw */

static void draw_power(const FwSurface *s, int x, int y, int kind){
    fw_fill_rect(s, x + 1, y + 1, 6, 6, POWER_BG);
    switch (kind) {
    case FW_BOMBER_POWER_RANGE:             /* a flame */
        fw_fill_rect(s, x + 3, y + 1, 2, 6, FLAME_OUT);
        fw_fill_rect(s, x + 2, y + 3, 4, 3, FLAME_OUT);
        fw_fill_rect(s, x + 3, y + 3, 2, 3, FLAME_IN);
        break;
    case FW_BOMBER_POWER_BOMBS:             /* a bomb */
        fw_fill_rect(s, x + 2, y + 3, 4, 4, BOMB_HI);
        fw_fill_rect(s, x + 3, y + 4, 2, 2, BOMB);
        fw_fill_rect(s, x + 4, y + 1, 1, 2, SPARK);
        break;
    default:                                /* a lightning bolt */
        fw_fill_rect(s, x + 4, y + 1, 2, 3, FLAME_IN);
        fw_fill_rect(s, x + 2, y + 3, 4, 1, FLAME_IN);
        fw_fill_rect(s, x + 2, y + 4, 2, 3, FLAME_IN);
        break;
    }
}

static void draw_player(const FwBomberman *g, const FwSurface *s, int who){
    const FwBomberPlayer *p = &g->player[who];
    int x = (int)(p->x / Q) - 3, y = (int)(p->y / Q) - 3;
    FwRgb body = p->alive ? BODY[who] : (FwRgb){110, 112, 120};
    int step = p->moving && (g->ticks / 6) % 2;
    fw_fill_rect(s, x + 1, y, 5, 2, TRIM[who]);          /* helmet stripe */
    fw_fill_rect(s, x, y + 1, 7, 4, body);               /* head/body */
    fw_fill_rect(s, x + 1, y + 5, 5, 1, TRIM[who]);      /* belt */
    fw_fill_rect(s, x + 1 + step, y + 6, 2, 1, DARK);    /* feet */
    fw_fill_rect(s, x + 4 - step, y + 6, 2, 1, DARK);
    if (p->alive) {
        int ex = x + 2 + p->face_x, ey = y + 2 + (p->face_y > 0 ? 1 : 0);
        fw_fill_rect(s, ex, ey, 1, 2, DARK);             /* eyes */
        fw_fill_rect(s, ex + 2, ey, 1, 2, DARK);
    } else {                                             /* X X */
        fw_fill_rect(s, x + 1, y + 2, 2, 2, DARK);
        fw_fill_rect(s, x + 4, y + 2, 2, 2, DARK);
    }
}

void fw_bomberman_draw(const FwBomberman *g, const FwSurface *s){
    char text[24];
    int len;
    fw_clear(s);
    /* HUD: P1 score, the round clock, P2/CPU score */
    len = snprintf(text, sizeof text, "P1 %u", (unsigned)g->score[0]);
    fw_text_draw(s, 1, 0, text, TRIM[0], 1);
    len = snprintf(text, sizeof text, "%d:%02d",
                   g->time_left * FW_GAME_TICK_MS / 60000,
                   g->time_left * FW_GAME_TICK_MS / 1000 % 60);
    fw_text_draw(s, (g->width - len * FW_FONT_ADVANCE) / 2, 0, text, HUD, 1);
    len = snprintf(text, sizeof text, "%u %s", (unsigned)g->score[1],
                   g->player[1].cpu ? "CPU" : "P2");
    fw_text_draw(s, g->width - len * FW_FONT_ADVANCE, 0, text, BODY[1], 1);

    for (int row = 0; row < ROWS; ++row)
        for (int col = 0; col < COLS; ++col) {
            int x = col * FW_BOMBER_CELL, y = FW_BOMBER_TOP + row * FW_BOMBER_CELL;
            int at = idx(col, row);
            fw_fill_rect(s, x, y, 8, 8, (col + row) % 2 ? FLOOR_A : FLOOR_B);
            if (g->cell[at] == FW_BOMBER_SOLID) {
                fw_fill_rect(s, x, y, 8, 8, PILLAR);
                fw_hline(s, x, y, 8, PILLAR_HI);
                fw_vline(s, x, y, 8, PILLAR_HI);
                fw_hline(s, x, y + 7, 8, PILLAR_LO);
                fw_vline(s, x + 7, y, 8, PILLAR_LO);
            } else if (g->cell[at] == FW_BOMBER_BLOCK) {
                fw_fill_rect(s, x, y, 8, 8, BRICK);
                fw_hline(s, x, y + 3, 8, BRICK_LO);
                fw_hline(s, x, y + 7, 8, BRICK_LO);
                fw_vline(s, x + 3, y, 3, BRICK_LO);
                fw_vline(s, x + 6, y + 4, 3, BRICK_LO);
                fw_vline(s, x + 1, y + 4, 3, BRICK_LO);
            } else if (g->power[at]) {
                draw_power(s, x, y, g->power[at]);
            }
        }
    for (int i = 0; i < FW_BOMBER_MAX_BOMBS; ++i) {
        const FwBomberBomb *b = &g->bomb[i];
        int x, y, blink;
        if (!b->active) continue;
        x = b->col * FW_BOMBER_CELL;
        y = FW_BOMBER_TOP + b->row * FW_BOMBER_CELL;
        blink = b->fuse < 25 ? (int)(g->ticks / 3) % 2 : (int)(g->ticks / 10) % 2;
        fw_fill_rect(s, x + 2, y + 2, 4, 5, BOMB);
        fw_fill_rect(s, x + 1, y + 3, 6, 3, BOMB);
        fw_fill_rect(s, x + 2, y + 3, 1, 1, BOMB_HI);
        fw_fill_rect(s, x + 4, y + 1, 1, 1, DARK);
        if (blink) fw_fill_rect(s, x + 5, y, 2, 2, SPARK);
        if (b->fuse < 25 && blink) fw_fill_rect(s, x + 3, y + 4, 2, 2, FLAME_OUT);
    }
    for (int row = 0; row < ROWS; ++row)
        for (int col = 0; col < COLS; ++col)
            if (g->flame[idx(col, row)]) {
                int x = col * FW_BOMBER_CELL, y = FW_BOMBER_TOP + row * FW_BOMBER_CELL;
                FwRgb out = (g->ticks / 2) % 2 ? FLAME_OUT : FLAME_IN;
                fw_fill_rect(s, x, y + 1, 8, 6, out);
                fw_fill_rect(s, x + 1, y, 6, 8, out);
                fw_fill_rect(s, x + 2, y + 2, 4, 4, FLAME_IN);
            }
    draw_player(g, s, 0);
    draw_player(g, s, 1);

    if (g->phase == FW_GAME_OVER) {
        const char *who = g->player[g->winner].cpu ? "CPU WINS"
                          : g->winner ? "P2 WINS" : "P1 WINS";
        len = snprintf(text, sizeof text, "%s", who);
        fw_fill_rect(s, (g->width - len * FW_FONT_ADVANCE - 4) / 2, g->height / 2 - 6,
                     len * FW_FONT_ADVANCE + 4, 12, DARK);
        fw_text_draw(s, (g->width - len * FW_FONT_ADVANCE) / 2, g->height / 2 - 4,
                     text, BANNER, 1);
    } else if (g->phase == FW_GAME_READY) {
        if (g->banner == 3)
            len = snprintf(text, sizeof text, "DRAW - ROUND %d", g->round);
        else if (g->banner)
            len = snprintf(text, sizeof text, "P%d SCORES - R%d", g->banner, g->round);
        else
            len = snprintf(text, sizeof text, "ROUND %d", g->round);
        fw_fill_rect(s, (g->width - len * FW_FONT_ADVANCE - 4) / 2, g->height / 2 - 6,
                     len * FW_FONT_ADVANCE + 4, 12, DARK);
        fw_text_draw(s, (g->width - len * FW_FONT_ADVANCE) / 2, g->height / 2 - 4,
                     text, BANNER, 1);
    }
}
