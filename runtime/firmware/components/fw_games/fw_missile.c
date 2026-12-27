/* Missile Command: defend six cities and three bases from falling
 * missiles. The crosshair follows the phone's drag (aim_x/aim_y) or the
 * held D-pad; firing (action, or holding attack) launches an interceptor
 * from the nearest stocked base, which bursts at the crosshair. Fireballs
 * grow, hang and shrink, and chain: an enemy missile whose head enters
 * one bursts too, and its fireball can catch the next. Waves bring more
 * and faster missiles, some splitting in flight from wave 2; surviving
 * cities and unused ammunition pay a bonus between waves, and every
 * 10 000 points rebuilds a city. Losing every city ends the game. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define SKY_TOP 9                   /* under the HUD strip */
#define READY_WAIT 75               /* 1.5 s */
#define FIRE_CD 9                   /* ticks between interceptors */
#define BOOM_MAX_R 10               /* player fireball */
#define BOOM_CHAIN_R 8              /* chained fireball */
#define GROUND_HIT_Y (FW_MISSILE_GROUND - 1)

static const int CITY_X[FW_MISSILE_CITIES] = {24, 36, 48, 80, 92, 104};
static const int BASE_X[FW_MISSILE_BASES] = {8, 64, 120};
static const FwRgb WHITE = {255, 255, 255}, HUD = {150, 150, 150}, BANNER = {255, 200, 0};
static const FwRgb CITY = {0, 200, 255}, BASE = {255, 200, 0}, GROUND = {120, 80, 0};
static const FwRgb TRAIL = {255, 60, 60}, HEAD = {255, 255, 255}, SHOT = {120, 220, 255};
static const FwRgb BOOM[3] = {{255, 240, 180}, {255, 160, 0}, {255, 60, 0}};

int fw_missile_city_x(int city){ return CITY_X[city]; }
int fw_missile_base_x(int base){ return BASE_X[base]; }

int fw_missile_cities_left(const FwMissile *g){
    int n = 0;
    for (int i = 0; i < FW_MISSILE_CITIES; ++i) n += g->city[i] != 0;
    return n;
}

static int multiplier(const FwMissile *g){ return g->wave < 4 ? g->wave : 4; }

static int target_x(int target){
    return target < FW_MISSILE_CITIES ? CITY_X[target] : BASE_X[target - FW_MISSILE_CITIES];
}

static void start_wave(FwMissile *g){
    for (int i = 0; i < FW_MISSILE_BASES; ++i) g->ammo[i] = FW_MISSILE_AMMO;
    memset(g->enemy, 0, sizeof g->enemy);
    memset(g->shot, 0, sizeof g->shot);
    memset(g->boom, 0, sizeof g->boom);
    g->to_spawn = 8 + 4 * g->wave;
    g->spawn_in = 20;
    g->fire_cd = 0;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

void fw_missile_init(FwMissile *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);        /* padding too: one seed, one game */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->score = 0;
    g->wave = 1;
    g->cx = width / 2;
    g->cy = height / 2;
    for (int i = 0; i < FW_MISSILE_CITIES; ++i) g->city[i] = 1;
    g->next_bonus_city = 10000;
    start_wave(g);
}

/* An enemy missile from (ox,oy) px at a city or base. */
static void spawn_enemy(FwMissile *g, int ox, int oy){
    int alive_targets[FW_MISSILE_CITIES + FW_MISSILE_BASES], n = 0, slot = -1;
    int32_t vy;
    for (int i = 0; i < FW_MISSILE_CITIES; ++i)
        if (g->city[i]) alive_targets[n++] = i;
    for (int i = 0; i < FW_MISSILE_BASES; ++i)
        if (g->ammo[i] >= 0) alive_targets[n++] = FW_MISSILE_CITIES + i;
    for (int i = 0; i < FW_MISSILE_ENEMIES; ++i)
        if (!g->enemy[i].alive) { slot = i; break; }
    if (!n || slot < 0) return;
    vy = 26 + 7 * g->wave + game_range(&g->rng, 0, 14);     /* 1/256 px per tick */
    if (vy > 110) vy = 110;
    g->enemy[slot].target = (uint8_t)alive_targets[game_range(&g->rng, 0, n - 1)];
    g->enemy[slot].ox = ox * Q;
    g->enemy[slot].oy = oy * Q;
    g->enemy[slot].x = ox * Q;
    g->enemy[slot].y = oy * Q;
    g->enemy[slot].vy = vy;
    /* reach the target's x exactly as the head reaches the ground */
    g->enemy[slot].vx = (target_x(g->enemy[slot].target) - ox) * Q * vy /
                        ((GROUND_HIT_Y - oy) * Q);
    g->enemy[slot].can_split = (uint8_t)(g->wave >= 2 && oy < 20);
    g->enemy[slot].alive = 1;
}

static void add_boom(FwMissile *g, int32_t x, int32_t y, int max_r){
    for (int i = 0; i < FW_MISSILE_BOOMS; ++i)
        if (!g->boom[i].alive) {
            g->boom[i].x = x;
            g->boom[i].y = y;
            g->boom[i].r = 1;
            g->boom[i].max_r = (int8_t)max_r;
            g->boom[i].dir = 1;
            g->boom[i].age = 0;
            g->boom[i].alive = 1;
            return;
        }
}

/* Integer square root, for interceptor velocity. */
static int32_t isqrt32(int32_t v){
    int32_t r = 0, bit = 1 << 15;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

static void fire(FwMissile *g){
    int base = -1, best = 1 << 30, slot = -1;
    int32_t dx, dy, dist, speed;
    if (g->fire_cd > 0) return;
    for (int i = 0; i < FW_MISSILE_BASES; ++i)
        if (g->ammo[i] > 0 && abs32(BASE_X[i] - g->cx) < best) {
            best = abs32(BASE_X[i] - g->cx);
            base = i;
        }
    for (int i = 0; i < FW_MISSILE_SHOTS; ++i)
        if (!g->shot[i].alive) { slot = i; break; }
    if (base < 0 || slot < 0) return;
    --g->ammo[base];
    g->fire_cd = FIRE_CD;
    dx = (g->cx - BASE_X[base]) * Q;
    dy = (g->cy - (FW_MISSILE_GROUND - 4)) * Q;
    dist = isqrt32(dx / Q * (dx / Q) + dy / Q * (dy / Q)) * Q;
    if (dist < Q) dist = Q;
    speed = base == 1 ? 4 * Q : 5 * Q / 2;      /* the centre base is faster */
    g->shot[slot].x = BASE_X[base] * Q;
    g->shot[slot].y = (FW_MISSILE_GROUND - 4) * Q;
    g->shot[slot].tx = g->cx * Q;
    g->shot[slot].ty = g->cy * Q;
    g->shot[slot].vx = dx * speed / dist;
    g->shot[slot].vy = dy * speed / dist;
    g->shot[slot].alive = 1;
}

static void move_crosshair(FwMissile *g, const FwGamePlayer *p){
    if (p->aim_x != FW_GAME_NO_TARGET) {
        g->cx = p->aim_x;
        g->cy = p->aim_y;
    }
    if (p->held & FW_HELD_LEFT) g->cx -= 2;
    if (p->held & FW_HELD_RIGHT) g->cx += 2;
    if (p->held & FW_HELD_UP) g->cy -= 2;
    if (p->held & FW_HELD_DOWN) g->cy += 2;
    g->cx = (int)clamp32(g->cx, 1, g->width - 2);
    g->cy = (int)clamp32(g->cy, SKY_TOP + 1, FW_MISSILE_GROUND - 4);
}

static int count_alive(const FwMissile *g){
    int n = 0;
    for (int i = 0; i < FW_MISSILE_ENEMIES; ++i) n += g->enemy[i].alive != 0;
    for (int i = 0; i < FW_MISSILE_BOOMS; ++i) n += g->boom[i].alive != 0;
    return n;
}

static void wave_done(FwMissile *g){
    int ammo_left = 0;
    if (!fw_missile_cities_left(g)) {
        g->phase = FW_GAME_OVER;
        return;
    }
    for (int i = 0; i < FW_MISSILE_BASES; ++i)
        if (g->ammo[i] > 0) ammo_left += g->ammo[i];
    g->score += (uint32_t)(fw_missile_cities_left(g) * 100 + ammo_left * 5) *
                (uint32_t)multiplier(g);
    if (g->score >= g->next_bonus_city) {       /* rebuild one city */
        g->next_bonus_city += 10000;
        for (int i = 0; i < FW_MISSILE_CITIES; ++i)
            if (!g->city[i]) { g->city[i] = 1; break; }
    }
    ++g->wave;
    start_wave(g);
}

static void step_playing(FwMissile *g, const FwGamePlayer *p){
    bool attack = (p->held & FW_HELD_ATTACK) != 0;
    if (g->fire_cd > 0) --g->fire_cd;
    if (p->action || (attack && !(g->prev_held & FW_HELD_ATTACK)) ||
        (attack && g->fire_cd == 0))
        fire(g);

    /* spawning */
    if (g->to_spawn > 0 && fw_missile_cities_left(g) > 0 && --g->spawn_in <= 0) {
        int interval = 58 - 5 * g->wave;
        spawn_enemy(g, (int)game_range(&g->rng, 2, g->width - 3), SKY_TOP);
        --g->to_spawn;
        g->spawn_in = (interval < 16 ? 16 : interval) + (int)game_range(&g->rng, 0, 20);
    }
    if (!fw_missile_cities_left(g)) g->to_spawn = 0;

    /* interceptors burst at the crosshair point they were fired at */
    for (int i = 0; i < FW_MISSILE_SHOTS; ++i) {
        struct FwMissileShot *s = &g->shot[i];
        int32_t dx, dy;
        if (!s->alive) continue;
        dx = s->tx - s->x;
        dy = s->ty - s->y;
        if (dx * dx / Q + dy * dy / Q <= (s->vx * s->vx / Q + s->vy * s->vy / Q)) {
            add_boom(g, s->tx, s->ty, BOOM_MAX_R);
            s->alive = 0;
        } else {
            s->x += s->vx;
            s->y += s->vy;
        }
    }

    /* fireballs grow, hang at full size, then shrink away */
    for (int i = 0; i < FW_MISSILE_BOOMS; ++i) {
        struct FwMissileBoom *b = &g->boom[i];
        if (!b->alive) continue;
        if (++b->age % 2 == 0) {
            b->r = (int8_t)(b->r + b->dir);
            if (b->r >= b->max_r) { b->r = b->max_r; b->dir = 0; }
            else if (b->r <= 0) b->alive = 0;
        }
        if (b->dir == 0 && b->age > 34) b->dir = -1;
    }

    /* enemy missiles fall; a head inside a fireball bursts and chains */
    for (int i = 0; i < FW_MISSILE_ENEMIES; ++i) {
        struct FwMissileEnemy *e = &g->enemy[i];
        bool caught = false;
        if (!e->alive) continue;
        e->x += e->vx;
        e->y += e->vy;
        if (e->can_split && e->y > 30 * Q) {
            e->can_split = 0;
            if (game_range(&g->rng, 0, 3) == 0)
                spawn_enemy(g, (int)(e->x / Q), (int)(e->y / Q));
        }
        for (int j = 0; j < FW_MISSILE_BOOMS && !caught; ++j) {
            int32_t dx, dy, r;
            if (!g->boom[j].alive) continue;
            dx = (e->x - g->boom[j].x) / Q;
            dy = (e->y - g->boom[j].y) / Q;
            r = g->boom[j].r;
            caught = dx * dx + dy * dy <= r * r;
        }
        if (caught) {
            e->alive = 0;
            g->score += (uint32_t)(25 * multiplier(g));
            add_boom(g, e->x, e->y, BOOM_CHAIN_R);
        } else if (e->y >= GROUND_HIT_Y * Q) {
            e->alive = 0;
            if (e->target < FW_MISSILE_CITIES) g->city[e->target] = 0;
            else g->ammo[e->target - FW_MISSILE_CITIES] = -1;
            add_boom(g, e->x, GROUND_HIT_Y * Q, BOOM_CHAIN_R);
        }
    }

    if (g->to_spawn == 0 && count_alive(g) == 0) wave_done(g);
}

void fw_missile_tick(FwMissile *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    bool start = p->action || ((p->held & FW_HELD_ATTACK) && !(g->prev_held & FW_HELD_ATTACK));
    ++g->ticks;
    if (g->phase != FW_GAME_OVER) move_crosshair(g, p);
    switch (g->phase) {
    case FW_GAME_READY:
        if (start || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        break;
    case FW_GAME_PLAYING:
        step_playing(g, p);
        break;
    case FW_GAME_OVER:
        if (start) {
            uint32_t rng = g->rng;
            fw_missile_init(g, g->width, g->height, rng);
        }
        break;
    }
    g->prev_held = p->held;
}

/* A line of single pixels (Bresenham), for missile trails. */
static void draw_line(const FwSurface *s, int x0, int y0, int x1, int y1, FwRgb c){
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        int e2;
        fw_fill_rect(s, x0, y0, 1, 1, c);
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_city(const FwSurface *s, int cx, bool standing){
    if (!standing) {                        /* rubble */
        fw_fill_rect(s, cx - 3, FW_MISSILE_GROUND - 1, 7, 1, HUD);
        fw_fill_rect(s, cx - 1, FW_MISSILE_GROUND - 2, 2, 1, HUD);
        return;
    }
    fw_fill_rect(s, cx - 4, FW_MISSILE_GROUND - 3, 9, 3, CITY);
    fw_fill_rect(s, cx - 2, FW_MISSILE_GROUND - 5, 5, 2, CITY);
    fw_fill_rect(s, cx, FW_MISSILE_GROUND - 6, 1, 1, WHITE);
}

static void draw_base(const FwMissile *g, const FwSurface *s, int base){
    int cx = BASE_X[base];
    if (g->ammo[base] < 0) {
        fw_fill_rect(s, cx - 4, FW_MISSILE_GROUND - 1, 9, 1, HUD);
        return;
    }
    fw_fill_rect(s, cx - 5, FW_MISSILE_GROUND - 2, 11, 2, BASE);    /* mound */
    fw_fill_rect(s, cx - 3, FW_MISSILE_GROUND - 4, 7, 2, BASE);
    fw_fill_rect(s, cx, FW_MISSILE_GROUND - 6, 1, 2, WHITE);        /* launcher */
    for (int i = 0; i < g->ammo[base]; ++i)                         /* stockpile */
        fw_fill_rect(s, cx - 5 + i, FW_MISSILE_GROUND + 2, 1, 1, BASE);
}

void fw_missile_draw(const FwMissile *g, const FwSurface *s){
    char text[24];
    fw_clear(s);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, HUD, 1);
    snprintf(text, sizeof text, "W%d", g->wave);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);

    for (int i = 0; i < FW_MISSILE_ENEMIES; ++i)
        if (g->enemy[i].alive) {
            draw_line(s, (int)(g->enemy[i].ox / Q), (int)(g->enemy[i].oy / Q),
                      (int)(g->enemy[i].x / Q), (int)(g->enemy[i].y / Q), TRAIL);
            fw_fill_rect(s, (int)(g->enemy[i].x / Q), (int)(g->enemy[i].y / Q), 1, 1, HEAD);
        }
    for (int i = 0; i < FW_MISSILE_SHOTS; ++i)
        if (g->shot[i].alive)
            draw_line(s, (int)(g->shot[i].x / Q), (int)(g->shot[i].y / Q),
                      (int)(g->shot[i].x / Q) - (int)(g->shot[i].vx / (Q / 2)),
                      (int)(g->shot[i].y / Q) - (int)(g->shot[i].vy / (Q / 2)), SHOT);
    for (int i = 0; i < FW_MISSILE_BOOMS; ++i)
        if (g->boom[i].alive) {
            int cx = (int)(g->boom[i].x / Q), cy = (int)(g->boom[i].y / Q), r = g->boom[i].r;
            FwRgb c = BOOM[(g->ticks / 3 + (uint32_t)i) % 3];
            for (int dy = -r; dy <= r; ++dy) {
                int dx = (int)isqrt32(r * r - dy * dy);
                fw_hline(s, cx - dx, cy + dy, 2 * dx + 1, c);
            }
        }

    fw_fill_rect(s, 0, FW_MISSILE_GROUND, g->width, g->height - FW_MISSILE_GROUND, GROUND);
    for (int i = 0; i < FW_MISSILE_CITIES; ++i) draw_city(s, CITY_X[i], g->city[i] != 0);
    for (int i = 0; i < FW_MISSILE_BASES; ++i) draw_base(g, s, i);

    if (g->phase != FW_GAME_OVER) {         /* crosshair */
        fw_hline(s, g->cx - 4, g->cy, 3, WHITE);
        fw_hline(s, g->cx + 2, g->cy, 3, WHITE);
        fw_vline(s, g->cx, g->cy - 4, 3, WHITE);
        fw_vline(s, g->cx, g->cy + 2, 3, WHITE);
    }
    if (g->phase == FW_GAME_READY) {
        snprintf(text, sizeof text, "WAVE %d", g->wave);
        fw_text_draw_bg(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 24, text,
                        BANNER, (FwRgb){0, 0, 0}, 1);
    } else if (g->phase == FW_GAME_OVER) {
        static const char over[] = "THE END";
        fw_text_draw_bg(s, (g->width - (int)(sizeof over - 1) * FW_FONT_ADVANCE) / 2, 24, over,
                        BANNER, (FwRgb){0, 0, 0}, 1);
    }
}
