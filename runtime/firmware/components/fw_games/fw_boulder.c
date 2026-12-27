/* Boulder Dash: caves of 24x12 tiles of 8 px through a 16x7 window that
 * follows the miner, under an 8 px HUD. One cave step every 120 ms: the
 * miner digs dirt, pushes rocks sideways and collects diamonds; rocks
 * and diamonds fall into empty space and roll off round things, and a
 * falling one kills whoever is under it -- the miner, or an enemy (which
 * blows up: a butterfly leaves diamonds, a firefly leaves empty space).
 * Fireflies keep a wall on their left, butterflies on their right; touch
 * is death. Collect the quota and the exit opens. No allocation. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define BANNER_WAIT 90                /* 1.8 s level-clear / death banner */
#define LEVEL_TIME_S 150

static const int QUOTA[FW_BOULDER_LEVELS] = {5, 7, 8};

/* '#' steel 'W' brick '.' dirt ' ' empty 'R' rock 'D' diamond 'E' exit
 * 'P' miner 'F' firefly 'B' butterfly. Dirt is diggable everywhere, so no
 * diamond or exit is ever sealed in; quotas sit well under the diamond
 * count, so a rock burying one never makes a cave unwinnable. */
static const char *const LEVELS[FW_BOULDER_LEVELS][FW_BOULDER_ROWS] = {
    {
        "########################",
        "#P......    ....R...D..#",
        "#......WW....    ......#",
        "#..D...WW..R...D...R...#",
        "#......    ....WW......#",
        "#....R......D..WW..D...#",
        "#..........    ........#",
        "#..WW....D.....R...WW..#",
        "#..WW.......F......WW..#",
        "#......R....    ...D...#",
        "#..D.......D......E....#",
        "########################",
    },
    {
        "########################",
        "#P....R....WW....D..R..#",
        "#.....     WW....     .#",
        "#..D......R....D...WW..#",
        "#....WW......WW....WW..#",
        "#....WW..D...    ..D...#",
        "#.R......    ..R.......#",
        "#....D....WW......B....#",
        "#..F......WW..D...WW...#",
        "#......R......    .WW..#",
        "#..D......D...R....E...#",
        "########################",
    },
    {
        "########################",
        "#P..R....D....WW..R.D..#",
        "#....    .....WW..    .#",
        "#.D....R....D......WW..#",
        "#...WW....WW....R..WW..#",
        "#...WW..D....F....D....#",
        "#......    ..WW........#",
        "#.R....D....WW...B.....#",
        "#....WW......    ..WW..#",
        "#..F.WW..R...D....WW...#",
        "#..D.....D......R..E...#",
        "########################",
    },
};

static const FwRgb HUD = {150, 150, 150}, BORDER = {60, 60, 60}, BANNER = {255, 200, 0};
static const FwRgb DIRT = {122, 82, 48}, DIRT_DOT = {90, 58, 32};
static const FwRgb BRICK = {150, 70, 60}, BRICK_LINE = {96, 42, 36};
static const FwRgb STEEL = {120, 130, 145}, STEEL_LIT = {185, 195, 210};
static const FwRgb ROCK = {165, 165, 175}, ROCK_DARK = {105, 105, 118};
static const FwRgb GEM = {90, 230, 255}, GEM_DARK = {30, 140, 190};
static const FwRgb EXIT_CLOSED = {90, 90, 100}, EXIT_OPEN = {80, 255, 130};
static const FwRgb MINER = {255, 205, 90}, MINER_DARK = {190, 120, 40};
static const FwRgb FIREFLY = {255, 120, 40}, BUTTERFLY = {230, 110, 255};

char fw_boulder_map_char(int level, int x, int y){
    if (level < 0 || level >= FW_BOULDER_LEVELS || x < 0 || x >= FW_BOULDER_COLS ||
        y < 0 || y >= FW_BOULDER_ROWS)
        return 0;
    return LEVELS[level][y][x];
}

int fw_boulder_quota_for(int level){
    if (level < 0) level = 0;
    if (level >= FW_BOULDER_LEVELS) level = FW_BOULDER_LEVELS - 1;
    return QUOTA[level];
}

static bool inside(int x, int y){
    return x >= 0 && x < FW_BOULDER_COLS && y >= 0 && y < FW_BOULDER_ROWS;
}

static uint8_t tile(const FwBoulder *g, int x, int y){
    if (!inside(x, y)) return FW_BD_STEEL;
    return (uint8_t)(g->cell[y][x] & ~FW_BD_FALLING);
}

static bool is_round(uint8_t t){
    return t == FW_BD_ROCK || t == FW_BD_DIAMOND || t == FW_BD_WALL;
}

static FwBoulderEnemy *enemy_at(FwBoulder *g, int x, int y){
    for (int i = 0; i < g->enemies; ++i)
        if (g->enemy[i].alive && g->enemy[i].x == x && g->enemy[i].y == y)
            return &g->enemy[i];
    return NULL;
}

static void load_level(FwBoulder *g, int level){
    g->level = level;
    g->quota = fw_boulder_quota_for(level);
    g->diamonds = 0;
    g->enemies = 0;
    g->pending_x = g->pending_y = 0;
    g->step = 0;
    g->banner = 0;
    g->banner_kind = 0;
    g->time_left = LEVEL_TIME_S * 1000 / FW_GAME_TICK_MS;
    memset(g->enemy, 0, sizeof g->enemy);
    for (int y = 0; y < FW_BOULDER_ROWS; ++y)
        for (int x = 0; x < FW_BOULDER_COLS; ++x) {
            char c = LEVELS[level][y][x];
            uint8_t t = FW_BD_EMPTY;
            switch (c) {
            case '#': t = FW_BD_STEEL; break;
            case 'W': t = FW_BD_WALL; break;
            case '.': t = FW_BD_DIRT; break;
            case 'R': t = FW_BD_ROCK; break;
            case 'D': t = FW_BD_DIAMOND; break;
            case 'E': t = FW_BD_EXIT; break;
            case 'P': g->px = x; g->py = y; break;
            case 'F':
            case 'B':
                if (g->enemies < FW_BOULDER_MAX_ENEMIES) {
                    FwBoulderEnemy *e = &g->enemy[g->enemies++];
                    e->x = (int8_t)x;
                    e->y = (int8_t)y;
                    e->dir = 3;
                    e->kind = (uint8_t)(c == 'B');
                    e->alive = true;
                }
                break;
            default: break;
            }
            g->cell[y][x] = t;
        }
}

static void new_game(FwBoulder *g, uint32_t seed){
    int width = g->width, height = g->height;
    memset(g, 0, sizeof *g);
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->lives = FW_BOULDER_LIVES;
    g->facing = 1;
    g->banner = READY_WAIT;
    load_level(g, 0);
    g->banner = READY_WAIT;           /* load_level cleared it */
}

void fw_boulder_init(FwBoulder *g, int width, int height, uint32_t seed){
    g->width = width;
    g->height = height;
    new_game(g, seed);
}

static void die(FwBoulder *g){
    if (g->phase != FW_GAME_PLAYING) return;
    if (--g->lives <= 0) {
        g->lives = 0;
        g->phase = FW_GAME_OVER;
        g->won = false;
    } else {
        g->banner = BANNER_WAIT;      /* same cave again, score kept */
        g->banner_kind = 1;
        g->pending_x = g->pending_y = 0;
    }
}

static void clear_level(FwBoulder *g){
    g->score += (uint32_t)(g->time_left * FW_GAME_TICK_MS / 1000);   /* time bonus */
    if (g->level + 1 >= FW_BOULDER_LEVELS) {
        g->phase = FW_GAME_OVER;
        g->won = true;
    } else {
        load_level(g, g->level + 1);
        g->banner = BANNER_WAIT;
        g->banner_kind = 2;
    }
}

/* An enemy blown up by a falling rock/diamond: 3x3 around it turns to
 * diamonds (butterfly) or empty space (firefly); steel survives, and the
 * miner inside the blast dies too. */
static void explode(FwBoulder *g, FwBoulderEnemy *e){
    uint8_t fill = e->kind ? FW_BD_DIAMOND : FW_BD_EMPTY;
    e->alive = false;
    for (int y = e->y - 1; y <= e->y + 1; ++y)
        for (int x = e->x - 1; x <= e->x + 1; ++x) {
            if (!inside(x, y) || tile(g, x, y) == FW_BD_STEEL) continue;
            if (tile(g, x, y) == FW_BD_EXIT) continue;
            g->cell[y][x] = fill;
            FwBoulderEnemy *other = enemy_at(g, x, y);
            if (other) other->alive = false;
        }
    if (g->px >= e->x - 1 && g->px <= e->x + 1 && g->py >= e->y - 1 && g->py <= e->y + 1)
        die(g);
}

/* Gravity for every rock and diamond, bottom row first so a column falls
 * one cell a step. A falling one kills the miner or an enemy below it; a
 * resting one on a round top rolls sideways when both cells are free. */
static void physics(FwBoulder *g){
    for (int y = FW_BOULDER_ROWS - 2; y >= 0; --y)
        for (int x = 0; x < FW_BOULDER_COLS; ++x) {
            uint8_t c = g->cell[y][x], t = (uint8_t)(c & ~FW_BD_FALLING);
            bool falling = (c & FW_BD_FALLING) != 0;
            if (t != FW_BD_ROCK && t != FW_BD_DIAMOND) continue;
            if (g->phase != FW_GAME_PLAYING || g->banner > 0) return;
            if (x == g->px && y + 1 == g->py) {
                if (falling) {
                    g->cell[y][x] = FW_BD_EMPTY;
                    g->cell[y + 1][x] = t;
                    die(g);
                    return;
                }
                continue;             /* resting on the miner's head: safe */
            }
            {
                FwBoulderEnemy *e = enemy_at(g, x, y + 1);
                if (e) {
                    if (falling) {
                        g->cell[y][x] = FW_BD_EMPTY;
                        explode(g, e);
                        return;
                    }
                    continue;
                }
            }
            if (tile(g, x, y + 1) == FW_BD_EMPTY) {
                g->cell[y][x] = FW_BD_EMPTY;
                g->cell[y + 1][x] = (uint8_t)(t | FW_BD_FALLING);
            } else if (is_round(tile(g, x, y + 1))) {
                /* roll: try the side the parity picks first, then the other */
                int first = ((x + y + (int)(g->ticks / FW_BOULDER_STEP_TICKS)) & 1) ? 1 : -1;
                bool moved = false;
                for (int i = 0; i < 2 && !moved; ++i) {
                    int dx = i ? -first : first;
                    if (tile(g, x + dx, y) == FW_BD_EMPTY &&
                        tile(g, x + dx, y + 1) == FW_BD_EMPTY &&
                        !(x + dx == g->px && y == g->py) &&
                        !(x + dx == g->px && y + 1 == g->py) &&
                        !enemy_at(g, x + dx, y) && !enemy_at(g, x + dx, y + 1)) {
                        g->cell[y][x] = FW_BD_EMPTY;
                        g->cell[y][x + dx] = (uint8_t)(t | FW_BD_FALLING);
                        moved = true;
                    }
                }
                if (!moved) g->cell[y][x] = t;   /* landed */
            } else {
                g->cell[y][x] = t;               /* landed */
            }
        }
}

/* Wall followers: firefly turns left first, butterfly right first. They
 * move through empty space and dug dirt alike (the cell they leave is
 * empty), never through rock, diamond, wall or the exit. */
static void move_enemies(FwBoulder *g){
    static const int8_t DX[4] = {0, 1, 0, -1}, DY[4] = {-1, 0, 1, 0};
    for (int i = 0; i < g->enemies; ++i) {
        FwBoulderEnemy *e = &g->enemy[i];
        if (!e->alive) continue;
        if (g->phase != FW_GAME_PLAYING || g->banner > 0) return;
        for (int turn = 0; turn < 4; ++turn) {
            int dir = e->kind ? (e->dir + 1 - turn) & 3     /* right, straight, left, back */
                              : (e->dir + 3 + turn) & 3;    /* left, straight, right, back */
            int nx = e->x + DX[dir], ny = e->y + DY[dir];
            if (nx == g->px && ny == g->py) {
                e->x = (int8_t)nx;
                e->y = (int8_t)ny;
                e->dir = (int8_t)dir;
                die(g);
                return;
            }
            if (tile(g, nx, ny) == FW_BD_EMPTY && !enemy_at(g, nx, ny)) {
                e->x = (int8_t)nx;
                e->y = (int8_t)ny;
                e->dir = (int8_t)dir;
                break;
            }
        }
    }
}

static void move_miner(FwBoulder *g){
    int dx = g->pending_x, dy = g->pending_y, nx, ny;
    uint8_t t;
    g->pending_x = g->pending_y = 0;
    if (!dx && !dy) return;
    if (dx) g->facing = (int8_t)dx;
    nx = g->px + dx;
    ny = g->py + dy;
    if (enemy_at(g, nx, ny)) {
        die(g);
        return;
    }
    t = tile(g, nx, ny);
    switch (t) {
    case FW_BD_EMPTY:
    case FW_BD_DIRT:
        g->cell[ny][nx] = FW_BD_EMPTY;
        g->px = nx;
        g->py = ny;
        break;
    case FW_BD_DIAMOND:
        if (g->cell[ny][nx] & FW_BD_FALLING) {   /* caught mid-fall from the side is still a catch */
            /* a falling diamond kills from above only; from the side it is caught */
        }
        g->cell[ny][nx] = FW_BD_EMPTY;
        g->px = nx;
        g->py = ny;
        ++g->diamonds;
        g->score += g->diamonds > g->quota ? 25u : 10u;
        break;
    case FW_BD_ROCK:
        /* push sideways into empty space (never a falling rock) */
        if (dy == 0 && !(g->cell[ny][nx] & FW_BD_FALLING) &&
            tile(g, nx + dx, ny) == FW_BD_EMPTY && !enemy_at(g, nx + dx, ny) &&
            !(nx + dx == g->px && ny == g->py)) {
            g->cell[ny][nx + dx] = FW_BD_ROCK;
            g->cell[ny][nx] = FW_BD_EMPTY;
            g->px = nx;
            g->py = ny;
        }
        break;
    case FW_BD_EXIT:
        if (g->diamonds >= g->quota) {
            g->px = nx;
            g->py = ny;
            clear_level(g);
        }
        break;
    default:                          /* wall / steel */
        break;
    }
}

void fw_boulder_tick(FwBoulder *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    ++g->ticks;
    if (p->key == FW_KEY_RESTART ||
        (g->phase == FW_GAME_OVER && (p->action || p->key != FW_KEY_NONE))) {
        new_game(g, g->rng * 1664525u + 1013904223u);
        g->phase = FW_GAME_PLAYING;
        g->banner = 0;
        return;
    }
    /* latch a direction: a tap shorter than a cave step is not lost */
    if (p->held & FW_HELD_LEFT) { g->pending_x = -1; g->pending_y = 0; }
    else if (p->held & FW_HELD_RIGHT) { g->pending_x = 1; g->pending_y = 0; }
    else if (p->held & FW_HELD_UP) { g->pending_x = 0; g->pending_y = -1; }
    else if (p->held & FW_HELD_DOWN) { g->pending_x = 0; g->pending_y = 1; }
    switch (p->key) {
    case FW_KEY_LEFT: g->pending_x = -1; g->pending_y = 0; break;
    case FW_KEY_RIGHT: g->pending_x = 1; g->pending_y = 0; break;
    case FW_KEY_UP: g->pending_x = 0; g->pending_y = -1; break;
    case FW_KEY_DOWN: g->pending_x = 0; g->pending_y = 1; break;
    default: break;
    }
    if (g->phase == FW_GAME_READY) {
        if (p->action || p->held || p->key != FW_KEY_NONE || --g->banner <= 0) {
            g->phase = FW_GAME_PLAYING;
            g->banner = 0;
        }
        return;
    }
    if (g->phase != FW_GAME_PLAYING) return;
    if (g->banner > 0) {              /* death / level-clear pause */
        if (--g->banner == 0 && g->banner_kind == 1 && g->lives > 0)
            load_level(g, g->level);  /* retry the cave, score kept */
        return;
    }
    if (--g->time_left <= 0) {
        die(g);
        return;
    }
    if (++g->step < FW_BOULDER_STEP_TICKS) return;
    g->step = 0;
    move_miner(g);
    if (g->phase != FW_GAME_PLAYING || g->banner > 0) return;
    physics(g);
    if (g->phase != FW_GAME_PLAYING || g->banner > 0) return;
    if ((g->ticks / FW_BOULDER_STEP_TICKS) % 2 == 0) move_enemies(g);
}

/* ------------------------------------------------------------ drawing */

static void draw_tile(const FwBoulder *g, const FwSurface *s, int x, int y, int px, int py){
    uint8_t t = tile(g, x, y);
    switch (t) {
    case FW_BD_DIRT:
        fw_fill_rect(s, px, py, 8, 8, DIRT);
        fw_fill_rect(s, px + ((x * 3 + y) % 6), py + ((x + y * 5) % 6), 2, 1, DIRT_DOT);
        fw_fill_rect(s, px + ((x * 5 + y * 2) % 6), py + ((x * 2 + y * 3) % 6), 1, 1, DIRT_DOT);
        break;
    case FW_BD_WALL:
        fw_fill_rect(s, px, py, 8, 8, BRICK);
        fw_hline(s, px, py + 3, 8, BRICK_LINE);
        fw_hline(s, px, py + 7, 8, BRICK_LINE);
        fw_vline(s, px + ((y & 1) ? 2 : 5), py, 4, BRICK_LINE);
        fw_vline(s, px + ((y & 1) ? 6 : 1), py + 4, 4, BRICK_LINE);
        break;
    case FW_BD_STEEL:
        fw_fill_rect(s, px, py, 8, 8, STEEL);
        fw_hline(s, px, py, 8, STEEL_LIT);
        fw_vline(s, px, py, 8, STEEL_LIT);
        fw_fill_rect(s, px + 3, py + 3, 2, 2, STEEL_LIT);
        break;
    case FW_BD_ROCK:
        fw_fill_rect(s, px + 1, py + 1, 6, 6, ROCK);
        fw_fill_rect(s, px + 2, py + 1, 4, 1, STEEL_LIT);
        fw_fill_rect(s, px + 1, py + 5, 6, 2, ROCK_DARK);
        fw_fill_rect(s, px + 2, py + 3, 1, 1, ROCK_DARK);
        fw_fill_rect(s, px + 5, py + 4, 1, 1, ROCK_DARK);
        break;
    case FW_BD_DIAMOND: {
        bool bright = (g->ticks / 12) % 2 == 0;
        FwRgb c = bright ? GEM : GEM_DARK;
        fw_fill_rect(s, px + 3, py, 2, 1, c);
        fw_fill_rect(s, px + 2, py + 1, 4, 1, c);
        fw_fill_rect(s, px + 1, py + 2, 6, 2, c);
        fw_fill_rect(s, px + 2, py + 4, 4, 1, c);
        fw_fill_rect(s, px + 3, py + 5, 2, 2, c);
        fw_fill_rect(s, px + 3, py + 2, 1, 1, (FwRgb){255, 255, 255});
        break;
    }
    case FW_BD_EXIT: {
        bool open = g->diamonds >= g->quota;
        FwRgb c = open && (g->ticks / 12) % 2 == 0 ? EXIT_OPEN : EXIT_CLOSED;
        fw_fill_rect(s, px, py, 8, 8, (FwRgb){24, 28, 34});
        fw_hline(s, px + 1, py, 6, c);
        fw_vline(s, px + 1, py, 8, c);
        fw_vline(s, px + 6, py, 8, c);
        fw_fill_rect(s, px + 3, py + 2, 2, 6, open ? c : EXIT_CLOSED);
        break;
    }
    default:
        break;
    }
}

static void draw_miner(const FwBoulder *g, const FwSurface *s, int px, int py){
    fw_fill_rect(s, px + 2, py, 4, 2, MINER_DARK);          /* helmet */
    fw_fill_rect(s, px + 1, py + 2, 6, 1, MINER_DARK);
    fw_fill_rect(s, px + 2, py + 3, 4, 2, MINER);           /* face */
    fw_fill_rect(s, px + (g->facing > 0 ? 5 : 2), py + 3, 1, 1, (FwRgb){0, 0, 0});
    fw_fill_rect(s, px + 2, py + 5, 4, 2, (FwRgb){70, 130, 255});   /* overalls */
    fw_fill_rect(s, px + 2, py + 7, 2, 1, MINER_DARK);      /* boots */
    fw_fill_rect(s, px + 5, py + 7, 2, 1, MINER_DARK);
}

static void draw_enemy(const FwBoulder *g, const FwSurface *s, const FwBoulderEnemy *e,
                       int px, int py){
    FwRgb c = e->kind ? BUTTERFLY : FIREFLY;
    int flap = (int)((g->ticks / 6) % 2);
    fw_fill_rect(s, px + 3, py + 2, 2, 4, c);               /* body */
    fw_fill_rect(s, px + 1, py + 1 + flap, 2, 2, c);        /* wings */
    fw_fill_rect(s, px + 5, py + 1 + flap, 2, 2, c);
    fw_fill_rect(s, px + 1, py + 5 - flap, 2, 2, c);
    fw_fill_rect(s, px + 5, py + 5 - flap, 2, 2, c);
    fw_fill_rect(s, px + 3, py + 1, 1, 1, (FwRgb){255, 255, 255});
}

void fw_boulder_draw(const FwBoulder *g, const FwSurface *s){
    char text[32];
    int cam_x = g->px - FW_BOULDER_VIEW_COLS / 2;
    int cam_y = g->py - FW_BOULDER_VIEW_ROWS / 2;
    if (cam_x < 0) cam_x = 0;
    if (cam_x > FW_BOULDER_COLS - FW_BOULDER_VIEW_COLS) cam_x = FW_BOULDER_COLS - FW_BOULDER_VIEW_COLS;
    if (cam_y < 0) cam_y = 0;
    if (cam_y > FW_BOULDER_ROWS - FW_BOULDER_VIEW_ROWS) cam_y = FW_BOULDER_ROWS - FW_BOULDER_VIEW_ROWS;
    fw_clear(s);
    snprintf(text, sizeof text, "GEM %d/%d", g->diamonds, g->quota);
    fw_text_draw(s, 0, 0, text, GEM, 1);
    snprintf(text, sizeof text, "L%d %lu", g->level + 1, (unsigned long)g->score);
    fw_text_draw(s, 54, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "%d %d", g->lives,
             (g->time_left * FW_GAME_TICK_MS + 999) / 1000);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);
    fw_hline(s, 0, FW_BOULDER_TOP - 1, g->width, BORDER);
    for (int vy = 0; vy < FW_BOULDER_VIEW_ROWS; ++vy)
        for (int vx = 0; vx < FW_BOULDER_VIEW_COLS; ++vx)
            draw_tile(g, s, cam_x + vx, cam_y + vy, vx * FW_BOULDER_TILE,
                      FW_BOULDER_TOP + vy * FW_BOULDER_TILE);
    for (int i = 0; i < g->enemies; ++i) {
        const FwBoulderEnemy *e = &g->enemy[i];
        if (e->alive && e->x >= cam_x && e->x < cam_x + FW_BOULDER_VIEW_COLS &&
            e->y >= cam_y && e->y < cam_y + FW_BOULDER_VIEW_ROWS)
            draw_enemy(g, s, e, (e->x - cam_x) * FW_BOULDER_TILE,
                       FW_BOULDER_TOP + (e->y - cam_y) * FW_BOULDER_TILE);
    }
    if (g->banner == 0 || g->phase != FW_GAME_PLAYING)
        draw_miner(g, s, (g->px - cam_x) * FW_BOULDER_TILE,
                   FW_BOULDER_TOP + (g->py - cam_y) * FW_BOULDER_TILE);
    if (g->phase != FW_GAME_PLAYING || g->banner > 0) {
        const char *banner = g->phase == FW_GAME_READY ? "BOULDER DASH"
                             : g->phase == FW_GAME_OVER ? (g->won ? "YOU WIN!" : "GAME OVER")
                             : g->banner_kind == 2 ? "LEVEL CLEAR!" : "OUCH!";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
