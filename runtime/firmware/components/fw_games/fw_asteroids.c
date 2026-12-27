/* Asteroids: a vector ship (rotate, thrust, fire, hyperspace) against
 * splitting rocks and an occasional saucer, on a wrapping field under an
 * 8 px HUD. Held buttons: left/right turn, up thrusts, attack fires,
 * block (or down) hyperspaces. Classic scoring: 20/50/100 for the rocks,
 * 200 for the big saucer, 1000 for the small aiming one, an extra ship
 * every 10000. No allocation; shapes are line polygons drawn here. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define FIELD_TOP FW_ASTEROIDS_TOP
#define SHIP_R 3
#define TURN 3                    /* angle steps a tick: ~0.6 turns a second */
#define THRUST 7                  /* 1/256 px a tick^2 at full deflection */
#define SHIP_MAX_SPEED 614        /* ~2.4 px a tick */
#define SHOT_SPEED 660            /* ~2.6 px a tick, plus the ship's velocity */
#define SHOT_TTL 42
#define FIRE_CD 7
#define HYPER_CD 100
#define RESPAWN_WAIT 75
#define RESPAWN_INVULN 110
#define READY_WAIT 60
#define UFO_R_LARGE 6
#define UFO_R_SMALL 4

static const FwRgb SHIP = {120, 240, 255}, FLAME = {255, 140, 0};
static const FwRgb ROCK_COLOR[4] = {{0, 0, 0}, {255, 170, 80}, {230, 220, 180}, {190, 230, 200}};
static const FwRgb SHOT = {255, 255, 255}, UFO_SHOT = {255, 70, 60};
static const FwRgb UFO_LARGE = {120, 255, 140}, UFO_SMALL = {255, 90, 200};
static const FwRgb HUD = {150, 150, 150}, BANNER = {255, 200, 0}, DEBRIS = {255, 210, 120};
static const uint8_t POINTS[4] = {0, 100, 50, 20};   /* by rock size */

/* sin of 64 steps a turn, scaled by 127; cos is the same table a quarter on */
static const int8_t SIN64[64] = {
    0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126,
    127, 126, 125, 122, 117, 112, 106, 98, 90, 81, 71, 60, 49, 37, 25, 12,
    0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122, -125, -126,
    -127, -126, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12,
};
/* angle 0 = up, clockwise: forward is (sin, -cos) */
static int dir_sin(uint8_t angle){ return SIN64[(angle >> 2) & 63]; }
static int dir_cos(uint8_t angle){ return SIN64[((angle >> 2) + 16) & 63]; }

/* four irregular rock outlines, vertex radius as a percentage, 10 vertices */
static const uint8_t ROCK_SHAPE[4][10] = {
    {100, 78, 92, 70, 105, 82, 95, 74, 108, 86},
    {84, 110, 76, 98, 72, 102, 88, 68, 96, 80},
    {95, 72, 104, 84, 68, 92, 110, 78, 90, 74},
    {76, 96, 82, 112, 88, 70, 100, 84, 72, 104},
};

int fw_asteroids_rock_radius(int size){
    return size == FW_ROCK_LARGE ? 9 : size == FW_ROCK_MEDIUM ? 6 : size == FW_ROCK_SMALL ? 4 : 0;
}

static int field_h(const FwAsteroids *g){ return g->height - FIELD_TOP; }

static void wrap(FwAsteroids *g, int32_t *x, int32_t *y){
    int32_t w = g->width * Q, top = FIELD_TOP * Q, h = field_h(g) * Q;
    while (*x < 0) *x += w;
    while (*x >= w) *x -= w;
    while (*y < top) *y += h;
    while (*y >= top + h) *y -= h;
}

/* Squared toroidal distance in (1/256 px)^2. */
static int64_t dist2(const FwAsteroids *g, int32_t ax, int32_t ay, int32_t bx, int32_t by){
    int64_t dx = abs32(ax - bx), dy = abs32(ay - by);
    int64_t w = (int64_t)g->width * Q, h = (int64_t)field_h(g) * Q;
    if (dx > w / 2) dx = w - dx;
    if (dy > h / 2) dy = h - dy;
    return dx * dx + dy * dy;
}

static bool near(const FwAsteroids *g, int32_t ax, int32_t ay, int32_t bx, int32_t by, int radius_px){
    int64_t r = (int64_t)radius_px * Q;
    return dist2(g, ax, ay, bx, by) < r * r;
}

static uint32_t isqrt32(uint32_t v){
    uint32_t r = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

static void add_score(FwAsteroids *g, uint32_t points){
    g->score += points;
    while (g->score >= g->next_extra) {
        g->next_extra += FW_ASTEROIDS_EXTRA_LIFE;
        if (g->lives < 9) ++g->lives;
    }
}

static void burst(FwAsteroids *g, int32_t x, int32_t y, int count, int speed){
    for (int i = 0; i < FW_ASTEROIDS_DEBRIS && count > 0; ++i) {
        FwAsteroidShot *d = &g->debris[i];
        uint8_t a;
        int v;
        if (d->ttl > 0) continue;
        a = (uint8_t)game_rand(&g->rng);
        v = (int)game_range(&g->rng, speed / 3, speed);
        d->x = x;
        d->y = y;
        d->vx = (int16_t)(dir_sin(a) * v / 127);
        d->vy = (int16_t)(-dir_cos(a) * v / 127);
        d->ttl = (int16_t)game_range(&g->rng, 16, 34);
        --count;
    }
}

static int rock_speed(FwAsteroids *g, int size){
    int bonus = (g->level - 1) * 6;
    if (bonus > 48) bonus = 48;
    if (size == FW_ROCK_LARGE) return (int)game_range(&g->rng, 55, 95) + bonus;
    if (size == FW_ROCK_MEDIUM) return (int)game_range(&g->rng, 75, 125) + bonus;
    return (int)game_range(&g->rng, 105, 175) + bonus;
}

static void rock_velocity(FwAsteroids *g, FwAsteroidRock *r){
    uint8_t a = (uint8_t)game_rand(&g->rng);
    int v = rock_speed(g, r->size);
    r->vx = (int16_t)(dir_sin(a) * v / 127);
    r->vy = (int16_t)(-dir_cos(a) * v / 127);
}

static FwAsteroidRock *free_rock(FwAsteroids *g){
    for (int i = 0; i < FW_ASTEROIDS_MAX_ROCKS; ++i)
        if (!g->rocks[i].size) return &g->rocks[i];
    return NULL;
}

static void spawn_rock(FwAsteroids *g, int size, int32_t x, int32_t y){
    FwAsteroidRock *r = free_rock(g);
    if (!r) return;
    r->x = x;
    r->y = y;
    r->size = (uint8_t)size;
    r->shape = (uint8_t)game_rand(&g->rng);
    r->angle = (uint8_t)game_rand(&g->rng);
    r->spin = (int8_t)game_range(&g->rng, -2, 2);
    rock_velocity(g, r);
    ++g->rocks_left;
}

/* A rock is shot / rammed: it splits in two (or vanishes, when small).
 * The parent slot becomes one child, a free slot the other; 24 slots is
 * exactly the worst case of six large rocks splitting all the way down. */
static void destroy_rock(FwAsteroids *g, int index, bool award){
    FwAsteroidRock *r = &g->rocks[index];
    int size = r->size;
    int32_t x = r->x, y = r->y;
    if (!size) return;
    if (award) add_score(g, POINTS[size]);
    burst(g, x, y, size == FW_ROCK_LARGE ? 6 : 4, 150);
    --g->rocks_left;
    r->size = 0;
    if (size > FW_ROCK_SMALL) {
        spawn_rock(g, size - 1, x, y);
        spawn_rock(g, size - 1, x, y);
    }
}

static void schedule_ufo(FwAsteroids *g, bool first){
    int wait = first ? (int)game_range(&g->rng, 700, 1100)
                     : (int)game_range(&g->rng, 800, 1400) - (g->level - 1) * 40;
    g->ufo_timer = wait < 450 ? 450 : wait;
}

static void start_level(FwAsteroids *g){
    int large = 3 + g->level;
    if (large > 6) large = 6;
    memset(g->rocks, 0, sizeof g->rocks);
    memset(g->shots, 0, sizeof g->shots);
    memset(g->ufo_shots, 0, sizeof g->ufo_shots);
    g->rocks_left = 0;
    g->ufo_alive = false;
    schedule_ufo(g, true);
    g->ship_x = g->width / 2 * Q;
    g->ship_y = (FIELD_TOP + field_h(g) / 2) * Q;
    g->ship_vx = g->ship_vy = 0;
    g->angle = 0;
    g->ship_alive = true;
    g->thrusting = false;
    g->invuln = READY_WAIT + 40;
    g->fire_cd = g->hyper_cd = 0;
    for (int i = 0; i < large; ++i) {
        int32_t x = 0, y = 0;
        for (int tries = 0; tries < 24; ++tries) {
            x = game_range(&g->rng, 0, g->width * Q - 1);
            y = game_range(&g->rng, FIELD_TOP * Q, g->height * Q - 1);
            if (!near(g, x, y, g->ship_x, g->ship_y, 34)) break;
        }
        spawn_rock(g, FW_ROCK_LARGE, x, y);
    }
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

void fw_asteroids_init(FwAsteroids *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->score = 0;
    g->next_extra = FW_ASTEROIDS_EXTRA_LIFE;
    g->lives = FW_ASTEROIDS_LIVES;
    g->level = 1;
    start_level(g);
}

static void kill_ship(FwAsteroids *g){
    burst(g, g->ship_x, g->ship_y, 10, 230);
    g->ship_alive = false;
    g->thrusting = false;
    if (--g->lives <= 0) {
        g->lives = 0;
        g->phase = FW_GAME_OVER;
        g->wait = 0;
    } else {
        g->respawn = RESPAWN_WAIT;
    }
}

static void fire(FwAsteroids *g){
    for (int i = 0; i < FW_ASTEROIDS_MAX_SHOTS; ++i) {
        FwAsteroidShot *s = &g->shots[i];
        if (s->ttl > 0) continue;
        s->x = g->ship_x + dir_sin(g->angle) * 6 * Q / 127;
        s->y = g->ship_y - dir_cos(g->angle) * 6 * Q / 127;
        wrap(g, &s->x, &s->y);
        s->vx = (int16_t)(g->ship_vx + dir_sin(g->angle) * SHOT_SPEED / 127);
        s->vy = (int16_t)(g->ship_vy - dir_cos(g->angle) * SHOT_SPEED / 127);
        s->ttl = SHOT_TTL;
        g->fire_cd = FIRE_CD;
        return;
    }
}

static void hyperspace(FwAsteroids *g){
    burst(g, g->ship_x, g->ship_y, 5, 120);
    g->ship_x = game_range(&g->rng, 6 * Q, (g->width - 6) * Q);
    g->ship_y = game_range(&g->rng, (FIELD_TOP + 6) * Q, (g->height - 6) * Q);
    g->ship_vx = g->ship_vy = 0;
    if (g->invuln < 25) g->invuln = 25;   /* grace to see where you landed; a rock still there kills */
    g->hyper_cd = HYPER_CD;
    burst(g, g->ship_x, g->ship_y, 5, 120);
}

static void spawn_ufo(FwAsteroids *g){
    int small_chance = g->level < 2 ? 0 : 35 + (g->level - 2) * 15;
    bool from_left = (game_rand(&g->rng) & 1) != 0;
    if (small_chance > 80) small_chance = 80;
    if (g->score >= 10000 && small_chance < 50) small_chance = 50;
    g->ufo_small = (int)(game_rand(&g->rng) % 100) < small_chance;
    g->ufo_alive = true;
    g->ufo_x = from_left ? 0 : (g->width - 1) * Q;
    g->ufo_y = game_range(&g->rng, (FIELD_TOP + 8) * Q, (g->height - 8) * Q);
    g->ufo_vx = (from_left ? 1 : -1) * (g->ufo_small ? 210 : 150);
    g->ufo_vy = 0;
    g->ufo_timer = (int)game_range(&g->rng, 40, 90);
    g->ufo_fire_cd = 35;
}

static void ufo_fire(FwAsteroids *g){
    for (int i = 0; i < FW_ASTEROIDS_UFO_SHOTS; ++i) {
        FwAsteroidShot *s = &g->ufo_shots[i];
        int speed = g->ufo_small ? 400 : 330;
        if (s->ttl > 0) continue;
        s->x = g->ufo_x;
        s->y = g->ufo_y;
        if (g->ufo_small && g->ship_alive) {
            /* aimed at the ship, with an error that shrinks as levels rise */
            int32_t dx = g->ship_x - g->ufo_x, dy = g->ship_y - g->ufo_y;
            uint32_t dist;
            int err, jitter;
            if (dx > g->width * Q / 2) dx -= g->width * Q;
            if (dx < -g->width * Q / 2) dx += g->width * Q;
            if (dy > field_h(g) * Q / 2) dy -= field_h(g) * Q;
            if (dy < -field_h(g) * Q / 2) dy += field_h(g) * Q;
            dist = isqrt32((uint32_t)((int64_t)dx * dx / Q + (int64_t)dy * dy / Q)) * 16;
            if (dist < (uint32_t)Q) dist = Q;
            s->vx = (int16_t)((int64_t)dx * speed / (int64_t)dist);
            s->vy = (int16_t)((int64_t)dy * speed / (int64_t)dist);
            err = 30 - g->level * 3 - (int)(g->score / 4000);
            if (err < 4) err = 4;
            jitter = (int)game_range(&g->rng, -err, err);
            s->vx = (int16_t)(s->vx - s->vy * jitter / 100);
            s->vy = (int16_t)(s->vy + s->vx * jitter / 100);
        } else {
            uint8_t a = (uint8_t)game_rand(&g->rng);
            s->vx = (int16_t)(dir_sin(a) * speed / 127);
            s->vy = (int16_t)(-dir_cos(a) * speed / 127);
        }
        s->ttl = 70;
        g->ufo_fire_cd = g->ufo_small ? (int)game_range(&g->rng, 40, 65)
                                      : (int)game_range(&g->rng, 55, 85);
        return;
    }
    g->ufo_fire_cd = 10;              /* all its shots are out: try again soon */
}

static void move_shots(FwAsteroids *g, FwAsteroidShot *shots, int count, bool damp){
    for (int i = 0; i < count; ++i) {
        FwAsteroidShot *s = &shots[i];
        if (s->ttl <= 0) continue;
        if (--s->ttl <= 0) { s->ttl = 0; continue; }
        if (damp) { s->vx = (int16_t)(s->vx * 15 / 16); s->vy = (int16_t)(s->vy * 15 / 16); }
        s->x += s->vx;
        s->y += s->vy;
        wrap(g, &s->x, &s->y);
    }
}

static void move_world(FwAsteroids *g){
    for (int i = 0; i < FW_ASTEROIDS_MAX_ROCKS; ++i) {
        FwAsteroidRock *r = &g->rocks[i];
        if (!r->size) continue;
        r->x += r->vx;
        r->y += r->vy;
        r->angle = (uint8_t)(r->angle + r->spin);
        wrap(g, &r->x, &r->y);
    }
    move_shots(g, g->shots, FW_ASTEROIDS_MAX_SHOTS, false);
    move_shots(g, g->ufo_shots, FW_ASTEROIDS_UFO_SHOTS, false);
    move_shots(g, g->debris, FW_ASTEROIDS_DEBRIS, true);
    if (g->ufo_alive) {
        g->ufo_x += g->ufo_vx;
        g->ufo_y += g->ufo_vy;
        if (g->ufo_y < (FIELD_TOP + 4) * Q) { g->ufo_y = (FIELD_TOP + 4) * Q; g->ufo_vy = abs32(g->ufo_vy); }
        if (g->ufo_y > (g->height - 5) * Q) { g->ufo_y = (g->height - 5) * Q; g->ufo_vy = -abs32(g->ufo_vy); }
        if (g->ufo_x < -8 * Q || g->ufo_x > (g->width + 8) * Q) {
            g->ufo_alive = false;     /* crossed the field and left */
            schedule_ufo(g, false);
        }
    }
}

static void collide(FwAsteroids *g){
    /* the ship's shots against rocks and the saucer */
    for (int i = 0; i < FW_ASTEROIDS_MAX_SHOTS; ++i) {
        FwAsteroidShot *s = &g->shots[i];
        if (s->ttl <= 0) continue;
        for (int j = 0; j < FW_ASTEROIDS_MAX_ROCKS && s->ttl > 0; ++j) {
            FwAsteroidRock *r = &g->rocks[j];
            if (r->size && near(g, s->x, s->y, r->x, r->y, fw_asteroids_rock_radius(r->size) + 1)) {
                s->ttl = 0;
                destroy_rock(g, j, true);
            }
        }
        if (s->ttl > 0 && g->ufo_alive &&
            near(g, s->x, s->y, g->ufo_x, g->ufo_y, (g->ufo_small ? UFO_R_SMALL : UFO_R_LARGE) + 1)) {
            s->ttl = 0;
            add_score(g, g->ufo_small ? 1000u : 200u);
            burst(g, g->ufo_x, g->ufo_y, 8, 200);
            g->ufo_alive = false;
            schedule_ufo(g, false);
        }
    }
    /* the saucer's shots against rocks (no score) and the ship */
    for (int i = 0; i < FW_ASTEROIDS_UFO_SHOTS; ++i) {
        FwAsteroidShot *s = &g->ufo_shots[i];
        if (s->ttl <= 0) continue;
        for (int j = 0; j < FW_ASTEROIDS_MAX_ROCKS && s->ttl > 0; ++j) {
            FwAsteroidRock *r = &g->rocks[j];
            if (r->size && near(g, s->x, s->y, r->x, r->y, fw_asteroids_rock_radius(r->size) + 1)) {
                s->ttl = 0;
                destroy_rock(g, j, false);
            }
        }
        if (s->ttl > 0 && g->ship_alive && g->invuln <= 0 &&
            near(g, s->x, s->y, g->ship_x, g->ship_y, SHIP_R + 1)) {
            s->ttl = 0;
            kill_ship(g);
        }
    }
    /* the saucer against a rock: both go, no score */
    if (g->ufo_alive) {
        for (int j = 0; j < FW_ASTEROIDS_MAX_ROCKS; ++j) {
            FwAsteroidRock *r = &g->rocks[j];
            if (r->size && near(g, g->ufo_x, g->ufo_y, r->x, r->y,
                                fw_asteroids_rock_radius(r->size) + (g->ufo_small ? UFO_R_SMALL : UFO_R_LARGE) - 2)) {
                burst(g, g->ufo_x, g->ufo_y, 8, 200);
                g->ufo_alive = false;
                schedule_ufo(g, false);
                destroy_rock(g, j, false);
                break;
            }
        }
    }
    /* the ship against rocks and the saucer */
    if (g->ship_alive && g->invuln <= 0) {
        for (int j = 0; j < FW_ASTEROIDS_MAX_ROCKS; ++j) {
            FwAsteroidRock *r = &g->rocks[j];
            if (r->size && near(g, g->ship_x, g->ship_y, r->x, r->y,
                                fw_asteroids_rock_radius(r->size) + SHIP_R - 1)) {
                destroy_rock(g, j, false);
                kill_ship(g);
                return;
            }
        }
        if (g->ufo_alive && near(g, g->ship_x, g->ship_y, g->ufo_x, g->ufo_y,
                                 (g->ufo_small ? UFO_R_SMALL : UFO_R_LARGE) + SHIP_R - 1)) {
            burst(g, g->ufo_x, g->ufo_y, 8, 200);
            g->ufo_alive = false;
            schedule_ufo(g, false);
            kill_ship(g);
        }
    }
}

void fw_asteroids_tick(FwAsteroids *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    uint8_t held = (uint8_t)(p->held & FW_HELD_ALL);
    uint8_t edge = (uint8_t)(held & ~g->prev_held);
    ++g->ticks;

    if (g->phase == FW_GAME_OVER) {
        ++g->wait;
        move_world(g);
        if (p->action || ((edge & FW_HELD_ATTACK) && g->wait > 50)) {
            uint32_t rng = g->rng;
            fw_asteroids_init(g, g->width, g->height, rng);
        }
        g->prev_held = held;
        return;
    }
    if (g->phase == FW_GAME_READY) {
        move_world(g);
        if (p->action || (edge & FW_HELD_ATTACK) || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        g->prev_held = held;
        return;
    }

    if (g->fire_cd > 0) --g->fire_cd;
    if (g->hyper_cd > 0) --g->hyper_cd;
    if (g->invuln > 0) --g->invuln;

    if (g->ship_alive) {
        int32_t speed2;
        if (held & FW_HELD_LEFT) g->angle = (uint8_t)(g->angle - TURN);
        if (held & FW_HELD_RIGHT) g->angle = (uint8_t)(g->angle + TURN);
        g->thrusting = (held & FW_HELD_UP) != 0;
        if (g->thrusting) {
            g->ship_vx += dir_sin(g->angle) * THRUST / 127;
            g->ship_vy -= dir_cos(g->angle) * THRUST / 127;
        }
        g->ship_vx = g->ship_vx * 255 / 256;      /* a whisper of damping */
        g->ship_vy = g->ship_vy * 255 / 256;
        speed2 = g->ship_vx * g->ship_vx / Q + g->ship_vy * g->ship_vy / Q;
        if (speed2 > SHIP_MAX_SPEED * SHIP_MAX_SPEED / Q) {
            int32_t speed = (int32_t)isqrt32((uint32_t)speed2) * 16;
            g->ship_vx = g->ship_vx * SHIP_MAX_SPEED / speed;
            g->ship_vy = g->ship_vy * SHIP_MAX_SPEED / speed;
        }
        g->ship_x += g->ship_vx;
        g->ship_y += g->ship_vy;
        wrap(g, &g->ship_x, &g->ship_y);
        if ((held & FW_HELD_ATTACK) && g->fire_cd <= 0) fire(g);
        if ((edge & (FW_HELD_BLOCK | FW_HELD_DOWN)) && g->hyper_cd <= 0) hyperspace(g);
    } else {
        /* return to the centre once it is clear (or after a long wait,
         * with grace, so a rock parked there cannot lock the game) */
        bool clear = true;
        int32_t cx = g->width / 2 * Q, cy = (FIELD_TOP + field_h(g) / 2) * Q;
        if (g->respawn > 0) --g->respawn;
        for (int j = 0; j < FW_ASTEROIDS_MAX_ROCKS; ++j)
            if (g->rocks[j].size && near(g, cx, cy, g->rocks[j].x, g->rocks[j].y, 20)) clear = false;
        if (g->ufo_alive && near(g, cx, cy, g->ufo_x, g->ufo_y, 20)) clear = false;
        if (g->respawn <= 0 && (clear || p->action)) {
            g->ship_x = cx;
            g->ship_y = cy;
            g->ship_vx = g->ship_vy = 0;
            g->angle = 0;
            g->ship_alive = true;
            g->invuln = RESPAWN_INVULN;
        }
    }

    /* the saucer: arrives now and then, zigzags, shoots */
    if (!g->ufo_alive) {
        if (g->rocks_left > 0 && --g->ufo_timer <= 0) spawn_ufo(g);
    } else {
        if (--g->ufo_timer <= 0) {
            int step = g->ufo_small ? 95 : 70;
            g->ufo_vy = (int)game_range(&g->rng, -1, 1) * step;
            g->ufo_timer = (int)game_range(&g->rng, 40, 90);
        }
        if (--g->ufo_fire_cd <= 0) ufo_fire(g);
    }

    move_world(g);
    collide(g);

    if (g->phase == FW_GAME_PLAYING && g->rocks_left <= 0 && !g->ufo_alive) {
        ++g->level;
        start_level(g);
    }
    g->prev_held = held;
}

/* ------------------------------------------------------------ drawing */

static void line(const FwSurface *s, int x0, int y0, int x1, int y1, FwRgb c){
    int dx = x1 >= x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 >= y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;   /* dy negative */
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

/* Offsets to draw a shape at so it wraps around the field edges. */
static int wrap_offsets(int centre, int radius, int span, int out[2]){
    out[0] = 0;
    out[1] = centre < radius + 2 ? span : centre > span - radius - 3 ? -span : 0;
    return out[1] ? 2 : 1;
}

static void draw_rock(const FwAsteroids *g, const FwSurface *s, const FwAsteroidRock *r){
    int cx = (int)(r->x / Q), cy = (int)(r->y / Q);
    int radius = fw_asteroids_rock_radius(r->size);
    int ox[2], oy[2], nx, ny;
    nx = wrap_offsets(cx, radius + 2, g->width, ox);
    ny = wrap_offsets(cy - FIELD_TOP, radius + 2, field_h(g), oy);
    for (int a = 0; a < nx; ++a)
        for (int b = 0; b < ny; ++b) {
            int px[10], py[10];
            for (int i = 0; i < 10; ++i) {
                uint8_t ang = (uint8_t)(r->angle + i * 26 + (r->shape & 31));
                int rad = radius * ROCK_SHAPE[r->shape & 3][i] / 100;
                px[i] = cx + ox[a] + dir_sin(ang) * rad / 127;
                py[i] = cy + oy[b] - dir_cos(ang) * rad / 127;
            }
            for (int i = 0; i < 10; ++i)
                line(s, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10], ROCK_COLOR[r->size]);
        }
}

/* A point in ship frame (right, forward) rotated to panel pixels. */
static void ship_point(const FwAsteroids *g, int cx, int cy, int right, int forward, int *x, int *y){
    *x = cx + (dir_cos(g->angle) * right + dir_sin(g->angle) * forward) / 127;
    *y = cy + (dir_sin(g->angle) * right - dir_cos(g->angle) * forward) / 127;
}

static void draw_ship(const FwAsteroids *g, const FwSurface *s){
    static const int8_t hull[4][2] = {{0, 6}, {4, -4}, {0, -2}, {-4, -4}};
    int cx, cy, ox[2], oy[2], nx, ny;
    if (!g->ship_alive) return;
    if (g->invuln > 0 && (g->ticks / 4) % 4 == 3) return;    /* blink while untouchable */
    cx = (int)(g->ship_x / Q);
    cy = (int)(g->ship_y / Q);
    nx = wrap_offsets(cx, 8, g->width, ox);
    ny = wrap_offsets(cy - FIELD_TOP, 8, field_h(g), oy);
    for (int a = 0; a < nx; ++a)
        for (int b = 0; b < ny; ++b) {
            int px[4], py[4];
            for (int i = 0; i < 4; ++i) ship_point(g, cx + ox[a], cy + oy[b], hull[i][0], hull[i][1], &px[i], &py[i]);
            for (int i = 0; i < 4; ++i) line(s, px[i], py[i], px[(i + 1) % 4], py[(i + 1) % 4], SHIP);
            if (g->thrusting && g->phase == FW_GAME_PLAYING) {
                int fx[3], fy[3], len = 7 + (int)(g->ticks & 1) * 2;
                ship_point(g, cx + ox[a], cy + oy[b], -2, -4, &fx[0], &fy[0]);
                ship_point(g, cx + ox[a], cy + oy[b], 0, -len, &fx[1], &fy[1]);
                ship_point(g, cx + ox[a], cy + oy[b], 2, -4, &fx[2], &fy[2]);
                line(s, fx[0], fy[0], fx[1], fy[1], FLAME);
                line(s, fx[1], fy[1], fx[2], fy[2], FLAME);
            }
        }
}

static void draw_ufo(const FwAsteroids *g, const FwSurface *s){
    int cx, cy, r, ox[2], nx;
    FwRgb c;
    if (!g->ufo_alive) return;
    cx = (int)(g->ufo_x / Q);
    cy = (int)(g->ufo_y / Q);
    r = g->ufo_small ? UFO_R_SMALL : UFO_R_LARGE;
    c = g->ufo_small ? UFO_SMALL : UFO_LARGE;
    nx = wrap_offsets(cx, r + 2, g->width, ox);
    for (int a = 0; a < nx; ++a) {
        int x = cx + ox[a];
        line(s, x - r, cy + 1, x + r, cy + 1, c);                 /* the disc */
        line(s, x - r, cy + 1, x - r + 2, cy + 3, c);
        line(s, x - r + 2, cy + 3, x + r - 2, cy + 3, c);
        line(s, x + r - 2, cy + 3, x + r, cy + 1, c);
        line(s, x - r / 2, cy, x - r / 3, cy - 3, c);             /* the dome */
        line(s, x - r / 3, cy - 3, x + r / 3, cy - 3, c);
        line(s, x + r / 3, cy - 3, x + r / 2, cy, c);
        fw_fill_rect(s, x - 1, cy + 2, 1, 1, c);                  /* a window light */
        fw_fill_rect(s, x + 2, cy + 2, 1, 1, c);
    }
}

void fw_asteroids_draw(const FwAsteroids *g, const FwSurface *s){
    char text[20];
    fw_clear(s);
    for (int i = 0; i < 42; ++i) {                                /* a fixed starfield */
        static const FwRgb STAR[3] = {{40, 45, 60}, {70, 75, 90}, {110, 115, 130}};
        fw_fill_rect(s, (i * 53 + 29) % g->width, FIELD_TOP + (i * 37 + 11) % field_h(g), 1, 1, STAR[i % 3]);
    }
    for (int i = 0; i < FW_ASTEROIDS_MAX_ROCKS; ++i)
        if (g->rocks[i].size) draw_rock(g, s, &g->rocks[i]);
    draw_ufo(g, s);
    for (int i = 0; i < FW_ASTEROIDS_DEBRIS; ++i)
        if (g->debris[i].ttl > 0)
            fw_fill_rect(s, (int)(g->debris[i].x / Q), (int)(g->debris[i].y / Q), 1, 1, DEBRIS);
    for (int i = 0; i < FW_ASTEROIDS_MAX_SHOTS; ++i)
        if (g->shots[i].ttl > 0)
            fw_fill_rect(s, (int)(g->shots[i].x / Q), (int)(g->shots[i].y / Q), 2, 2, SHOT);
    for (int i = 0; i < FW_ASTEROIDS_UFO_SHOTS; ++i)
        if (g->ufo_shots[i].ttl > 0)
            fw_fill_rect(s, (int)(g->ufo_shots[i].x / Q), (int)(g->ufo_shots[i].y / Q), 2, 2, UFO_SHOT);
    draw_ship(g, s);

    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, HUD, 1);
    snprintf(text, sizeof text, "L%d", g->level);
    fw_text_draw(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 0, text, HUD, 1);
    if (g->hyper_cd <= 0 && g->ship_alive)                        /* hyperspace ready */
        fw_fill_rect(s, g->width - 34, 3, 2, 2, SHIP);
    for (int i = 0; i + 1 < g->lives && i < 5; ++i) {             /* reserve ships */
        int x = g->width - 6 - 8 * i;
        line(s, x, 1, x - 3, 6, SHIP);
        line(s, x, 1, x + 3, 6, SHIP);
        line(s, x - 2, 5, x + 2, 5, SHIP);
    }
    if (g->phase == FW_GAME_READY) {
        snprintf(text, sizeof text, "LEVEL %d", g->level);
        fw_text_draw_bg(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, g->height / 2 - 14,
                        text, BANNER, (FwRgb){0, 0, 0}, 1);
    } else if (g->phase == FW_GAME_OVER) {
        static const char over[] = "GAME OVER";
        fw_text_draw_bg(s, (g->width - (int)(sizeof over - 1) * FW_FONT_ADVANCE) / 2, g->height / 2 - 4,
                        over, BANNER, (FwRgb){0, 0, 0}, 1);
    }
}
