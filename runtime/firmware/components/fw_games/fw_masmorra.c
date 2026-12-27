/* Principe das Masmorras: a small original platformer for the panel --
 * run, jump, grab ledges and climb, mind the spikes and the fall, fence
 * with the guards, reach the door before the time runs out.
 *
 * Name, rooms and silhouette art are this project's own; only the genre
 * mechanics (grid rooms, ledge grabs, spike pits, sword guards, a timed
 * escape) follow the classic template. No third-party names, sprites or
 * level layouts are used.
 *
 * Four rooms of 16x7 tiles (8 px) under an 8 px HUD strip fill the 128x64
 * panel exactly. Positions are 1/256 px and the game advances in fixed
 * 20 ms ticks, so a seed and an input sequence replay the same game.
 * Nothing allocates, per frame or otherwise: the whole state is the
 * FwMasmorra struct and the rooms are string constants in flash. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define PW 5                    /* player box, px */
#define PH 12
#define GW 6                    /* guard box, px */
#define GH 13
#define RUN (Q + Q / 8)         /* 1.125 px/tick */
#define AIR_RUN Q               /* steering in the air */
#define GRAV 36                 /* 0.14 px/tick^2 */
#define JUMP_V (-2 * Q - 77)    /* -2.3 px/tick: ~19 px up, ~33 ticks aloft;
                                 * a ledge 3 tiles up needs a grab + climb */
#define FALL_MAX (3 * Q + 154)  /* 3.6 px/tick */
#define FALL_HURT (3 * Q + 51)  /* landing faster than 3.2 px/tick hurts */
#define READY_WAIT 50           /* 1 s */

static const FwRgb BG = {8, 10, 22}, ARCH = {22, 28, 48};
static const FwRgb BRICK = {64, 76, 108}, BRICK_TOP = {128, 148, 188}, MORTAR = {40, 48, 74};
static const FwRgb SPIKE = {200, 205, 215}, DOOR = {255, 176, 32}, DOOR_DARK = {120, 76, 10};
static const FwRgb HERO = {242, 232, 204}, SASH = {220, 60, 60}, STEEL = {225, 235, 245};
static const FwRgb GUARD = {178, 44, 44}, HELM = {150, 158, 170};
static const FwRgb HUD = {150, 150, 150}, HEART = {255, 70, 70}, BANNER = {255, 200, 0};

/* The dungeon: '#' solid, '^' spikes, 'D' the door (locked while the
 * room's guard lives), 'P' start, 'G' guard, '.' empty. Rooms join
 * sideways: run off one edge and you enter the next room at the same
 * height. Room 2 can be crossed low (spikes + guard) or high (ledges). */
static const char *const ROOMS[FW_MASMORRA_ROOMS][FW_MASMORRA_ROWS] = {
    {   /* 1: learn to run, jump the spikes, grab the ledge */
        "................",
        "................",
        "................",
        ".........#####..",
        ".P..............",
        "......^^........",
        "################",
    },
    {   /* 2: a pit to jump (or the ledge over it), first guard */
        "................",
        "................",
        "................",
        ".....####.......",
        "............G...",
        "..............^^",
        "####....########",
    },
    {   /* 3: low road with spikes and a guard, high road by ledges */
        "................",
        "................",
        "......##########",
        "....##..........",
        "................",
        ".........^^..G..",
        "################",
    },
    {   /* 4: the door, and its guard */
        "................",
        "................",
        "................",
        "................",
        "........G.......",
        "....^^........D.",
        "################",
    },
};

char fw_masmorra_tile(int room, int col, int row){
    char c;
    if (room < 0 || room >= FW_MASMORRA_ROOMS) return '.';
    if (col < 0 || col >= FW_MASMORRA_COLS || row < 0 || row >= FW_MASMORRA_ROWS) return '.';
    c = ROOMS[room][row][col];
    return c == 'P' || c == 'G' ? '.' : c;
}

static bool solid(int room, int col, int row){ return fw_masmorra_tile(room, col, row) == '#'; }

/* Does the box (px) overlap a solid tile? */
static bool box_solid(int room, int x, int y, int w, int h){
    int c0 = x / FW_MASMORRA_TILE, c1 = (x + w - 1) / FW_MASMORRA_TILE;
    int r0 = (y - FW_MASMORRA_TOP) / FW_MASMORRA_TILE, r1 = (y + h - 1 - FW_MASMORRA_TOP) / FW_MASMORRA_TILE;
    if (x < 0) c0 = -1;
    if (y < FW_MASMORRA_TOP) r0 = -1;
    for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c)
            if (solid(room, c, r)) return true;
    return false;
}

static void place_guard(FwMasmorra *g, int room){
    for (int r = 0; r < FW_MASMORRA_ROWS; ++r)
        for (int c = 0; c < FW_MASMORRA_COLS; ++c)
            if (ROOMS[room][r][c] == 'G') {
                int floor_row = r;
                while (floor_row + 1 < FW_MASMORRA_ROWS && !solid(room, c, floor_row + 1)) ++floor_row;
                g->guard[room].x = (c * FW_MASMORRA_TILE + 1) * Q;
                g->guard[room].y = (FW_MASMORRA_TOP + (floor_row + 1) * FW_MASMORRA_TILE - GH) * Q;
                g->guard[room].facing = -1;
                g->guard[room].hp = FW_MASMORRA_GUARD_HP;
                g->guard[room].alive = true;
                return;
            }
}

void fw_masmorra_init(FwMasmorra *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: one seed, same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
    g->hp = FW_MASMORRA_HP;
    g->facing = 1;
    g->time_left = FW_MASMORRA_TIME_S * 1000 / FW_GAME_TICK_MS;
    for (int r = 0; r < FW_MASMORRA_ROWS; ++r)
        for (int c = 0; c < FW_MASMORRA_COLS; ++c)
            if (ROOMS[0][r][c] == 'P') {
                g->x = (c * FW_MASMORRA_TILE + 1) * Q;
                g->y = (FW_MASMORRA_TOP + (r + 1) * FW_MASMORRA_TILE - PH) * Q;
            }
    for (int i = 0; i < FW_MASMORRA_ROOMS; ++i) place_guard(g, i);
}

static void hurt(FwMasmorra *g, int dmg, int32_t knock_vx){
    if (g->iframes > 0 || g->phase != FW_GAME_PLAYING) return;
    g->hp -= dmg;
    g->iframes = 50;                  /* 1 s */
    g->vx = knock_vx;
    g->hanging = false;
    if (g->hp <= 0) {
        g->hp = 0;
        g->phase = FW_GAME_OVER;
        g->won = false;
    }
}

/* Move one axis at a time in <=1 px sub-steps, so nothing tunnels. Returns
 * true when the move was stopped by a solid tile. */
static bool move_x(FwMasmorra *g, int32_t dx){
    while (dx) {
        int32_t step = clamp32(dx, -Q, Q);
        int nx = (g->x + step) / Q;
        if (box_solid(g->room, nx, g->y / Q, PW, PH)) {
            /* snug against the tile face */
            if (step > 0) g->x = ((nx + PW - 1) / FW_MASMORRA_TILE * FW_MASMORRA_TILE - PW) * Q;
            else g->x = ((nx / FW_MASMORRA_TILE + 1) * FW_MASMORRA_TILE) * Q;
            return true;
        }
        g->x += step;
        dx -= step;
    }
    return false;
}

static bool move_y(FwMasmorra *g, int32_t dy){
    while (dy) {
        int32_t step = clamp32(dy, -Q, Q);
        int ny = (g->y + step) / Q;
        if (box_solid(g->room, g->x / Q, ny, PW, PH)) {
            if (step > 0)
                g->y = (FW_MASMORRA_TOP +
                        (ny + PH - 1 - FW_MASMORRA_TOP) / FW_MASMORRA_TILE * FW_MASMORRA_TILE - PH) * Q;
            else
                g->y = (FW_MASMORRA_TOP +
                        ((ny - FW_MASMORRA_TOP) / FW_MASMORRA_TILE + 1) * FW_MASMORRA_TILE) * Q;
            return true;
        }
        g->y += step;
        dy -= step;
    }
    return false;
}

static bool on_ground(const FwMasmorra *g){
    return box_solid(g->room, g->x / Q, g->y / Q + 1, PW, PH);
}

/* Ledge grab: airborne, hands at a solid tile face with empty space above
 * it to climb into. Snaps the hands onto the tile's top edge. */
static bool try_grab(FwMasmorra *g, uint8_t held){
    int px = g->x / Q, py = g->y / Q;
    int front = g->facing > 0 ? px + PW : px - 1;
    int col = front / FW_MASMORRA_TILE;
    if (g->grounded || g->vy < -Q / 2) return false;         /* not while rising fast */
    if (!(held & (g->facing > 0 ? FW_HELD_RIGHT : FW_HELD_LEFT))) return false;
    if (box_solid(g->room, px, py, PW, PH)) return false;
    /* a ledge whose top edge is within hand reach of the upper body, with
     * empty space above it to climb into */
    for (int r = 0; r < FW_MASMORRA_ROWS; ++r) {
        int top = FW_MASMORRA_TOP + r * FW_MASMORRA_TILE;
        if (top - py < 1 || top - py > 7) continue;
        if (!solid(g->room, col, r) || solid(g->room, col, r - 1)) continue;
        g->y = (top - 3) * Q;
        g->x = (g->facing > 0 ? col * FW_MASMORRA_TILE - PW
                               : (col + 1) * FW_MASMORRA_TILE) * Q;
        g->vx = g->vy = 0;
        g->hanging = true;
        return true;
    }
    return false;
}

static void guard_tick(FwMasmorra *g, uint8_t held){
    /* state: 0 idle, 1 advance, 2 windup, 3 recover, 4 stagger */
    struct FwMasmorraGuard *gd = &g->guard[g->room];
    int dx, adx;
    if (!gd->alive) return;
    dx = (g->x - gd->x) / Q;
    adx = dx < 0 ? -dx : dx;
    if (gd->timer > 0) --gd->timer;
    switch (gd->state) {
    case 4:                                   /* stagger after a hit */
        if (!gd->timer) gd->state = 1;
        return;
    case 2:                                   /* windup, then strike */
        if (gd->timer) return;
        if (adx <= 14 && abs32(g->y - gd->y) <= 10 * Q) {
            bool blocked = (held & FW_HELD_BLOCK) && g->grounded &&
                           ((dx < 0) == (g->facing > 0));
            if (blocked) g->vx = (dx > 0 ? 1 : -1) * (Q + Q / 2);
            else hurt(g, 1, (dx > 0 ? 1 : -1) * 2 * Q);
        }
        gd->state = 3;
        gd->timer = 30;
        return;
    case 3:                                   /* recover */
        if (!gd->timer) gd->state = 1;
        return;
    default:                                  /* idle / advance */
        if (adx > 44 || abs32(g->y - gd->y) > 12 * Q) { gd->state = 0; return; }
        gd->state = 1;
        gd->facing = dx > 0 ? 1 : -1;
        if (adx <= 12) {
            gd->state = 2;
            gd->timer = 16;                   /* 320 ms to raise the sword: block now */
        } else {
            int32_t nx = gd->x + gd->facing * (Q * 45 / 100);
            if (!box_solid(g->room, nx / Q, gd->y / Q, GW, GH) &&
                box_solid(g->room, nx / Q, gd->y / Q + 1, GW, GH))
                gd->x = nx;                   /* never walks off its floor */
        }
        return;
    }
}

static void player_attack(FwMasmorra *g){
    struct FwMasmorraGuard *gd = &g->guard[g->room];
    int dx;
    g->swing = 8;
    g->attack_cd = 20;
    if (!gd->alive) return;
    dx = (gd->x - g->x) / Q;
    if ((dx > 0) != (g->facing > 0) || (dx < 0 ? -dx : dx) > 13) return;
    if (abs32(g->y - gd->y) > 10 * Q) return;
    /* a guard that is not winding up sometimes parries */
    if (gd->state != 2 && game_rand(&g->rng) % 100 < 35) {
        gd->state = 3;
        gd->timer = 12;
        return;
    }
    if (--gd->hp <= 0) {
        gd->hp = 0;
        gd->alive = false;
    } else {
        gd->state = 4;
        gd->timer = 20;
        gd->x += g->facing * 2 * Q;           /* knocked back a step */
        if (box_solid(g->room, gd->x / Q, gd->y / Q, GW, GH))
            gd->x -= g->facing * 2 * Q;
    }
}

void fw_masmorra_tick(FwMasmorra *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    uint8_t held = p->held & FW_HELD_ALL;
    uint8_t pressed = held & (uint8_t)~g->prev_held;
    ++g->ticks;
    if (g->phase == FW_GAME_READY) {
        if (held || p->action || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        g->prev_held = held;
        return;
    }
    if (g->phase == FW_GAME_OVER) {
        if (p->action || (pressed & FW_HELD_ATTACK)) {
            uint32_t rng = g->rng;
            fw_masmorra_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;       /* straight back in */
        }
        g->prev_held = held;
        return;
    }
    if (--g->time_left <= 0) {
        g->time_left = 0;
        g->phase = FW_GAME_OVER;
        g->won = false;
        g->prev_held = held;
        return;
    }
    if (g->iframes > 0) --g->iframes;
    if (g->attack_cd > 0) --g->attack_cd;
    if (g->swing > 0) --g->swing;
    g->grounded = on_ground(g);

    if (g->climb > 0) {                       /* climbing onto the ledge */
        if (--g->climb == 0) {
            g->x += g->facing * (PW + 1) * Q;
            g->y -= 9 * Q;
            g->hanging = false;
            g->grounded = on_ground(g);
        }
        g->prev_held = held;
        guard_tick(g, held);
        return;
    }

    if (g->hanging) {
        if (pressed & FW_HELD_UP) g->climb = 10;
        else if (pressed & FW_HELD_DOWN) { g->hanging = false; g->vy = Q / 2; }
        g->prev_held = held;
        guard_tick(g, held);
        return;
    }

    /* horizontal */
    {
        int dir = ((held & FW_HELD_RIGHT) ? 1 : 0) - ((held & FW_HELD_LEFT) ? 1 : 0);
        bool blocking = (held & FW_HELD_BLOCK) && g->grounded;
        if (dir && !blocking) {
            g->facing = (int8_t)dir;
            g->vx = dir * (g->grounded ? RUN : AIR_RUN);
        } else if (g->grounded) {
            g->vx = 0;
        } /* airborne with no input: keep momentum (knockback decays below) */
        if (g->iframes > 40 && !dir) g->vx = g->vx * 3 / 4;
    }
    if (move_x(g, g->vx) && !try_grab(g, held)) g->vx = 0;

    /* room transitions / outer walls */
    if (g->x + PW * Q < 0) {
        if (g->room > 0) { --g->room; g->x = (g->width - PW - 1) * Q; }
        else g->x = 0;
    } else if (g->x < 0 && g->room == 0) {
        g->x = 0;                             /* the dungeon's outer wall */
    } else if (g->x > g->width * Q) {
        if (g->room < FW_MASMORRA_ROOMS - 1) { ++g->room; g->x = Q; }
        else g->x = (g->width - PW) * Q;
    } else if (g->room == FW_MASMORRA_ROOMS - 1 && g->x + PW * Q > g->width * Q) {
        g->x = (g->width - PW) * Q;
    }

    /* vertical */
    if ((pressed & FW_HELD_UP) && g->grounded) {
        g->vy = JUMP_V;
        g->grounded = false;
    } else if (!g->grounded) {
        g->vy += GRAV;
        if (g->vy > FALL_MAX) g->vy = FALL_MAX;
    } else {
        g->vy = 0;
    }
    {
        int32_t vy_before = g->vy;
        if (move_y(g, g->vy)) {
            if (vy_before > FALL_HURT) hurt(g, 1, 0);
            g->vy = 0;
        }
    }
    g->grounded = on_ground(g);
    if (g->grounded && g->vy >= 0) {          /* rest exactly on the tile top */
        int feet = g->y / Q + PH;
        int snapped = (feet - FW_MASMORRA_TOP + FW_MASMORRA_TILE - 1) /
                      FW_MASMORRA_TILE * FW_MASMORRA_TILE + FW_MASMORRA_TOP;
        if (snapped - feet <= 1) g->y = (snapped - PH) * Q;
    }
    if (!g->grounded && !g->hanging) try_grab(g, held);

    /* fell out of the room (the pit): hurt and back to the room's entry */
    if (g->y > g->height * Q) {
        hurt(g, 1, 0);
        if (g->phase == FW_GAME_PLAYING) {
            g->x = 2 * Q;
            g->y = (FW_MASMORRA_TOP + 4 * FW_MASMORRA_TILE) * Q;
            g->vx = g->vy = 0;
        }
        g->prev_held = held;
        return;
    }

    /* spikes underfoot */
    {
        int col = (g->x / Q + PW / 2) / FW_MASMORRA_TILE;
        int row = (g->y / Q + PH - 1 - FW_MASMORRA_TOP) / FW_MASMORRA_TILE;
        if (fw_masmorra_tile(g->room, col, row) == '^' && g->vy >= 0) {
            hurt(g, 1, -g->facing * Q);
            if (g->phase == FW_GAME_PLAYING) g->vy = JUMP_V / 2;
        }
    }

    /* sword */
    if ((pressed & FW_HELD_ATTACK) && g->grounded && !g->attack_cd &&
        !(held & FW_HELD_BLOCK))
        player_attack(g);

    /* the door: open once its guard is down */
    if (!g->guard[g->room].alive) {
        int col = (g->x / Q + PW / 2) / FW_MASMORRA_TILE;
        int row = (g->y / Q + PH / 2 - FW_MASMORRA_TOP) / FW_MASMORRA_TILE;
        if (fw_masmorra_tile(g->room, col, row) == 'D') {
            g->phase = FW_GAME_OVER;
            g->won = true;
        }
    }

    guard_tick(g, held);
    g->prev_held = held;
}

/* ------------------------------------------------------------------ draw */

static void px(const FwSurface *s, int x, int y, FwRgb c){ fw_fill_rect(s, x, y, 1, 1, c); }

static void draw_figure(const FwSurface *s, int x, int y, int facing, FwRgb body,
                        bool running, uint32_t ticks, int sword, bool blocking, bool hanging){
    /* head, torso with sash, legs; sword: 0 sheathed, 1 raised, 2 swung */
    fw_fill_rect(s, x + 1, y, 3, 3, body);            /* head */
    fw_fill_rect(s, x, y + 3, 5, 5, body);            /* torso + arms */
    fw_fill_rect(s, x, y + 6, 5, 1, SASH);
    if (hanging) {
        fw_fill_rect(s, x + (facing > 0 ? 4 : 0), y - 3, 1, 4, body);   /* arm up to the ledge */
        fw_fill_rect(s, x + 1, y + 8, 1, 4, body);
        fw_fill_rect(s, x + 3, y + 8, 1, 3, body);
    } else if (running) {
        int ph = (int)(ticks / 4) % 2;
        px(s, x + (ph ? 0 : 2), y + 9, body); px(s, x + (ph ? 0 : 2), y + 10, body);
        px(s, x + (ph ? 0 : 2), y + 11, body);
        px(s, x + (ph ? 4 : 2), y + 9, body); px(s, x + (ph ? 4 : 2), y + 10, body);
        px(s, x + (ph ? 4 : 2), y + 11, body);
    } else {
        fw_fill_rect(s, x + 1, y + 8, 1, 4, body);
        fw_fill_rect(s, x + 3, y + 8, 1, 4, body);
    }
    if (sword == 1) {                 /* raised: about to strike / winding up */
        int sx = x + (facing > 0 ? 5 : -1);
        fw_fill_rect(s, sx, y - 3, 1, 6, STEEL);
    } else if (sword == 2) {          /* swung out in front */
        int sx = x + (facing > 0 ? 5 : -6);
        fw_fill_rect(s, sx, y + 4, 6, 1, STEEL);
    } else if (blocking) {            /* blade held up as a guard */
        int sx = x + (facing > 0 ? 5 : -1);
        fw_fill_rect(s, sx, y + 1, 1, 7, STEEL);
    }
}

void fw_masmorra_draw(const FwMasmorra *g, const FwSurface *s){
    char text[24];
    int secs = (g->time_left * FW_GAME_TICK_MS + 999) / 1000;
    fw_fill_rect(s, 0, 0, g->width, g->height, BG);
    /* back-wall arches */
    for (int i = 0; i < 4; ++i) {
        int ax = i * 32 + 6;
        fw_fill_rect(s, ax, FW_MASMORRA_TOP + 6, 20, 34, ARCH);
        fw_fill_rect(s, ax + 2, FW_MASMORRA_TOP + 8, 16, 32, BG);
    }
    /* tiles */
    for (int r = 0; r < FW_MASMORRA_ROWS; ++r)
        for (int c = 0; c < FW_MASMORRA_COLS; ++c) {
            char t = fw_masmorra_tile(g->room, c, r);
            int x = c * FW_MASMORRA_TILE, y = FW_MASMORRA_TOP + r * FW_MASMORRA_TILE;
            if (t == '#') {
                fw_fill_rect(s, x, y, 8, 8, BRICK);
                if (!solid(g->room, c, r - 1)) fw_hline(s, x, y, 8, BRICK_TOP);
                fw_hline(s, x, y + 7, 8, MORTAR);
                px(s, x + ((c + r) % 2 ? 2 : 5), y + 3, MORTAR);
            } else if (t == '^') {
                for (int i = 0; i < 4; ++i) {
                    int sx = x + i * 2;
                    px(s, sx, y + 7, SPIKE); px(s, sx + 1, y + 7, SPIKE);
                    px(s, sx, y + 5, SPIKE); px(s, sx + 1, y + 6, SPIKE);
                    px(s, sx, y + 3, HEART);
                }
            } else if (t == 'D') {
                fw_fill_rect(s, x - 1, y - 8, 10, 16, DOOR_DARK);
                fw_fill_rect(s, x, y - 7, 8, 15, g->guard[g->room].alive ? ARCH : DOOR);
                if (g->guard[g->room].alive)
                    for (int i = 0; i < 3; ++i) fw_vline(s, x + 1 + i * 3, y - 7, 15, STEEL);
            }
        }
    /* guard */
    {
        const struct FwMasmorraGuard *gd = &g->guard[g->room];
        if (gd->alive) {
            int gx = gd->x / Q, gy = gd->y / Q;
            int sword = gd->state == 2 ? 1 : gd->state == 3 ? 2 : 0;
            draw_figure(s, gx, gy + 1, gd->facing, GUARD, gd->state == 1, g->ticks,
                        sword, false, false);
            fw_fill_rect(s, gx + 1, gy, 4, 2, HELM);          /* helmet */
            for (int i = 0; i < gd->hp; ++i) px(s, gx + i * 2, gy - 3, HEART);
        }
    }
    /* player (blinks while invulnerable) */
    if (!(g->iframes > 0 && (g->ticks / 3) % 2)) {
        int sword = g->swing > 4 ? 1 : g->swing > 0 ? 2 : 0;
        bool running = g->grounded && (g->vx > Q / 4 || g->vx < -Q / 4);
        draw_figure(s, g->x / Q, g->y / Q, g->facing, HERO, running, g->ticks,
                    sword, false, g->hanging || g->climb > 0);
    }
    /* HUD: hearts, room, time */
    fw_fill_rect(s, 0, 0, g->width, FW_MASMORRA_TOP, BG);
    for (int i = 0; i < g->hp; ++i) fw_fill_rect(s, 1 + i * 5, 2, 4, 4, HEART);
    snprintf(text, sizeof text, "%d/%d", g->room + 1, FW_MASMORRA_ROOMS);
    fw_text_draw(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 0, text, HUD, 1);
    snprintf(text, sizeof text, "%d:%02d", secs / 60, secs % 60);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text,
                 secs <= 30 ? HEART : HUD, 1);
    fw_hline(s, 0, FW_MASMORRA_TOP - 1, g->width, MORTAR);
    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_READY ? "MASMORRAS"
                             : g->won ? "ESCAPASTE!" : "GAME OVER";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
