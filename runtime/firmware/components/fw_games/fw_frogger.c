/* Frogger: five home bays over a river of logs and diving turtles, a
 * median, five road lanes of cars and trucks and a start bank, on the
 * 128x64 panel (8 px HUD, thirteen 4 px rows, timer bar). The frog hops
 * on an 8x4 grid from the phone D-pad (held buttons, repeating while
 * held) or queued key presses; on the river the log or turtles carry it
 * in 1/256 px, and water, traffic, a filled bay, the hedge, being
 * carried off the edge or the clock cost a life. Fifty points and a
 * time bonus a home, a bonus fly now and then, a thousand and faster,
 * tighter lanes a level. No allocation; lanes are a flash table plus a
 * phase each, objects repeat every period px. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define LEVEL_WAIT 75                 /* 1.5 s between levels */
#define DEAD_WAIT 50                  /* 1 s of death animation */
#define HOP_CD 7                      /* 140 ms between hops */
#define EXTRA_EVERY 5000
#define FLY_POINTS 200
#define HOME_POINTS 50
#define LEVEL_POINTS 1000

/* Lane kinds. */
enum { L_TURTLE, L_LOG, L_CAR, L_TRUCK };

typedef struct {
    int8_t dir;                       /* -1 left, +1 right */
    uint8_t kind;
    int16_t speed;                    /* 1/256 px a tick at level 1 */
    uint8_t len;                      /* object length, px */
    uint8_t period;                   /* object repeat, px (gap = period-len) */
    FwRgb color;
} Lane;

/* River rows 1-5, then road rows 7-11. */
static const Lane LANES[FW_FROGGER_LANES] = {
    { -1, L_TURTLE,  95, 18, 40, { 40, 170,  90} },   /* three turtles, diving */
    { +1, L_LOG,     75, 28, 50, {140,  90,  45} },
    { -1, L_LOG,    130, 36, 60, {120,  75,  40} },   /* the long log */
    { +1, L_TURTLE, 105, 12, 36, { 40, 170,  90} },   /* two turtles, diving */
    { -1, L_LOG,     85, 22, 44, {150, 100,  50} },
    { +1, L_TRUCK,   95, 22, 46, {240, 140,  30} },
    { -1, L_CAR,    150, 11, 38, {240,  60,  60} },
    { +1, L_CAR,    230, 11, 44, {250, 210,  40} },   /* the fast one */
    { -1, L_CAR,    120, 11, 36, { 60, 200, 240} },
    { +1, L_TRUCK,   85, 22, 50, {200, 200, 215} },
};

static const FwRgb HUD = {150, 150, 150}, BANNER = {255, 200, 0};
static const FwRgb RIVER = {0, 25, 95}, RIVER_DOT = {30, 80, 170};
static const FwRgb HEDGE = {20, 110, 35}, BAY = {0, 20, 70};
static const FwRgb MEDIAN = {95, 30, 110}, BANK = {95, 30, 110};
static const FwRgb ROAD = {28, 28, 32}, DASH = {120, 120, 120};
static const FwRgb FROG = {60, 230, 80}, FROG_DARK = {25, 140, 45};

static int lane_index(int row){
    if (row >= FW_FROGGER_RIVER_FIRST && row <= FW_FROGGER_RIVER_LAST)
        return row - FW_FROGGER_RIVER_FIRST;
    if (row >= FW_FROGGER_ROAD_FIRST && row <= FW_FROGGER_ROAD_LAST)
        return 5 + row - FW_FROGGER_ROAD_FIRST;
    return -1;
}

static int32_t lane_speed(const FwFrogger *g, int lane){
    int pct = 100 + 12 * (g->level - 1);              /* faster a level... */
    if (pct > 220) pct = 220;                         /* ...to a cap */
    return (int32_t)LANES[lane].dir * LANES[lane].speed * pct / 100;
}

static int lane_period(const FwFrogger *g, int lane){
    int shrink = 2 * (g->level - 1);                  /* and tighter gaps */
    if (shrink > 8) shrink = 8;
    return LANES[lane].period - shrink;
}

int fw_frogger_home_x(int i){ return 12 + 24 * i; }   /* 12 36 60 84 108 */

int32_t fw_frogger_lane_velocity(const FwFrogger *g, int row){
    int lane = lane_index(row);
    return lane < 0 ? 0 : lane_speed(g, lane);
}

/* Floor division for a possibly negative phase, b > 0. */
static int32_t floor_div(int32_t a, int32_t b){
    int32_t q = a / b;
    return (a % b < 0) ? q - 1 : q;
}

/* Turtle groups dive in turn: only even groups, on a 6.4 s cycle offset
 * by group and lane. 0 afloat, 1 sinking/rising (still supports),
 * 2 submerged (does not). The group id follows the object as it moves. */
static int turtle_state(const FwFrogger *g, int lane, int32_t id){
    int cycle;
    if (id & 1) return 0;
    cycle = (int)(g->ticks % 320u) + (int)(id % 320) * 137 + lane * 61;
    cycle %= 320;
    if (cycle < 0) cycle += 320;
    if (cycle >= 270 && cycle < 310) return 2;
    if (cycle >= 240) return 1;
    return 0;
}

/* Calls back for every object of a lane whose [start, start+len) px
 * (1/256) meets the panel, left to right; stops early if it says so. */
typedef bool (*ObjectFn)(void *ctx, int32_t start, int state);
static void lane_objects(const FwFrogger *g, int lane, ObjectFn fn, void *ctx){
    int32_t period = (int32_t)lane_period(g, lane) * Q;
    int32_t phase = g->lane_phase[lane];
    int32_t base = phase - floor_div(phase, period) * period;   /* 0..period */
    int32_t start = base - (int32_t)LANES[lane].len * Q;
    int32_t id = -floor_div(phase, period);
    for (; start < (int32_t)g->width * Q; start += period, ++id) {
        int state = LANES[lane].kind == L_TURTLE ? turtle_state(g, lane, id) : 0;
        if (fn(ctx, start, state)) return;
    }
}

typedef struct { int32_t x, len; bool hit; } Cover;
static bool cover_fn(void *ctx, int32_t start, int state){
    Cover *c = ctx;
    if (state != 2 && c->x >= start && c->x < start + c->len) c->hit = true;
    return c->hit;
}

bool fw_frogger_lane_covers(const FwFrogger *g, int row, int x){
    int lane = lane_index(row);
    Cover c;
    int32_t period, r;
    if (lane < 0) return false;
    /* Point coverage by the repeat: objects start at phase-len (mod
     * period), so x is covered when (x-phase+len) mod period < len,
     * unless that turtle group has dived. */
    period = (int32_t)lane_period(g, lane) * Q;
    r = (int32_t)x * Q - g->lane_phase[lane] + (int32_t)LANES[lane].len * Q;
    r -= floor_div(r, period) * period;
    if (r >= (int32_t)LANES[lane].len * Q) return false;
    if (LANES[lane].kind != L_TURTLE) return true;
    c.x = (int32_t)x * Q;
    c.len = (int32_t)LANES[lane].len * Q;
    c.hit = false;
    lane_objects(g, lane, cover_fn, &c);
    return c.hit;
}

static void add_score(FwFrogger *g, uint32_t points){
    g->score += points;
    while (g->score >= g->next_extra) {               /* extra life */
        if (g->lives < 9) ++g->lives;
        g->next_extra += EXTRA_EVERY;
    }
}

static void respawn(FwFrogger *g){
    g->x = (7 * FW_FROGGER_CELL_W + 1) * Q;           /* centre 60: the middle bay */
    g->row = FW_FROGGER_START_ROW;
    g->facing = 0;
    g->hop_cd = 0;
    g->hop_anim = 0;
    g->queue_count = 0;
    g->best_row = FW_FROGGER_START_ROW;
    g->time_left = FW_FROGGER_TIME_S * 50;
}

static void die(FwFrogger *g){
    if (g->dead) return;
    if (g->lives > 0) --g->lives;
    g->dead = DEAD_WAIT;
    g->queue_count = 0;
}

static void home_reached(FwFrogger *g, int bay){
    g->homes = (uint8_t)(g->homes | (1u << bay));
    ++g->homes_filled;
    add_score(g, HOME_POINTS + 10u * (uint32_t)(g->time_left / 50));
    if (g->fly_home == bay) {
        add_score(g, FLY_POINTS);
        g->fly_home = -1;
        g->fly_wait = 500 + (int)(game_rand(&g->rng) % 500u);
    }
    if (g->homes_filled >= FW_FROGGER_HOMES) {        /* level clear */
        add_score(g, LEVEL_POINTS);
        ++g->level;
        g->homes = 0;
        g->homes_filled = 0;
        g->fly_home = -1;
        g->fly_wait = 600;
        respawn(g);
        g->phase = FW_GAME_READY;
        g->wait = LEVEL_WAIT;
        g->banner = 2;
    } else {
        respawn(g);                                   /* next frog, same level */
    }
}

static void hop(FwFrogger *g, int dx, int dy){
    int row = g->row + dy;
    int32_t x = g->x + dx * FW_FROGGER_CELL_W * Q;
    int32_t max_x = (int32_t)(g->width - FW_FROGGER_FROG_W) * Q;
    g->facing = (uint8_t)(dy < 0 ? 0 : dx > 0 ? 1 : dy > 0 ? 2 : 3);
    if (row < 0) row = 0;
    if (row > FW_FROGGER_START_ROW) row = FW_FROGGER_START_ROW;
    if (x < 0) x = 0;
    if (x > max_x) x = max_x;
    if (row == g->row && x == g->x) return;           /* against the edge */
    g->row = row;
    g->x = x;
    g->hop_cd = HOP_CD;
    g->hop_anim = 4;
    if (row < g->best_row) {                          /* 10 a new row forward */
        add_score(g, 10u * (uint32_t)(g->best_row - row));
        g->best_row = row;
    }
    if (row == FW_FROGGER_HOME_ROW) {
        int centre = (int)(g->x / Q) + FW_FROGGER_FROG_W / 2;
        int bay = -1;
        for (int i = 0; i < FW_FROGGER_HOMES; ++i)
            if (abs32(centre - fw_frogger_home_x(i)) <= 5) bay = i;
        if (bay < 0 || (g->homes & (1u << bay))) die(g);   /* hedge / filled bay */
        else home_reached(g, bay);
    }
}

static void advance_lanes(FwFrogger *g){
    for (int lane = 0; lane < FW_FROGGER_LANES; ++lane)
        g->lane_phase[lane] += lane_speed(g, lane);
}

static void update_fly(FwFrogger *g){
    if (g->fly_home >= 0) {
        if (--g->fly_timer <= 0) {
            g->fly_home = -1;
            g->fly_wait = 500 + (int)(game_rand(&g->rng) % 500u);
        }
        return;
    }
    if (--g->fly_wait > 0) return;
    {
        int empty[FW_FROGGER_HOMES], n = 0;
        for (int i = 0; i < FW_FROGGER_HOMES; ++i)
            if (!(g->homes & (1u << i))) empty[n++] = i;
        if (!n) { g->fly_wait = 250; return; }
        g->fly_home = empty[game_rand(&g->rng) % (uint32_t)n];
        g->fly_timer = 400;                           /* 8 s to claim it */
    }
}

void fw_frogger_init(FwFrogger *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: one seed, same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
    g->banner = 1;
    g->lives = FW_FROGGER_LIVES;
    g->level = 1;
    g->next_extra = EXTRA_EVERY;
    g->fly_home = -1;
    g->fly_wait = 600;
    for (int lane = 0; lane < FW_FROGGER_LANES; ++lane)
        g->lane_phase[lane] = (int32_t)(game_rand(&g->rng) % (uint32_t)(LANES[lane].period * Q));
    respawn(g);
}

void fw_frogger_tick(FwFrogger *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    uint8_t held = (uint8_t)(p->held & (FW_HELD_LEFT | FW_HELD_RIGHT | FW_HELD_UP | FW_HELD_DOWN));
    uint8_t pressed = (uint8_t)(held & ~g->prev_held);
    ++g->ticks;
    g->prev_held = held;
    if (g->hop_anim > 0) --g->hop_anim;

    switch (g->phase) {
    case FW_GAME_READY:
        advance_lanes(g);
        if (p->action || p->key != FW_KEY_NONE || pressed || --g->wait <= 0) {
            g->phase = FW_GAME_PLAYING;
            g->banner = 0;
        }
        return;
    case FW_GAME_OVER:
        advance_lanes(g);
        if (p->action || p->key != FW_KEY_NONE || pressed) {
            uint32_t rng = g->rng;
            fw_frogger_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;               /* straight back in */
            g->banner = 0;
        }
        return;
    case FW_GAME_PLAYING:
        break;
    }

    if (g->dead) {                                    /* death animation */
        advance_lanes(g);
        if (--g->dead <= 0) {
            if (g->lives <= 0) g->phase = FW_GAME_OVER;
            else respawn(g);
        }
        return;
    }

    if (p->key >= FW_KEY_LEFT && p->key <= FW_KEY_DOWN &&
        g->queue_count < (int)sizeof g->queue)
        g->queue[g->queue_count++] = p->key;
    if (g->hop_cd > 0) --g->hop_cd;
    if (g->hop_cd == 0) {
        if (g->queue_count) {                         /* queued key hops first */
            uint8_t key = g->queue[0];
            memmove(g->queue, g->queue + 1, (size_t)(--g->queue_count));
            hop(g, key == FW_KEY_LEFT ? -1 : key == FW_KEY_RIGHT ? 1 : 0,
                   key == FW_KEY_UP ? -1 : key == FW_KEY_DOWN ? 1 : 0);
        } else if (held) {                            /* D-pad: tap or hold to repeat */
            if (held & FW_HELD_UP) hop(g, 0, -1);
            else if (held & FW_HELD_LEFT) hop(g, -1, 0);
            else if (held & FW_HELD_RIGHT) hop(g, 1, 0);
            else hop(g, 0, 1);
        }
    }
    if (g->dead || g->phase != FW_GAME_PLAYING) return;   /* hedge death / level clear */

    advance_lanes(g);
    if (g->row >= FW_FROGGER_RIVER_FIRST && g->row <= FW_FROGGER_RIVER_LAST) {
        int centre = (int)((g->x + (FW_FROGGER_FROG_W / 2) * Q) / Q);
        if (!fw_frogger_lane_covers(g, g->row, centre)) {
            die(g);                                   /* water / dived turtles */
            return;
        }
        g->x += lane_speed(g, lane_index(g->row));    /* carried */
        if (g->x + (FW_FROGGER_FROG_W / 2) * Q < 0 ||
            g->x + (FW_FROGGER_FROG_W / 2) * Q >= (int32_t)g->width * Q) {
            die(g);                                   /* carried off the edge */
            return;
        }
    } else if (g->row >= FW_FROGGER_ROAD_FIRST && g->row <= FW_FROGGER_ROAD_LAST) {
        int lane = lane_index(g->row);
        int32_t left = g->x + Q, right = g->x + (FW_FROGGER_FROG_W - 1) * Q;
        int32_t period = (int32_t)lane_period(g, lane) * Q;
        int32_t r = left - g->lane_phase[lane] + (int32_t)LANES[lane].len * Q;
        r -= floor_div(r, period) * period;
        /* the frog's span meets a vehicle when its left edge is inside
         * one, or a vehicle starts inside the span */
        if (r < (int32_t)LANES[lane].len * Q ||
            period - r < right - left) {
            die(g);                                   /* traffic */
            return;
        }
    }

    update_fly(g);
    if (--g->time_left <= 0) die(g);                  /* out of time */
}

/* ------------------------------------------------------------------ draw */

static void draw_frog(const FwSurface *s, int x, int y, int facing, bool stretch){
    fw_fill_rect(s, x + 1, y, 4, 3, FROG);            /* body */
    fw_fill_rect(s, x, y + 2, 6, 1, FROG_DARK);       /* feet */
    if (stretch) {
        fw_fill_rect(s, x - 1, y + 2, 1, 1, FROG_DARK);
        fw_fill_rect(s, x + 6, y + 2, 1, 1, FROG_DARK);
    }
    /* eyes look the way it faces */
    if (facing == 1) {
        fw_fill_rect(s, x + 4, y, 1, 1, (FwRgb){255, 255, 255});
        fw_fill_rect(s, x + 4, y + 2, 1, 1, (FwRgb){255, 255, 255});
    } else if (facing == 3) {
        fw_fill_rect(s, x + 1, y, 1, 1, (FwRgb){255, 255, 255});
        fw_fill_rect(s, x + 1, y + 2, 1, 1, (FwRgb){255, 255, 255});
    } else {
        fw_fill_rect(s, x + 1, y, 1, 1, (FwRgb){255, 255, 255});
        fw_fill_rect(s, x + 4, y, 1, 1, (FwRgb){255, 255, 255});
    }
}

typedef struct { const FwSurface *s; const FwFrogger *g; int lane; int y; } DrawCtx;

static bool draw_object(void *ctx_, int32_t start, int state){
    DrawCtx *c = ctx_;
    const Lane *lane = &LANES[c->lane];
    int x = (int)floor_div(start, Q);
    int y = c->y;
    if (lane->kind == L_LOG) {
        fw_fill_rect(c->s, x, y, lane->len, 3, lane->color);
        fw_fill_rect(c->s, x, y, 1, 3, (FwRgb){190, 140, 85});       /* cut ends */
        fw_fill_rect(c->s, x + lane->len - 1, y, 1, 3, (FwRgb){190, 140, 85});
        for (int gx = x + 4; gx < x + lane->len - 2; gx += 7)
            fw_fill_rect(c->s, gx, y + 1, 3, 1, (FwRgb){95, 60, 30}); /* grain */
    } else if (lane->kind == L_TURTLE) {
        int n = lane->len / 6;
        if (state == 2) {                             /* submerged: ripples */
            for (int i = 0; i < n; ++i)
                fw_fill_rect(c->s, x + i * 6 + 1, y + 2, 3, 1, RIVER_DOT);
            return false;
        }
        y += state == 1 ? 1 : 0;                      /* sinking */
        for (int i = 0; i < n; ++i) {
            int tx = x + i * 6;
            fw_fill_rect(c->s, tx, y, 5, 3, lane->color);            /* shell */
            fw_fill_rect(c->s, tx + 1, y + 1, 3, 1, (FwRgb){20, 100, 55});
            fw_fill_rect(c->s, lane->dir > 0 ? tx + 5 : tx - 1, y + 1, 1, 1,
                         (FwRgb){120, 220, 140});                    /* head */
        }
    } else if (lane->kind == L_TRUCK) {
        int cab = lane->dir > 0 ? x + lane->len - 5 : x;
        int box = lane->dir > 0 ? x : x + 5;
        fw_fill_rect(c->s, box, y, lane->len - 5, 3, lane->color);   /* cargo */
        fw_fill_rect(c->s, box + 2, y + 1, lane->len - 9, 1, (FwRgb){90, 90, 100});
        fw_fill_rect(c->s, cab, y, 5, 3, (FwRgb){70, 90, 160});      /* cab */
        fw_fill_rect(c->s, lane->dir > 0 ? cab + 3 : cab + 1, y, 1, 1,
                     (FwRgb){180, 230, 255});                        /* windscreen */
        fw_fill_rect(c->s, lane->dir > 0 ? x + lane->len - 1 : x, y + 2, 1, 1,
                     (FwRgb){255, 240, 170});                        /* headlight */
        fw_fill_rect(c->s, x + 3, y + 3, 2, 1, (FwRgb){10, 10, 10}); /* wheels */
        fw_fill_rect(c->s, x + lane->len - 5, y + 3, 2, 1, (FwRgb){10, 10, 10});
    } else {                                          /* car */
        fw_fill_rect(c->s, x, y, lane->len, 3, lane->color);
        fw_fill_rect(c->s, x + 3, y, 5, 1, (FwRgb){180, 230, 255});  /* windows */
        fw_fill_rect(c->s, lane->dir > 0 ? x + lane->len - 1 : x, y + 2, 1, 1,
                     (FwRgb){255, 240, 170});
        fw_fill_rect(c->s, x + 1, y + 3, 2, 1, (FwRgb){10, 10, 10});
        fw_fill_rect(c->s, x + lane->len - 3, y + 3, 2, 1, (FwRgb){10, 10, 10});
    }
    return false;
}

void fw_frogger_draw(const FwFrogger *g, const FwSurface *s){
    char text[24];
    fw_clear(s);
    snprintf(text, sizeof text, "%u", (unsigned)g->score);
    fw_text_draw(s, 0, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "L%d", g->level);
    fw_text_draw(s, 58, 0, text, HUD, 1);
    for (int i = 0; i < g->lives && i < 6; ++i)       /* spare frogs */
        draw_frog(s, g->width - 6 - i * 7, 2, 0, false);

    for (int row = 0; row < FW_FROGGER_ROWS; ++row) {
        int y = FW_FROGGER_TOP + row * FW_FROGGER_CELL_H;
        int lane = lane_index(row);
        if (row == FW_FROGGER_HOME_ROW) {
            fw_fill_rect(s, 0, y, g->width, FW_FROGGER_CELL_H, HEDGE);
            for (int i = 0; i < FW_FROGGER_HOMES; ++i) {
                int cx = fw_frogger_home_x(i);
                fw_fill_rect(s, cx - 6, y, 12, FW_FROGGER_CELL_H, BAY);
                if (g->homes & (1u << i))
                    draw_frog(s, cx - 3, y, 0, false);
                else if (g->fly_home == i) {          /* bonus fly */
                    fw_fill_rect(s, cx - 1, y + 1, 2, 2, (FwRgb){255, 220, 60});
                    fw_fill_rect(s, cx - 3, y, 2, 1, (FwRgb){220, 220, 220});
                    fw_fill_rect(s, cx + 1, y, 2, 1, (FwRgb){220, 220, 220});
                }
            }
        } else if (row >= FW_FROGGER_RIVER_FIRST && row <= FW_FROGGER_RIVER_LAST) {
            int off = (int)((g->ticks / 4 + (uint32_t)row * 5) % 16u);
            fw_fill_rect(s, 0, y, g->width, FW_FROGGER_CELL_H, RIVER);
            for (int x = -off; x < g->width; x += 16)
                fw_fill_rect(s, x, y + 3, 4, 1, RIVER_DOT);
        } else if (row == FW_FROGGER_MEDIAN_ROW || row == FW_FROGGER_START_ROW) {
            fw_fill_rect(s, 0, y, g->width, FW_FROGGER_CELL_H,
                         row == FW_FROGGER_MEDIAN_ROW ? MEDIAN : BANK);
            for (int x = (row * 7) % 12; x < g->width; x += 12)
                fw_fill_rect(s, x, y + 1, 2, 1, (FwRgb){190, 120, 210});
        } else {
            fw_fill_rect(s, 0, y, g->width, FW_FROGGER_CELL_H, ROAD);
            if (row > FW_FROGGER_ROAD_FIRST)          /* lane dashes */
                for (int x = 0; x < g->width; x += 12)
                    fw_fill_rect(s, x, y, 6, 1, DASH);
        }
        if (lane >= 0) {
            DrawCtx c = { s, g, lane, y };
            lane_objects(g, lane, draw_object, &c);
        }
    }

    /* timer bar under the start bank */
    {
        int total = FW_FROGGER_TIME_S * 50;
        int w = g->time_left > 0 ? g->width * g->time_left / total : 0;
        FwRgb color = g->time_left > total / 2 ? (FwRgb){60, 220, 80}
                    : g->time_left > total / 5 ? (FwRgb){250, 200, 40}
                    : (FwRgb){250, 60, 60};
        fw_fill_rect(s, 0, 61, g->width, 3, (FwRgb){40, 40, 40});
        if (w > 0) fw_fill_rect(s, 0, 61, w, 3, color);
    }

    if (!g->dead && g->phase != FW_GAME_OVER) {
        int x = (int)floor_div(g->x, Q);
        int y = FW_FROGGER_TOP + g->row * FW_FROGGER_CELL_H + (g->hop_anim > 2 ? -1 : 0);
        draw_frog(s, x, y, g->facing, g->hop_anim > 0);
    } else if (g->dead) {                             /* flattened, with an X */
        int x = (int)floor_div(g->x, Q);
        int y = FW_FROGGER_TOP + g->row * FW_FROGGER_CELL_H;
        static const FwRgb RED = {250, 50, 50};
        fw_fill_rect(s, x, y + 2, 6, 1, FROG_DARK);
        fw_fill_rect(s, x, y, 1, 1, RED);
        fw_fill_rect(s, x + 5, y, 1, 1, RED);
        fw_fill_rect(s, x + 2, y + 1, 2, 1, RED);
        fw_fill_rect(s, x, y + 2, 1, 1, RED);
        fw_fill_rect(s, x + 5, y + 2, 1, 1, RED);
    }

    if (g->phase != FW_GAME_PLAYING) {
        char banner[16];
        const char *text2 = banner;
        int w;
        if (g->phase == FW_GAME_OVER) snprintf(banner, sizeof banner, "GAME OVER");
        else if (g->banner == 2) snprintf(banner, sizeof banner, "LEVEL %d", g->level);
        else snprintf(banner, sizeof banner, "FROGGER");
        w = (int)strlen(text2) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, text2, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
