/* Galaga: a ship along the bottom against a swaying 4x8 formation --
 * bosses (two hits) over butterflies over bees. Enemies swoop in to
 * their slots when a wave starts, divers loop down at the ship firing
 * as they come and rejoin from the top, and the formation shoots back
 * more as waves rise. Two player shots in flight at most, as in the
 * arcade game; a diver is worth double. Three ships, an extra at
 * 20 000. The ship follows the phone's drag or the held direction;
 * firing is the action button or holding attack. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define SHIP_Y 58                   /* ship centre row, panel px */
#define SHIP_HALF 5
#define ENEMY_HALF_W 4
#define ENEMY_HALF_H 3
#define SLOT_X0 24                  /* formation: 8 columns, 12 px apart */
#define SLOT_DX 12
#define SLOT_Y0 13                  /* 4 rows, 9 px apart */
#define SLOT_DY 9
#define READY_WAIT 60               /* 1.2 s */
#define FIRE_CD 10
#define RESPAWN_WAIT 75
#define INVULN_TICKS 100

static const FwRgb HUD = {150, 150, 150}, BANNER = {255, 200, 0};
static const FwRgb SHIP = {255, 255, 255}, SHIP_RED = {255, 40, 40}, SHOT = {255, 240, 160};
static const FwRgb EBULLET = {255, 80, 80}, STAR = {70, 70, 90};
static const FwRgb ROW_COLOR[FW_GALAGA_ROWS] = {
    {0, 220, 120}, {255, 60, 60}, {255, 60, 60}, {60, 140, 255},
};
static const int POINTS[FW_GALAGA_ROWS] = {150, 80, 80, 50};   /* boss, butterfly, butterfly, bee */
/* sin over a turn, 16 steps, scaled by 256 */
static const int16_t SIN16[16] = {0, 98, 181, 237, 256, 237, 181, 98,
                                  0, -98, -181, -237, -256, -237, -181, -98};

int fw_galaga_left(const FwGalaga *g){
    int n = 0;
    for (int i = 0; i < FW_GALAGA_ENEMIES; ++i) n += g->enemy[i].state != FW_GALAGA_DEAD;
    return n;
}

/* Formation sway: a slow triangle, +-6 px. */
static int sway(const FwGalaga *g){
    int t = (int)((g->ticks / 6) % 48);
    return (t < 24 ? t : 48 - t) / 2 - 6;
}

static void slot_pos(const FwGalaga *g, int i, int32_t *x, int32_t *y){
    *x = (SLOT_X0 + (i % FW_GALAGA_COLS) * SLOT_DX + sway(g)) * Q;
    *y = (SLOT_Y0 + (i / FW_GALAGA_COLS) * SLOT_DY) * Q;
}

static void start_wave(FwGalaga *g){
    for (int i = 0; i < FW_GALAGA_ENEMIES; ++i) {
        int row = i / FW_GALAGA_COLS, col = i % FW_GALAGA_COLS;
        struct FwGalagaEnemy *e = &g->enemy[i];
        e->state = FW_GALAGA_ENTER;
        e->hp = (uint8_t)(row == 0 ? 2 : 1);
        /* swoop in from the top, alternating sides, staggered by row */
        e->x = (col % 2 ? g->width - 8 - col * 4 : 8 + col * 4) * Q;
        e->y = -6 * Q;
        e->vx = e->vy = 0;
        e->t = (int16_t)(-(row * 24 + col * 5));
        e->fired = 0;
    }
    memset(g->shot, 0, sizeof g->shot);
    memset(g->ebullet, 0, sizeof g->ebullet);
    g->dive_in = 160;
    g->fire_cd = 0;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

void fw_galaga_init(FwGalaga *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);        /* padding too: one seed, one game */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->score = 0;
    g->wave = 1;
    g->lives = FW_GALAGA_LIVES;
    g->ship_x = width / 2 * Q;
    g->next_extra_life = 20000;
    start_wave(g);
}

static void move_ship(FwGalaga *g, const FwGamePlayer *p){
    int32_t lo = SHIP_HALF * Q, hi = (g->width - SHIP_HALF) * Q;
    if (p->target != FW_GAME_NO_TARGET) {
        int32_t want = clamp32(p->target * Q, lo, hi);
        g->ship_x += clamp32(want - g->ship_x, -3 * Q, 3 * Q);
    } else if (p->held & (FW_HELD_LEFT | FW_HELD_RIGHT)) {
        g->ship_x += ((p->held & FW_HELD_RIGHT) ? 2 * Q : 0) -
                     ((p->held & FW_HELD_LEFT) ? 2 * Q : 0);
    } else {
        g->ship_x += p->dir * 2 * Q;
    }
    g->ship_x = clamp32(g->ship_x, lo, hi);
}

static void fire(FwGalaga *g){
    if (g->fire_cd > 0 || g->ship_wait > 0) return;
    for (int i = 0; i < FW_GALAGA_SHOTS; ++i)
        if (!g->shot[i].alive) {
            g->shot[i].x = g->ship_x;
            g->shot[i].y = (SHIP_Y - 5) * Q;
            g->shot[i].vx = 0;
            g->shot[i].vy = -7 * Q / 2;
            g->shot[i].alive = 1;
            g->fire_cd = FIRE_CD;
            return;
        }
}

static void enemy_fire(FwGalaga *g, int32_t x, int32_t y){
    for (int i = 0; i < FW_GALAGA_EBULLETS; ++i)
        if (!g->ebullet[i].alive) {
            g->ebullet[i].x = x;
            g->ebullet[i].y = y + ENEMY_HALF_H * Q;
            g->ebullet[i].vx = clamp32((g->ship_x - x) / 64, -Q / 2, Q / 2);
            g->ebullet[i].vy = 3 * Q / 2 + (g->wave > 4 ? Q / 2 : 0);
            g->ebullet[i].alive = 1;
            return;
        }
}

static void kill_ship(FwGalaga *g){
    if (g->invuln > 0 || g->ship_wait > 0) return;
    if (--g->lives <= 0) {
        g->lives = 0;
        g->phase = FW_GAME_OVER;
        return;
    }
    g->ship_wait = RESPAWN_WAIT;
    g->ship_x = g->width / 2 * Q;
    memset(g->ebullet, 0, sizeof g->ebullet);
}

/* Steer towards a point at a capped speed; true when (nearly) there. */
static bool steer(struct FwGalagaEnemy *e, int32_t tx, int32_t ty, int32_t cap){
    int32_t dx = tx - e->x, dy = ty - e->y;
    e->vx = clamp32(dx / 6, -cap, cap);
    e->vy = clamp32(dy / 6, -cap, cap);
    e->x += e->vx;
    e->y += e->vy;
    return abs32(dx) < Q && abs32(dy) < Q;
}

static void step_enemies(FwGalaga *g){
    /* send a diver now and then, oftener on later waves */
    if (--g->dive_in <= 0) {
        int interval = 170 - 18 * g->wave, tries;
        g->dive_in = (interval < 55 ? 55 : interval) + (int)game_range(&g->rng, 0, 60);
        for (tries = 0; tries < 12; ++tries) {
            int i = (int)game_range(&g->rng, 0, FW_GALAGA_ENEMIES - 1);
            if (g->enemy[i].state == FW_GALAGA_FORMATION) {
                g->enemy[i].state = FW_GALAGA_DIVE;
                g->enemy[i].t = 0;
                g->enemy[i].fired = 0;
                g->enemy[i].vy = Q;
                g->enemy[i].vx = 0;
                break;
            }
        }
    }
    for (int i = 0; i < FW_GALAGA_ENEMIES; ++i) {
        struct FwGalagaEnemy *e = &g->enemy[i];
        int32_t sx, sy;
        switch (e->state) {
        case FW_GALAGA_DEAD:
            break;
        case FW_GALAGA_ENTER:
            if (e->t < 0) { ++e->t; break; }
            slot_pos(g, i, &sx, &sy);
            if (steer(e, sx, sy, 2 * Q)) e->state = FW_GALAGA_FORMATION;
            break;
        case FW_GALAGA_FORMATION:
            slot_pos(g, i, &sx, &sy);
            e->x = sx;
            e->y = sy;
            /* the formation shoots back, rarely at first */
            if (g->ship_wait == 0 &&
                game_range(&g->rng, 0, 5200 - 440 * (g->wave < 8 ? g->wave : 8)) == 0)
                enemy_fire(g, e->x, e->y);
            break;
        case FW_GALAGA_DIVE: {
            int32_t weave;
            ++e->t;
            /* curve down at the ship with a weave, speeding up */
            e->vy = Q + e->t * 3;
            if (e->vy > 2 * Q) e->vy = 2 * Q;
            weave = SIN16[(e->t / 3) & 15] * Q / 256;
            e->vx = clamp32((g->ship_x - e->x) / 24, -3 * Q / 2, 3 * Q / 2) + weave;
            e->x += e->vx;
            e->y += e->vy;
            if (e->x < ENEMY_HALF_W * Q) e->x = ENEMY_HALF_W * Q;
            if (e->x > (g->width - ENEMY_HALF_W) * Q) e->x = (g->width - ENEMY_HALF_W) * Q;
            if (!e->fired && e->y > 34 * Q && g->ship_wait == 0) {
                e->fired = 1;
                enemy_fire(g, e->x, e->y);
            }
            if (e->y > (g->height + 6) * Q) {      /* loop back in from the top */
                slot_pos(g, i, &sx, &sy);
                e->x = sx;
                e->y = -6 * Q;
                e->state = FW_GALAGA_RETURN;
            }
            break;
        }
        case FW_GALAGA_RETURN:
            slot_pos(g, i, &sx, &sy);
            if (steer(e, sx, sy, 2 * Q)) e->state = FW_GALAGA_FORMATION;
            break;
        }
    }
}

static void step_playing(FwGalaga *g, const FwGamePlayer *p){
    bool attack = (p->held & FW_HELD_ATTACK) != 0;
    if (g->fire_cd > 0) --g->fire_cd;
    if (g->invuln > 0) --g->invuln;
    if (g->ship_wait > 0 && --g->ship_wait == 0) g->invuln = INVULN_TICKS;
    move_ship(g, p);
    if (p->action || (attack && g->fire_cd == 0)) fire(g);

    step_enemies(g);

    /* player shots */
    for (int i = 0; i < FW_GALAGA_SHOTS; ++i) {
        struct FwGalagaBullet *b = &g->shot[i];
        if (!b->alive) continue;
        b->y += b->vy;
        if (b->y < 6 * Q) { b->alive = 0; continue; }
        for (int j = 0; j < FW_GALAGA_ENEMIES; ++j) {
            struct FwGalagaEnemy *e = &g->enemy[j];
            if (e->state == FW_GALAGA_DEAD || (e->state == FW_GALAGA_ENTER && e->t < 0))
                continue;
            if (abs32(b->x - e->x) <= ENEMY_HALF_W * Q &&
                abs32(b->y - e->y) <= ENEMY_HALF_H * Q) {
                b->alive = 0;
                if (--e->hp <= 0) {
                    int pts = POINTS[j / FW_GALAGA_COLS];
                    if (e->state == FW_GALAGA_DIVE) pts *= 2;
                    if (j / FW_GALAGA_COLS == 0 && e->state == FW_GALAGA_DIVE) pts = 400;
                    g->score += (uint32_t)pts;
                    e->state = FW_GALAGA_DEAD;
                    if (g->score >= g->next_extra_life) {
                        g->next_extra_life += 20000;
                        ++g->lives;
                    }
                }
                break;
            }
        }
    }
    /* enemy shots and divers against the ship */
    for (int i = 0; i < FW_GALAGA_EBULLETS; ++i) {
        struct FwGalagaBullet *b = &g->ebullet[i];
        if (!b->alive) continue;
        b->x += b->vx;
        b->y += b->vy;
        if (b->y > g->height * Q) { b->alive = 0; continue; }
        if (g->ship_wait == 0 && abs32(b->x - g->ship_x) <= SHIP_HALF * Q &&
            abs32(b->y - SHIP_Y * Q) <= 3 * Q) {
            b->alive = 0;
            kill_ship(g);
        }
    }
    if (g->ship_wait == 0)
        for (int i = 0; i < FW_GALAGA_ENEMIES; ++i) {
            struct FwGalagaEnemy *e = &g->enemy[i];
            if (e->state != FW_GALAGA_DIVE) continue;
            if (abs32(e->x - g->ship_x) <= (SHIP_HALF + ENEMY_HALF_W - 2) * Q &&
                abs32(e->y - SHIP_Y * Q) <= 5 * Q) {
                e->state = FW_GALAGA_DEAD;
                kill_ship(g);
                break;
            }
        }

    if (g->phase == FW_GAME_PLAYING && fw_galaga_left(g) == 0) {
        ++g->wave;
        g->ship_wait = 0;
        start_wave(g);
    }
}

void fw_galaga_tick(FwGalaga *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    bool start = p->action || ((p->held & FW_HELD_ATTACK) && !(g->prev_held & FW_HELD_ATTACK));
    ++g->ticks;
    switch (g->phase) {
    case FW_GAME_READY:
        move_ship(g, p);
        if (start || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        break;
    case FW_GAME_PLAYING:
        step_playing(g, p);
        break;
    case FW_GAME_OVER:
        if (start) {
            uint32_t rng = g->rng;
            fw_galaga_init(g, g->width, g->height, rng);
        }
        break;
    }
    g->prev_held = p->held;
}

/* 7x5 sprites, bit 6 = left; wings flap with the tick clock. */
static const uint8_t SPRITE[FW_GALAGA_ROWS][2][5] = {
    {{0x22, 0x77, 0x7f, 0x3e, 0x14}, {0x00, 0x63, 0x7f, 0x3e, 0x14}},   /* boss */
    {{0x41, 0x63, 0x3e, 0x1c, 0x22}, {0x00, 0x41, 0x3e, 0x1c, 0x22}},   /* butterfly */
    {{0x41, 0x63, 0x3e, 0x1c, 0x22}, {0x00, 0x41, 0x3e, 0x1c, 0x22}},
    {{0x14, 0x3e, 0x7f, 0x3e, 0x14}, {0x00, 0x22, 0x7f, 0x22, 0x00}},   /* bee */
};
static const uint8_t SHIP_SPRITE[6] = {0x08, 0x08, 0x1c, 0x3e, 0x7f, 0x55};   /* 7 wide, bit 6 left */

static void draw_sprite(const FwSurface *s, int cx, int cy, const uint8_t *rows, int h, FwRgb c){
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < 7; ++x)
            if (rows[y] & (1u << (6 - x)))
                fw_fill_rect(s, cx - 3 + x, cy - h / 2 + y, 1, 1, c);
}

void fw_galaga_draw(const FwGalaga *g, const FwSurface *s){
    char text[24];
    int flap = (int)((g->ticks / 12) & 1);
    fw_clear(s);
    for (int i = 0; i < 28; ++i) {          /* scrolling starfield */
        int x = (i * 37 + 11) % g->width;
        int y = (int)(((uint32_t)i * 53 + g->ticks / 2) % (uint32_t)g->height);
        fw_fill_rect(s, x, y, 1, 1, STAR);
    }
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, HUD, 1);
    snprintf(text, sizeof text, "W%d", g->wave);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);
    for (int i = 0; i < g->lives - 1 && i < 5; ++i)     /* spare ships */
        draw_sprite(s, 6 + i * 10, g->height - 3, SHIP_SPRITE, 6, HUD);

    for (int i = 0; i < FW_GALAGA_ENEMIES; ++i) {
        const struct FwGalagaEnemy *e = &g->enemy[i];
        int row = i / FW_GALAGA_COLS;
        FwRgb c;
        if (e->state == FW_GALAGA_DEAD || (e->state == FW_GALAGA_ENTER && e->t < 0)) continue;
        c = ROW_COLOR[row];
        if (row == 0 && e->hp == 1) c = (FwRgb){160, 80, 255};   /* wounded boss */
        draw_sprite(s, (int)(e->x / Q), (int)(e->y / Q), SPRITE[row][flap], 5, c);
    }
    for (int i = 0; i < FW_GALAGA_SHOTS; ++i)
        if (g->shot[i].alive)
            fw_fill_rect(s, (int)(g->shot[i].x / Q), (int)(g->shot[i].y / Q) - 2, 1, 4, SHOT);
    for (int i = 0; i < FW_GALAGA_EBULLETS; ++i)
        if (g->ebullet[i].alive)
            fw_fill_rect(s, (int)(g->ebullet[i].x / Q), (int)(g->ebullet[i].y / Q) - 1, 1, 3, EBULLET);

    if (g->phase != FW_GAME_OVER && g->ship_wait == 0 &&
        !(g->invuln > 0 && (g->ticks / 4) % 2)) {
        draw_sprite(s, (int)(g->ship_x / Q), SHIP_Y, SHIP_SPRITE, 6, SHIP);
        fw_fill_rect(s, (int)(g->ship_x / Q), SHIP_Y + 3, 1, 1, SHIP_RED);
    }
    if (g->phase == FW_GAME_READY) {
        snprintf(text, sizeof text, "WAVE %d", g->wave);
        fw_text_draw_bg(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 46, text,
                        BANNER, (FwRgb){0, 0, 0}, 1);
    } else if (g->phase == FW_GAME_OVER) {
        static const char over[] = "GAME OVER";
        fw_text_draw_bg(s, (g->width - (int)(sizeof over - 1) * FW_FONT_ADVANCE) / 2, 30, over,
                        BANNER, (FwRgb){0, 0, 0}, 1);
    }
}
