/* Space Invaders for the owner's own wall: the classic formation march on
 * the 128x64 panel -- eleven by five invaders stepping sideways, dropping
 * and reversing at the edges, quickening as their numbers fall; a cannon
 * under four destructible shields; one shot at a time against the
 * invaders' answering fire; a mystery ship crossing the top for bonus
 * points; three lives (an extra one every 1500 points), levels that start
 * lower and faster, and game over when the lives run out or the formation
 * reaches the cannon. Sprites are drawn for this project (no original
 * assets). Fixed 20 ms ticks, positions in 1/256 px where they move
 * smoothly, no allocation: the whole state is one small struct. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define HUD_H 8                       /* score / lives strip */
#define INV_W 7
#define INV_H 5
#define STEP_X 10                     /* invader pitch */
#define STEP_Y 6
#define FORM_W ((FW_INVADERS_COLS - 1) * STEP_X + INV_W)   /* 107 */
#define FORM_TOP 11                   /* first row at level 1 */
#define EDGE 2                        /* formation keeps this far from the sides */
#define MARCH 2                       /* px a step */
#define DROP 2                        /* px a descent */
#define CANNON_W 11
#define CANNON_H 5
#define SHIELD_W 12
#define SHIELD_H 6
#define MAX_ESHOTS 4
#define CANNON_SPEED (7 * Q / 4)      /* 1.75 px a tick */
#define DRAG_SPEED (3 * Q)
#define SHOT_SPEED (5 * Q / 2)        /* 2.5 px a tick up */
#define ESHOT_SPEED Q                 /* 1 px a tick down */
#define MYSTERY_SPEED Q               /* 1 px a tick */
#define MYSTERY_W 12
#define MYSTERY_H 4
#define MYSTERY_Y HUD_H
#define READY_WAIT 60                 /* 1.2 s */
#define DEATH_WAIT 70
#define LEVEL_WAIT 80
#define EXTRA_EVERY 1500

static const uint8_t POINTS[FW_INVADERS_ROWS] = {30, 20, 20, 10, 10};
static const FwRgb ROW_COLOR[FW_INVADERS_ROWS] = {
    {255, 80, 160}, {255, 160, 0}, {0, 220, 255}, {80, 255, 80}, {80, 255, 80},
};
static const FwRgb WHITE = {255, 255, 255}, HUD = {150, 150, 150}, GREEN = {60, 230, 90},
                   YELLOW = {255, 220, 0}, MAGENTA = {255, 60, 200}, RED = {255, 60, 60},
                   GROUND = {40, 120, 60}, BANNER = {255, 200, 0};

/* Three invader kinds, two marching frames each, 7x5, bit 6 = leftmost.
 * Drawn for this project. */
static const uint8_t SPRITE[3][2][INV_H] = {
    {   /* top row: the scout */
        {0x1C, 0x3E, 0x5D, 0x7F, 0x22},
        {0x1C, 0x3E, 0x5D, 0x7F, 0x14},
    },
    {   /* middle rows: the crab */
        {0x22, 0x1C, 0x3E, 0x5D, 0x7F},
        {0x22, 0x1C, 0x3E, 0x5D, 0x63},
    },
    {   /* bottom rows: the brute */
        {0x3E, 0x7F, 0x5D, 0x7F, 0x63},
        {0x3E, 0x7F, 0x5D, 0x7F, 0x36},
    },
};
static const uint16_t CANNON[CANNON_H] = {0x020, 0x070, 0x7FF, 0x7FF, 0x7FF};   /* 11 wide, bit 10 leftmost */
static const uint16_t MYSTERY[MYSTERY_H] = {0x1F8, 0x7FC, 0xFFF, 0x5A5};        /* 12 wide, bit 11 leftmost */
/* A shield: 12x6 with sloped shoulders and the classic notch underneath. */
static const uint16_t SHIELD_SHAPE[SHIELD_H] = {0x0FF0, 0x1FF8, 0x1FF8, 0x1FF8, 0x1E78, 0x1C38};

int fw_invaders_invader_x(const FwInvaders *g, int col){ return g->form_x + col * STEP_X; }
int fw_invaders_invader_y(const FwInvaders *g, int row){ return g->form_y + row * STEP_Y; }
int fw_invaders_shield_x(const FwInvaders *g, int i){
    int span = g->width - 2 * 14 - SHIELD_W;
    return 14 + (FW_INVADERS_SHIELDS > 1 ? span * i / (FW_INVADERS_SHIELDS - 1) : 0);
}

/* Ticks between formation steps: the fewer invaders left, the faster the
 * march (the last one fairly races), and each level starts quicker. */
int fw_invaders_step_ticks(int alive, int level){
    int t = 3 + alive * 22 / (FW_INVADERS_COLS * FW_INVADERS_ROWS) - 2 * (level - 1);
    return t < 3 ? 3 : t;
}

static void build_shields(FwInvaders *g){
    for (int i = 0; i < FW_INVADERS_SHIELDS; ++i)
        for (int r = 0; r < SHIELD_H; ++r) g->shields[i][r] = SHIELD_SHAPE[r];
}

static void clear_shots(FwInvaders *g){
    g->shot_active = false;
    for (int i = 0; i < MAX_ESHOTS; ++i) g->eshot[i].active = false;
    g->mystery_active = false;
}

static void start_level(FwInvaders *g){
    int drop = 2 * (g->level - 1);
    if (drop > 8) drop = 8;
    for (int r = 0; r < FW_INVADERS_ROWS; ++r)
        g->alive[r] = (uint16_t)((1u << FW_INVADERS_COLS) - 1);
    g->alive_count = FW_INVADERS_COLS * FW_INVADERS_ROWS;
    g->form_x = (g->width - FORM_W) / 2;
    g->form_y = FORM_TOP + drop;
    g->form_dir = 1;
    g->frame = 0;
    g->step_timer = fw_invaders_step_ticks(g->alive_count, g->level);
    g->fire_timer = 50;
    g->mystery_timer = (int)game_range(&g->rng, 800, 1300);   /* 16-26 s in */
    build_shields(g);
    clear_shots(g);
    g->cannon_x = (g->width - CANNON_W) / 2 * Q;
    g->boom_timer = 0;
    g->cannon_boom = false;
    g->phase = FW_GAME_READY;
    g->wait = g->level == 1 && g->score == 0 ? READY_WAIT : LEVEL_WAIT;
}

void fw_invaders_init(FwInvaders *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->score = 0;
    g->lives = FW_INVADERS_LIVES;
    g->level = 1;
    g->next_extra = EXTRA_EVERY;
    g->ticks = 0;
    start_level(g);
}

static void add_score(FwInvaders *g, int points){
    g->score += (uint32_t)points;
    if (g->score >= (uint32_t)g->next_extra) {
        g->next_extra += EXTRA_EVERY;
        if (g->lives < 6) ++g->lives;         /* the extra cannon */
    }
}

/* ------------------------------------------------------------ shields */

/* Is there shield at panel (x, y)? */
static bool shield_at(const FwInvaders *g, int x, int y){
    int r = y - FW_INVADERS_SHIELD_Y;
    if (r < 0 || r >= SHIELD_H) return false;
    for (int i = 0; i < FW_INVADERS_SHIELDS; ++i) {
        int c = x - fw_invaders_shield_x(g, i);
        if (c >= 0 && c < SHIELD_W) return (g->shields[i][r] >> (SHIELD_W - 1 - c)) & 1;
    }
    return false;
}

/* A shot bites a ragged chunk out of a shield around (x, y). */
static void erode(FwInvaders *g, int x, int y){
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
            int r, px = x + dx, py = y + dy;
            if ((dx == -2 || dx == 2) && (dy == -2 || dy == 2)) continue;   /* round the bite */
            r = py - FW_INVADERS_SHIELD_Y;
            if (r < 0 || r >= SHIELD_H) continue;
            for (int i = 0; i < FW_INVADERS_SHIELDS; ++i) {
                int c = px - fw_invaders_shield_x(g, i);
                if (c >= 0 && c < SHIELD_W)
                    g->shields[i][r] = (uint16_t)(g->shields[i][r] & ~(1u << (SHIELD_W - 1 - c)));
            }
        }
}

/* Invaders marching through a shield eat what they touch. */
static void eat_shields(FwInvaders *g){
    for (int r = 0; r < FW_INVADERS_ROWS; ++r)
        for (int c = 0; c < FW_INVADERS_COLS; ++c) {
            int x, y;
            if (!(g->alive[r] & (1u << c))) continue;
            x = fw_invaders_invader_x(g, c);
            y = fw_invaders_invader_y(g, r);
            for (int dy = 0; dy < INV_H; ++dy)
                for (int dx = 0; dx < INV_W; ++dx) {
                    int py = y + dy - FW_INVADERS_SHIELD_Y, px = x + dx;
                    if (py < 0 || py >= SHIELD_H) continue;
                    for (int i = 0; i < FW_INVADERS_SHIELDS; ++i) {
                        int sc = px - fw_invaders_shield_x(g, i);
                        if (sc >= 0 && sc < SHIELD_W)
                            g->shields[i][py] = (uint16_t)(g->shields[i][py] & ~(1u << (SHIELD_W - 1 - sc)));
                    }
                }
        }
}

/* ------------------------------------------------------------ formation */

static int edge_col(const FwInvaders *g, bool rightmost){
    int best = rightmost ? -1 : FW_INVADERS_COLS;
    for (int r = 0; r < FW_INVADERS_ROWS; ++r)
        for (int c = 0; c < FW_INVADERS_COLS; ++c)
            if ((g->alive[r] & (1u << c)) && (rightmost ? c > best : c < best)) best = c;
    return best;
}

static int bottom_y(const FwInvaders *g){
    int y = 0;
    for (int r = 0; r < FW_INVADERS_ROWS; ++r)
        if (g->alive[r]) y = fw_invaders_invader_y(g, r) + INV_H;
    return y;
}

static void march(FwInvaders *g){
    if (--g->step_timer > 0) return;
    g->step_timer = fw_invaders_step_ticks(g->alive_count, g->level);
    g->frame ^= 1;
    if (g->form_dir > 0) {
        int c = edge_col(g, true);
        if (fw_invaders_invader_x(g, c) + INV_W + MARCH > g->width - EDGE) {
            g->form_dir = -1;
            g->form_y += DROP;
        } else g->form_x += MARCH;
    } else {
        int c = edge_col(g, false);
        if (fw_invaders_invader_x(g, c) - MARCH < EDGE) {
            g->form_dir = 1;
            g->form_y += DROP;
        } else g->form_x -= MARCH;
    }
    eat_shields(g);
    if (bottom_y(g) >= FW_INVADERS_CANNON_Y) g->phase = FW_GAME_OVER;   /* they have landed */
}

/* The bottom-most living invader of a column, or -1. */
static int bottom_row(const FwInvaders *g, int col){
    for (int r = FW_INVADERS_ROWS - 1; r >= 0; --r)
        if (g->alive[r] & (1u << col)) return r;
    return -1;
}

static void enemy_fire(FwInvaders *g){
    int cap = 1 + g->level;                 /* 2 answering shots at level 1 */
    int on = 0, col = -1, row, gap;
    if (cap > MAX_ESHOTS) cap = MAX_ESHOTS;
    if (--g->fire_timer > 0) return;
    gap = 95 - 8 * g->level - (FW_INVADERS_COLS * FW_INVADERS_ROWS - g->alive_count) / 2;
    g->fire_timer = gap < 28 ? 28 : gap;
    for (int i = 0; i < MAX_ESHOTS; ++i) on += g->eshot[i].active;
    if (on >= cap || !g->alive_count) return;
    if (game_rand(&g->rng) % 3 == 0) {      /* a third of the shots aim near the cannon */
        int cannon_cx = (int)(g->cannon_x / Q) + CANNON_W / 2, best = 1 << 30;
        for (int c = 0; c < FW_INVADERS_COLS; ++c) {
            int d;
            if (bottom_row(g, c) < 0) continue;
            d = fw_invaders_invader_x(g, c) + INV_W / 2 - cannon_cx;
            if (d < 0) d = -d;
            if (d < best) { best = d; col = c; }
        }
    } else {
        int tries = 0;
        do col = (int)game_range(&g->rng, 0, FW_INVADERS_COLS - 1);
        while (bottom_row(g, col) < 0 && ++tries < 24);
        if (bottom_row(g, col) < 0) return;
    }
    row = bottom_row(g, col);
    for (int i = 0; i < MAX_ESHOTS; ++i)
        if (!g->eshot[i].active) {
            g->eshot[i].active = true;
            g->eshot[i].x = (fw_invaders_invader_x(g, col) + INV_W / 2) * Q;
            g->eshot[i].y = (fw_invaders_invader_y(g, row) + INV_H) * Q;
            return;
        }
}

/* ------------------------------------------------------------ shots */

static void kill_invader(FwInvaders *g, int row, int col){
    g->alive[row] = (uint16_t)(g->alive[row] & ~(1u << col));
    --g->alive_count;
    add_score(g, POINTS[row]);
    g->boom_x = fw_invaders_invader_x(g, col);
    g->boom_y = fw_invaders_invader_y(g, row);
    g->boom_timer = 8;
    if (!g->alive_count) {                  /* the wave is cleared */
        ++g->level;
        start_level(g);
    }
}

/* The cannon's shot, a pixel at a time so it cannot jump through anything. */
static void move_shot(FwInvaders *g){
    int steps = (int)(SHOT_SPEED / Q) + 1;
    if (!g->shot_active) return;
    for (int i = 0; i < steps && g->shot_active; ++i) {
        int x, y;
        g->shot_y -= SHOT_SPEED / steps;
        x = (int)(g->shot_x / Q);
        y = (int)(g->shot_y / Q);
        if (y < HUD_H) { g->shot_active = false; return; }
        if (g->mystery_active && y >= MYSTERY_Y && y < MYSTERY_Y + MYSTERY_H &&
            x >= (int)(g->mystery_x / Q) && x < (int)(g->mystery_x / Q) + MYSTERY_W) {
            static const uint8_t bonus[4] = {50, 100, 150, 0};   /* 0 = 300 */
            int b = bonus[game_rand(&g->rng) & 3];
            add_score(g, b ? b : 300);
            g->boom_x = (int)(g->mystery_x / Q);
            g->boom_y = MYSTERY_Y;
            g->boom_timer = 12;
            g->mystery_active = false;
            g->mystery_timer = (int)game_range(&g->rng, 900, 1400);
            g->shot_active = false;
            return;
        }
        for (int r = 0; r < FW_INVADERS_ROWS && g->shot_active; ++r) {
            int iy = fw_invaders_invader_y(g, r);
            if (y < iy || y >= iy + INV_H) continue;
            for (int c = 0; c < FW_INVADERS_COLS; ++c) {
                int ix = fw_invaders_invader_x(g, c);
                if ((g->alive[r] & (1u << c)) && x >= ix && x < ix + INV_W) {
                    g->shot_active = false;
                    kill_invader(g, r, c);
                    return;
                }
            }
        }
        if (shield_at(g, x, y)) {
            erode(g, x, y);
            g->shot_active = false;
            return;
        }
        for (int i = 0; i < MAX_ESHOTS; ++i)    /* shots cancel each other out */
            if (g->eshot[i].active && abs32(g->eshot[i].x - g->shot_x) < Q &&
                abs32(g->eshot[i].y - g->shot_y) < 3 * Q) {
                g->eshot[i].active = false;
                g->shot_active = false;
                return;
            }
    }
}

static void cannon_hit(FwInvaders *g){
    if (--g->lives <= 0) {
        g->lives = 0;
        g->phase = FW_GAME_OVER;
        g->cannon_boom = true;
        return;
    }
    clear_shots(g);
    g->cannon_x = (g->width - CANNON_W) / 2 * Q;
    g->cannon_boom = true;
    g->phase = FW_GAME_READY;
    g->wait = DEATH_WAIT;
}

static void move_eshots(FwInvaders *g){
    int steps = (int)(ESHOT_SPEED / Q) + 1;
    for (int i = 0; i < MAX_ESHOTS; ++i) {
        if (!g->eshot[i].active) continue;
        for (int s = 0; s < steps && g->eshot[i].active && g->phase == FW_GAME_PLAYING; ++s) {
            int x, y, cx;
            g->eshot[i].y += ESHOT_SPEED / steps;
            x = (int)(g->eshot[i].x / Q);
            y = (int)(g->eshot[i].y / Q);
            if (y >= g->height - 1) { g->eshot[i].active = false; break; }
            if (shield_at(g, x, y)) {
                erode(g, x, y);
                g->eshot[i].active = false;
                break;
            }
            cx = (int)(g->cannon_x / Q);
            if (y >= FW_INVADERS_CANNON_Y && y < FW_INVADERS_CANNON_Y + CANNON_H &&
                x >= cx && x < cx + CANNON_W) {
                g->eshot[i].active = false;
                cannon_hit(g);
            }
        }
    }
}

static void mystery(FwInvaders *g){
    if (g->mystery_active) {
        g->mystery_x += g->mystery_dir * MYSTERY_SPEED;
        if (g->mystery_x > g->width * Q || g->mystery_x < -MYSTERY_W * Q) {
            g->mystery_active = false;
            g->mystery_timer = (int)game_range(&g->rng, 900, 1400);
        }
    } else if (--g->mystery_timer <= 0) {
        g->mystery_active = true;
        g->mystery_dir = (game_rand(&g->rng) & 1) ? 1 : -1;
        g->mystery_x = g->mystery_dir > 0 ? -MYSTERY_W * Q : g->width * Q;
    }
}

/* ------------------------------------------------------------ tick */

void fw_invaders_tick(FwInvaders *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    bool fire_held = (p->held & FW_HELD_ATTACK) != 0;
    bool fire_edge = fire_held && !(g->prev_held & FW_HELD_ATTACK);
    int dir = p->dir;
    ++g->ticks;
    g->prev_held = p->held;
    if (p->held & FW_HELD_LEFT) dir = -1;
    if (p->held & FW_HELD_RIGHT) dir = 1;
    if (g->boom_timer > 0) --g->boom_timer;
    if (g->fire_cd > 0) --g->fire_cd;

    if (g->phase == FW_GAME_OVER) {
        if (p->action || fire_edge) {
            uint32_t rng = g->rng;
            fw_invaders_init(g, g->width, g->height, rng);
        }
        return;
    }
    /* the cannon answers in every phase but game over */
    if (p->target != FW_GAME_NO_TARGET) {
        int32_t want = ((int32_t)p->target - CANNON_W / 2) * Q;
        g->cannon_x += clamp32(want - g->cannon_x, -DRAG_SPEED, DRAG_SPEED);
    } else g->cannon_x += dir * CANNON_SPEED;
    g->cannon_x = clamp32(g->cannon_x, 0, (g->width - CANNON_W) * Q);

    if (g->phase == FW_GAME_READY) {
        if (p->action || fire_edge || --g->wait <= 0) {
            g->phase = FW_GAME_PLAYING;
            g->cannon_boom = false;
        }
        return;
    }
    if ((fire_held || p->action) && !g->shot_active && !g->fire_cd) {
        g->shot_active = true;
        g->shot_x = g->cannon_x + (CANNON_W / 2) * Q;
        g->shot_y = (FW_INVADERS_CANNON_Y - 1) * Q;
        g->fire_cd = 4;
    }
    march(g);
    if (g->phase != FW_GAME_PLAYING) return;    /* they landed */
    enemy_fire(g);
    mystery(g);
    move_shot(g);
    if (g->phase == FW_GAME_PLAYING) move_eshots(g);
}

/* ------------------------------------------------------------ draw */

/* A sprite row as runs of one colour (the canvas only ships changed px). */
static void draw_bits(const FwSurface *s, int x, int y, uint32_t bits, int w, FwRgb c){
    int run = 0;
    for (int i = 0; i <= w; ++i) {
        bool on = i < w && (bits >> (w - 1 - i)) & 1;
        if (on) ++run;
        else if (run) {
            fw_fill_rect(s, x + i - run, y, run, 1, c);
            run = 0;
        }
    }
}

static void draw_boom(const FwSurface *s, int x, int y, int w){
    static const int8_t spark[8][2] = {{0,0},{3,0},{6,0},{1,2},{5,2},{0,4},{3,4},{6,4}};
    for (int i = 0; i < 8; ++i) {
        int px = x + spark[i][0] * w / 7;
        fw_fill_rect(s, px, y + spark[i][1], 1, 1, YELLOW);
    }
    fw_fill_rect(s, x + w / 2 - 1, y + 2, 3, 1, WHITE);
}

void fw_invaders_draw(const FwInvaders *g, const FwSurface *s){
    char text[24];
    int cx = (int)(g->cannon_x / Q);
    fw_clear(s);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, HUD, 1);
    snprintf(text, sizeof text, "L%d", g->level);
    fw_text_draw(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 0, text, HUD, 1);
    for (int i = 0; i < g->lives - 1 && i < 5; ++i) {   /* spare cannons */
        int x = g->width - 9 - 10 * i;
        draw_bits(s, x, 3, 0x38, 7, GREEN);
        draw_bits(s, x, 4, 0x7F, 7, GREEN);
        draw_bits(s, x, 5, 0x7F, 7, GREEN);
    }
    if (g->mystery_active)
        for (int r = 0; r < MYSTERY_H; ++r)
            draw_bits(s, (int)(g->mystery_x / Q), MYSTERY_Y + r, MYSTERY[r], MYSTERY_W, RED);
    for (int r = 0; r < FW_INVADERS_ROWS; ++r) {
        int kind = r == 0 ? 0 : r <= 2 ? 1 : 2;
        for (int c = 0; c < FW_INVADERS_COLS; ++c)
            if (g->alive[r] & (1u << c))
                for (int i = 0; i < INV_H; ++i)
                    draw_bits(s, fw_invaders_invader_x(g, c), fw_invaders_invader_y(g, r) + i,
                              SPRITE[kind][g->frame][i], INV_W, ROW_COLOR[r]);
    }
    for (int i = 0; i < FW_INVADERS_SHIELDS; ++i)
        for (int r = 0; r < SHIELD_H; ++r)
            draw_bits(s, fw_invaders_shield_x(g, i), FW_INVADERS_SHIELD_Y + r,
                      g->shields[i][r], SHIELD_W, GREEN);
    if (g->boom_timer > 0) draw_boom(s, g->boom_x, g->boom_y, INV_W);
    if (g->shot_active) fw_fill_rect(s, (int)(g->shot_x / Q), (int)(g->shot_y / Q) - 3, 1, 4, WHITE);
    for (int i = 0; i < MAX_ESHOTS; ++i)
        if (g->eshot[i].active) {   /* a zigzag bolt */
            int x = (int)(g->eshot[i].x / Q), y = (int)(g->eshot[i].y / Q);
            fw_fill_rect(s, x, y - 3, 1, 2, MAGENTA);
            fw_fill_rect(s, x + ((g->ticks / 4 + i) & 1 ? 1 : -1), y - 1, 1, 2, MAGENTA);
        }
    if (g->cannon_boom && g->phase != FW_GAME_PLAYING) draw_boom(s, cx + 2, FW_INVADERS_CANNON_Y, INV_W);
    else
        for (int r = 0; r < CANNON_H; ++r)
            draw_bits(s, cx, FW_INVADERS_CANNON_Y + r, CANNON[r], CANNON_W, GREEN);
    fw_hline(s, 0, g->height - 1, g->width, GROUND);
    if (g->phase == FW_GAME_OVER) {
        static const char over[] = "GAME OVER";
        fw_text_draw_bg(s, (g->width - (int)(sizeof over - 1) * FW_FONT_ADVANCE) / 2, g->height / 2 - 4,
                        over, BANNER, (FwRgb){0, 0, 0}, 1);
    } else if (g->phase == FW_GAME_READY && !g->cannon_boom) {
        snprintf(text, sizeof text, "LEVEL %d", g->level);
        fw_text_draw_bg(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, g->height / 2 - 4,
                        text, BANNER, (FwRgb){0, 0, 0}, 1);
    }
}
