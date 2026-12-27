/* Centipede: the segmented invader winds down a 32x14 mushroom field
 * (4 px cells under the HUD strip), reversing and dropping a row at every
 * mushroom or wall, bouncing inside the player's bottom four rows once it
 * gets there. Shooting a segment turns it into a mushroom and splits the
 * chain; the segment behind the gap becomes a new head. A spider hunts in
 * the player's zone eating mushrooms, a flea drops in leaving mushrooms
 * when the player's zone runs low, and a scorpion poisons mushrooms as it
 * crosses -- a segment that touches a poisoned one dives straight down.
 * The player moves freely in the bottom rows and fires up. Classic
 * scoring; later levels trade body length for lone heads and speed.
 * No allocation; a seed and an input sequence replay the same game. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define DEATH_WAIT 75                 /* 1.5 s */
#define TOP FW_CENTIPEDE_TOP
#define CELL FW_CENTIPEDE_CELL
#define PLAYER_W 5
#define PLAYER_H 4
#define PLAYER_SPEED 384              /* 1.5 px/tick */
#define BULLET_SPEED (4 * Q)
#define FIRE_CD 5                     /* ticks between shots, held fire */
#define MUSHROOMS 36                  /* scattered at the start */
#define EXTRA_EVERY 10000

static const FwRgb WHITE = {255, 255, 255}, HUD = {150, 150, 150};
static const FwRgb BORDER = {45, 45, 45}, BANNER = {255, 200, 0};
static const FwRgb HEAD = {255, 210, 40}, BODY = {70, 220, 90}, LEGS = {30, 130, 50};
static const FwRgb PLAYER = {60, 220, 255}, BULLET = {255, 255, 160};
static const FwRgb STEM = {240, 225, 190}, POISON = {190, 60, 255};
static const FwRgb SPIDER = {200, 80, 255}, FLEA = {255, 90, 60}, SCORPION = {255, 140, 30};
/* mushroom caps change colour with the level, as in the arcade */
static const FwRgb CAPS[] = {
    {255, 60, 60}, {255, 140, 0}, {60, 220, 120}, {60, 140, 255}, {255, 80, 200},
};

int fw_centipede_mushroom(const FwCentipede *g, int col, int row){
    uint8_t byte;
    if (col < 0 || col >= FW_CENTIPEDE_COLS || row < 0 || row >= FW_CENTIPEDE_ROWS) return 0;
    byte = g->mush[row][col / 2];
    return (col & 1) ? byte >> 4 : byte & 15;
}

void fw_centipede_set_mushroom(FwCentipede *g, int col, int row, int nibble){
    uint8_t *byte;
    if (col < 0 || col >= FW_CENTIPEDE_COLS || row < 0 || row >= FW_CENTIPEDE_ROWS) return;
    byte = &g->mush[row][col / 2];
    if (col & 1) *byte = (uint8_t)((*byte & 15) | ((nibble & 15) << 4));
    else *byte = (uint8_t)((*byte & 0xf0) | (nibble & 15));
}

static int mushroom_hp(const FwCentipede *g, int col, int row){
    return fw_centipede_mushroom(g, col, row) & 7;
}

int fw_centipede_segments_left(const FwCentipede *g){
    int n = 0;
    for (int i = 0; i < FW_CENTIPEDE_MAX_SEGMENTS; ++i) n += g->seg[i].alive;
    return n;
}

int fw_centipede_step_ticks(int level, int segments_left){
    /* 120 ms a cell at level 1, a tick quicker a level and as the chain
     * thins, 40 ms floor */
    int t = 7 - level - (FW_CENTIPEDE_SEGMENTS - segments_left) / 4;
    return t < 2 ? 2 : t > 6 ? 6 : t;
}

static void add_score(FwCentipede *g, uint32_t points){
    g->score += points;
    while (g->score >= g->next_extra) {
        if (g->lives < 9) ++g->lives;
        g->next_extra += EXTRA_EVERY;
    }
}

/* Damaged mushrooms grow back whole (5 points each) and the poison
 * washes off: between lives and between levels, as in the arcade. */
static void restore_mushrooms(FwCentipede *g){
    for (int r = 0; r < FW_CENTIPEDE_ROWS; ++r)
        for (int c = 0; c < FW_CENTIPEDE_COLS; ++c) {
            int hp = mushroom_hp(g, c, r);
            if (hp > 0 && hp < FW_CENTIPEDE_MUSHROOM_HP) add_score(g, 5);
            if (hp > 0) fw_centipede_set_mushroom(g, c, r, FW_CENTIPEDE_MUSHROOM_HP);
        }
}

static int mushrooms_in(const FwCentipede *g, int row0, int row1){
    int n = 0;
    for (int r = row0; r <= row1; ++r)
        for (int c = 0; c < FW_CENTIPEDE_COLS; ++c) n += mushroom_hp(g, c, r) > 0;
    return n;
}

static void scatter_mushrooms(FwCentipede *g, int want){
    /* top the field up to `want`, never in the entry row or on the player */
    for (int tries = 0; tries < 400 && mushrooms_in(g, 0, FW_CENTIPEDE_ROWS - 1) < want; ++tries) {
        int c = (int)game_range(&g->rng, 0, FW_CENTIPEDE_COLS - 1);
        int r = (int)game_range(&g->rng, 1, FW_CENTIPEDE_ROWS - 2);
        if (!mushroom_hp(g, c, r)) fw_centipede_set_mushroom(g, c, r, FW_CENTIPEDE_MUSHROOM_HP);
    }
}

/* The chain for this level: a body that shortens as lone heads take its
 * place, entering along the top row. */
static void spawn_centipede(FwCentipede *g){
    int heads = g->level;                       /* level 1: just the chain */
    int body, idx = 0;
    if (heads > 6) heads = 6;
    body = FW_CENTIPEDE_SEGMENTS - (heads - 1);
    memset(g->seg, 0, sizeof g->seg);
    for (int i = 0; i < body; ++i, ++idx) {
        g->seg[idx].x = (int8_t)(20 - i);
        g->seg[idx].y = 0;
        g->seg[idx].dir = 1;
        g->seg[idx].vy = 1;
        g->seg[idx].head = i == 0;
        g->seg[idx].alive = true;
    }
    for (int i = 1; i < heads; ++i, ++idx) {
        g->seg[idx].x = (int8_t)game_range(&g->rng, 2, FW_CENTIPEDE_COLS - 3);
        g->seg[idx].y = 0;
        g->seg[idx].dir = (int8_t)((i & 1) ? -1 : 1);
        g->seg[idx].vy = 1;
        g->seg[idx].delay = (uint8_t)(i * 14);  /* staggered entry */
        g->seg[idx].head = true;
        g->seg[idx].alive = true;
    }
    g->step = 0;
}

static void clear_visitors(FwCentipede *g){
    g->spider.alive = g->flea.alive = g->scorpion.alive = false;
    g->spider.timer = (int)game_range(&g->rng, 350, 700);
    g->flea.timer = 250;
    g->scorpion.timer = (int)game_range(&g->rng, 700, 1200);
    for (int i = 0; i < FW_CENTIPEDE_BULLETS; ++i) g->bullet[i].alive = false;
}

static void centre_player(FwCentipede *g){
    g->player_x = (g->width - PLAYER_W) / 2 * Q;
    g->player_y = (g->height - PLAYER_H) * Q;
}

void fw_centipede_init(FwCentipede *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
    g->lives = FW_CENTIPEDE_LIVES;
    g->level = 1;
    g->next_extra = EXTRA_EVERY;
    centre_player(g);
    scatter_mushrooms(g, MUSHROOMS);
    spawn_centipede(g);
    clear_visitors(g);
}

/* One centipede step: every entered segment moves at once, each by the
 * same rule, so a body traces its head's path and a split-off chain
 * carries on by itself. */
static void step_centipede(FwCentipede *g){
    struct FwCentipedeSegment next[FW_CENTIPEDE_MAX_SEGMENTS];
    memcpy(next, g->seg, sizeof next);
    for (int i = 0; i < FW_CENTIPEDE_MAX_SEGMENTS; ++i) {
        struct FwCentipedeSegment *s = &g->seg[i], *n = &next[i];
        int nx;
        if (!s->alive) continue;
        if (s->delay) { --n->delay; continue; }
        if (s->diving) {
            n->y = (int8_t)(s->y + 1);
            if (n->y >= FW_CENTIPEDE_ROWS - 1) {
                n->y = FW_CENTIPEDE_ROWS - 1;
                n->diving = false;
                n->vy = -1;
                n->dir = (int8_t)-s->dir;
            }
            continue;
        }
        nx = s->x + s->dir;
        if (nx < 0 || nx >= FW_CENTIPEDE_COLS || mushroom_hp(g, nx, s->y) > 0) {
            /* wall or mushroom: reverse and drop (or bounce in the
             * player's zone) a row, staying in this column */
            int ny = s->y + s->vy;
            n->dir = (int8_t)-s->dir;
            if (ny >= FW_CENTIPEDE_ROWS) { ny = FW_CENTIPEDE_ROWS - 2; n->vy = -1; }
            else if (ny < FW_CENTIPEDE_PLAYER_ROW && s->vy < 0) {
                ny = FW_CENTIPEDE_PLAYER_ROW + 1;
                n->vy = 1;
            }
            n->y = (int8_t)ny;
            if (nx >= 0 && nx < FW_CENTIPEDE_COLS &&
                (fw_centipede_mushroom(g, nx, s->y) & FW_CENTIPEDE_POISON))
                n->diving = true;       /* poisoned: straight down from here */
        } else {
            n->x = (int8_t)nx;
        }
    }
    memcpy(g->seg, next, sizeof g->seg);
}

static bool rect_hit(int32_t x, int32_t y, int w, int h, int px, int py){
    return px * Q >= x && px * Q < x + w * Q && py * Q >= y && py * Q < y + h * Q;
}

static bool player_hit(const FwCentipede *g){
    int px = g->player_x / Q, py = g->player_y / Q;
    for (int i = 0; i < FW_CENTIPEDE_MAX_SEGMENTS; ++i) {
        const struct FwCentipedeSegment *s = &g->seg[i];
        if (!s->alive || s->delay) continue;
        if (px < (s->x + 1) * CELL && px + PLAYER_W > s->x * CELL &&
            py < TOP + (s->y + 1) * CELL && py + PLAYER_H > TOP + s->y * CELL)
            return true;
    }
    if (g->spider.alive && rect_hit(g->spider.x, g->spider.y, 7, 5, px + 2, py + 2)) return true;
    if (g->flea.alive && rect_hit(g->flea.x, g->flea.y, 3, 5, px + 2, py + 2)) return true;
    if (g->scorpion.alive && rect_hit(g->scorpion.x, g->scorpion.y, 8, 3, px + 2, py + 2)) return true;
    return false;
}

static void lose_life(FwCentipede *g){
    if (--g->lives <= 0) {
        g->lives = 0;
        g->phase = FW_GAME_OVER;
        return;
    }
    restore_mushrooms(g);
    spawn_centipede(g);
    clear_visitors(g);
    centre_player(g);
    g->phase = FW_GAME_READY;
    g->wait = DEATH_WAIT;
}

static void next_level(FwCentipede *g){
    ++g->level;
    restore_mushrooms(g);
    scatter_mushrooms(g, MUSHROOMS);
    spawn_centipede(g);
    clear_visitors(g);
    centre_player(g);
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

/* A bullet point (panel px) meets something: score it and say so. */
static bool bullet_hit(FwCentipede *g, int px, int py){
    int col = px / CELL, row = (py - TOP) / CELL;
    if (g->spider.alive && rect_hit(g->spider.x, g->spider.y, 7, 5, px, py)) {
        /* closer to the player pays more: 300 / 600 / 900 */
        int dy = abs32(g->player_y - g->spider.y) / Q;
        add_score(g, dy < 12 ? 900 : dy < 28 ? 600 : 300);
        g->spider.alive = false;
        g->spider.timer = (int)game_range(&g->rng, 350, 700);
        return true;
    }
    if (g->flea.alive && rect_hit(g->flea.x, g->flea.y, 3, 5, px, py)) {
        if (--g->flea.hp <= 0) {
            add_score(g, 200);
            g->flea.alive = false;
            g->flea.timer = 250;
        } else {
            g->flea.vy = 2 * Q;         /* wounded flea drops faster */
        }
        return true;
    }
    if (g->scorpion.alive && rect_hit(g->scorpion.x, g->scorpion.y, 8, 3, px, py)) {
        add_score(g, 1000);
        g->scorpion.alive = false;
        g->scorpion.timer = (int)game_range(&g->rng, 700, 1200);
        return true;
    }
    if (py < TOP || col < 0 || col >= FW_CENTIPEDE_COLS || row < 0 || row >= FW_CENTIPEDE_ROWS)
        return false;
    for (int i = 0; i < FW_CENTIPEDE_MAX_SEGMENTS; ++i) {
        struct FwCentipedeSegment *s = &g->seg[i];
        if (!s->alive || s->delay || s->x != col || s->y != row) continue;
        add_score(g, s->head ? 100 : 10);
        s->alive = false;
        fw_centipede_set_mushroom(g, col, row, FW_CENTIPEDE_MUSHROOM_HP);
        /* the segment behind the gap heads the rest of the chain */
        if (i + 1 < FW_CENTIPEDE_MAX_SEGMENTS && g->seg[i + 1].alive && !g->seg[i + 1].head)
            g->seg[i + 1].head = true;
        return true;
    }
    if (mushroom_hp(g, col, row) > 0) {
        int nibble = fw_centipede_mushroom(g, col, row) - 1;
        if (!(nibble & 7)) {
            add_score(g, 1);
            nibble = 0;
        }
        fw_centipede_set_mushroom(g, col, row, nibble);
        return true;
    }
    return false;
}

static void move_bullets(FwCentipede *g){
    for (int i = 0; i < FW_CENTIPEDE_BULLETS; ++i) {
        struct FwCentipedeBullet *b = &g->bullet[i];
        if (!b->alive) continue;
        for (int sub = 0; sub < BULLET_SPEED / Q && b->alive; ++sub) {
            b->y -= Q;                  /* a pixel at a time: nothing is jumped over */
            if (b->y < TOP * Q || bullet_hit(g, b->x, b->y / Q)) b->alive = false;
        }
    }
}

static void visitors_tick(FwCentipede *g){
    struct FwCentipedeVisitor *sp = &g->spider, *fl = &g->flea, *sc = &g->scorpion;
    int speed_up = g->level > 4 ? 4 : g->level - 1;

    if (!sp->alive && --sp->timer <= 0) {
        int from_left = (int)(game_rand(&g->rng) & 1);
        sp->alive = true;
        sp->x = from_left ? -7 * Q : g->width * Q;
        sp->y = game_range(&g->rng, TOP + 8 * CELL, g->height - 12) * Q;
        sp->vx = (from_left ? 1 : -1) * (160 + 24 * speed_up);
        sp->vy = (game_rand(&g->rng) & 1) ? 128 : -128;
    }
    if (sp->alive) {
        int col, row;
        sp->x += sp->vx;
        sp->y += sp->vy;
        if (sp->y < (TOP + 7 * CELL) * Q) { sp->y = (TOP + 7 * CELL) * Q; sp->vy = abs32(sp->vy); }
        if (sp->y > (g->height - 5) * Q) { sp->y = (g->height - 5) * Q; sp->vy = -abs32(sp->vy); }
        if (sp->x < -8 * Q || sp->x > g->width * Q) {
            sp->alive = false;
            sp->timer = (int)game_range(&g->rng, 350, 700);
        }
        col = (sp->x / Q + 3) / CELL;   /* it eats the mushrooms it crosses */
        row = (sp->y / Q + 2 - TOP) / CELL;
        if (sp->alive && mushroom_hp(g, col, row) > 0) fw_centipede_set_mushroom(g, col, row, 0);
    }

    if (!fl->alive && --fl->timer <= 0) {
        fl->timer = 100;                /* look again in 2 s */
        if (mushrooms_in(g, FW_CENTIPEDE_PLAYER_ROW, FW_CENTIPEDE_ROWS - 1) < 5) {
            fl->alive = true;
            fl->hp = 2;
            fl->x = (game_range(&g->rng, 0, FW_CENTIPEDE_COLS - 1) * CELL + 1) * Q;
            fl->y = TOP * Q;
            fl->vy = 320 + 32 * speed_up;
        }
    }
    if (fl->alive) {
        int row_before = (fl->y / Q - TOP) / CELL, row_after;
        fl->y += fl->vy;
        row_after = (fl->y / Q - TOP) / CELL;
        if (row_after > row_before && row_after < FW_CENTIPEDE_ROWS - 1 &&
            game_rand(&g->rng) % 100 < 45) {    /* leaves mushrooms behind */
            int col = (fl->x / Q) / CELL;
            if (!mushroom_hp(g, col, row_after))
                fw_centipede_set_mushroom(g, col, row_after, FW_CENTIPEDE_MUSHROOM_HP);
        }
        if (fl->y > g->height * Q) { fl->alive = false; fl->timer = 250; }
    }

    if (!sc->alive && --sc->timer <= 0 && g->level >= 2) {
        int from_left = (int)(game_rand(&g->rng) & 1);
        sc->alive = true;
        sc->x = from_left ? -8 * Q : g->width * Q;
        sc->y = (TOP + (int)game_range(&g->rng, 1, 8) * CELL) * Q;
        sc->vx = (from_left ? 1 : -1) * (192 + 16 * speed_up);
    }
    if (sc->alive) {
        int col, row;
        sc->x += sc->vx;
        if (sc->x < -9 * Q || sc->x > g->width * Q) {
            sc->alive = false;
            sc->timer = (int)game_range(&g->rng, 700, 1200);
        }
        col = (sc->x / Q + 4) / CELL;   /* poisons every mushroom it crosses */
        row = (sc->y / Q - TOP) / CELL;
        if (sc->alive && mushroom_hp(g, col, row) > 0)
            fw_centipede_set_mushroom(g, col, row,
                                      mushroom_hp(g, col, row) | FW_CENTIPEDE_POISON);
    }
}

void fw_centipede_tick(FwCentipede *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    uint8_t held = p->held;
    ++g->ticks;
    switch (g->phase) {
    case FW_GAME_READY:
        if (p->action || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        g->prev_held = held;
        return;
    case FW_GAME_OVER:
        if (p->action || ((held & FW_HELD_ATTACK) && !(g->prev_held & FW_HELD_ATTACK))) {
            uint32_t rng = g->rng;
            fw_centipede_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;          /* straight back in */
        }
        g->prev_held = held;
        return;
    case FW_GAME_PLAYING:
        break;
    }
    g->prev_held = held;

    /* the player, confined to the bottom rows */
    if (held & FW_HELD_LEFT) g->player_x -= PLAYER_SPEED;
    if (held & FW_HELD_RIGHT) g->player_x += PLAYER_SPEED;
    if (held & FW_HELD_UP) g->player_y -= PLAYER_SPEED;
    if (held & FW_HELD_DOWN) g->player_y += PLAYER_SPEED;
    g->player_x = clamp32(g->player_x, 0, (g->width - PLAYER_W) * Q);
    g->player_y = clamp32(g->player_y, (TOP + FW_CENTIPEDE_PLAYER_ROW * CELL) * Q,
                          (g->height - PLAYER_H) * Q);

    if (g->fire_cd > 0) --g->fire_cd;
    if ((held & FW_HELD_ATTACK || p->action) && g->fire_cd == 0) {
        for (int i = 0; i < FW_CENTIPEDE_BULLETS; ++i)
            if (!g->bullet[i].alive) {
                g->bullet[i].alive = true;
                g->bullet[i].x = g->player_x / Q + PLAYER_W / 2;
                g->bullet[i].y = g->player_y - 2 * Q;
                g->fire_cd = FIRE_CD;
                break;
            }
    }
    move_bullets(g);
    if (fw_centipede_segments_left(g) == 0) { next_level(g); return; }

    if (++g->step >= fw_centipede_step_ticks(g->level, fw_centipede_segments_left(g))) {
        g->step = 0;
        step_centipede(g);
    }
    visitors_tick(g);
    if (player_hit(g)) lose_life(g);
}

/* ------------------------------------------------------------ drawing */

static void draw_mushroom(const FwSurface *s, int col, int row, int nibble, FwRgb cap){
    int x = col * CELL, y = TOP + row * CELL, hp = nibble & 7;
    FwRgb colour = (nibble & FW_CENTIPEDE_POISON) ? POISON : cap;
    if (hp >= 3) {                      /* full cap */
        fw_hline(s, x + 1, y, 2, colour);
        fw_hline(s, x, y + 1, 4, colour);
    } else if (hp == 2) {
        fw_hline(s, x + 1, y, 2, colour);
        fw_hline(s, x + 1, y + 1, 2, colour);
    } else {                            /* chewed down to a stub */
        fw_fill_rect(s, x + 1, y + 1, 2, 1, colour);
    }
    fw_fill_rect(s, x + 1, y + 2, 2, 2, STEM);
}

static void draw_segment(const FwSurface *s, const struct FwCentipedeSegment *seg){
    int x = seg->x * CELL, y = TOP + seg->y * CELL;
    fw_fill_rect(s, x, y + 3, 1, 1, LEGS);      /* feet */
    fw_fill_rect(s, x + 3, y + 3, 1, 1, LEGS);
    fw_fill_rect(s, x, y, 4, 3, seg->head ? HEAD : BODY);
    if (seg->head) {                            /* eyes and antennae, facing travel */
        int eye = seg->dir > 0 ? x + 2 : x;
        fw_fill_rect(s, eye, y + 1, 1, 1, (FwRgb){0, 0, 0});
        fw_fill_rect(s, eye + 1, y + 1, 1, 1, (FwRgb){0, 0, 0});
        fw_fill_rect(s, seg->dir > 0 ? x + 3 : x, y - 1, 1, 1, HEAD);
    }
}

static void draw_player(const FwSurface *s, int x, int y){
    fw_fill_rect(s, x + 2, y, 1, 2, WHITE);     /* the wand's tip */
    fw_hline(s, x + 1, y + 2, 3, PLAYER);
    fw_hline(s, x, y + 3, PLAYER_W, PLAYER);
}

void fw_centipede_draw(const FwCentipede *g, const FwSurface *s){
    char text[24];
    FwRgb cap = CAPS[(g->level - 1) % (int)(sizeof CAPS / sizeof CAPS[0])];
    fw_clear(s);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, WHITE, 1);
    for (int i = 0; i < g->lives && i < 6; ++i) draw_player(s, 52 + i * 8, 1);
    snprintf(text, sizeof text, "LV %d", g->level);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);
    fw_hline(s, 0, TOP - 1, g->width, BORDER);
    for (int x = 0; x < g->width; x += 4)        /* the player's zone line */
        fw_fill_rect(s, x, TOP + FW_CENTIPEDE_PLAYER_ROW * CELL - 1, 2, 1, BORDER);

    for (int r = 0; r < FW_CENTIPEDE_ROWS; ++r)
        for (int c = 0; c < FW_CENTIPEDE_COLS; ++c) {
            int nibble = fw_centipede_mushroom(g, c, r);
            if (nibble & 7) draw_mushroom(s, c, r, nibble, cap);
        }
    for (int i = FW_CENTIPEDE_MAX_SEGMENTS - 1; i >= 0; --i)
        if (g->seg[i].alive && !g->seg[i].delay) draw_segment(s, &g->seg[i]);

    if (g->spider.alive) {
        int x = g->spider.x / Q, y = g->spider.y / Q;
        fw_fill_rect(s, x + 2, y + 1, 3, 3, SPIDER);
        fw_fill_rect(s, x, y, 1, 1, SPIDER);    /* legs */
        fw_fill_rect(s, x + 6, y, 1, 1, SPIDER);
        fw_fill_rect(s, x, y + 4, 1, 1, SPIDER);
        fw_fill_rect(s, x + 6, y + 4, 1, 1, SPIDER);
        fw_fill_rect(s, x + 1, y + 2, 1, 1, WHITE);
        fw_fill_rect(s, x + 5, y + 2, 1, 1, WHITE);
    }
    if (g->flea.alive) {
        int x = g->flea.x / Q, y = g->flea.y / Q;
        fw_fill_rect(s, x + 1, y, 1, 5, FLEA);
        fw_fill_rect(s, x, y + 1, 3, 2, FLEA);
    }
    if (g->scorpion.alive) {
        int x = g->scorpion.x / Q, y = g->scorpion.y / Q;
        int tail = g->scorpion.vx > 0 ? x : x + 7;
        fw_hline(s, x + 1, y + 2, 6, SCORPION);
        fw_fill_rect(s, tail, y, 1, 2, SCORPION);       /* curled tail */
        fw_fill_rect(s, g->scorpion.vx > 0 ? x + 7 : x, y + 1, 1, 1, SCORPION);
    }
    for (int i = 0; i < FW_CENTIPEDE_BULLETS; ++i)
        if (g->bullet[i].alive)
            fw_vline(s, g->bullet[i].x, g->bullet[i].y / Q, 3, BULLET);
    if (g->phase != FW_GAME_OVER) draw_player(s, g->player_x / Q, g->player_y / Q);

    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_OVER ? "GAME OVER" : "CENTIPEDE";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
