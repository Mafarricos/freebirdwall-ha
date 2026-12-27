/* Prince of Persia for the panel, for the owner's own wall: run, jump,
 * grab ledges and climb, mind the spikes and the fall, fence with the
 * guards, reach the gate before the time runs out.
 *
 * The name and the classic look (turban and baggy trousers, torches,
 * arched stone rooms, lattice gate, life triangles) are deliberate, at
 * the owner's request for his personal device. The sprites and rooms
 * are drawn/written for this project -- no original game assets, code
 * or level layouts are copied.
 *
 * Four rooms of 16x7 tiles (8 px) under an 8 px HUD strip fill the 128x64
 * panel exactly. Positions are 1/256 px and the game advances in fixed
 * 20 ms ticks, so a seed and an input sequence replay the same game.
 * Nothing allocates, per frame or otherwise: the whole state is the
 * FwMasmorra struct and the rooms are string constants in flash. The
 * internal names (fw_masmorra, game id "masmorra", protocol "G m") are
 * kept from the prototype so nothing on the wire changes. */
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

/* Dungeon palette: warm grey stone, torchlight, white cloth, red sash,
 * blue guard uniforms, gold trim. */
static const FwRgb BG = {24, 20, 18}, WALL_LINE = {38, 32, 28};
static const FwRgb ARCH = {30, 26, 24}, ARCH_EDGE = {84, 72, 58}, PILLAR = {96, 86, 72};
static const FwRgb BRICK = {104, 96, 84}, BRICK_TOP = {188, 176, 152};
static const FwRgb BRICK_FACE = {132, 120, 102}, MORTAR = {52, 46, 40};
static const FwRgb SPIKE = {210, 216, 224}, SPIKE_SH = {120, 128, 140};
static const FwRgb DOOR = {255, 176, 64}, DOOR_CORE = {255, 224, 150}, IRON = {58, 58, 66};
static const FwRgb CLOTH = {246, 242, 230}, CLOTH_SH = {196, 188, 168};
static const FwRgb SKIN = {232, 176, 128}, HAIR = {36, 24, 18}, JEWEL = {220, 40, 60};
static const FwRgb SASH = {204, 32, 40}, SLIPPER = {150, 44, 36}, STEEL = {228, 236, 244};
static const FwRgb GUARD = {44, 76, 168}, GUARD_DARK = {30, 48, 110};
static const FwRgb FLAME = {255, 128, 24}, FLAME_CORE = {255, 216, 96}, GLOW = {58, 38, 20};
static const FwRgb HUD_BG = {8, 8, 8}, HUD = {226, 220, 204}, GOLD = {240, 184, 64};
static const FwRgb HEART = {232, 40, 44}, LIFE_EMPTY = {84, 36, 36}, BANNER = {255, 204, 64};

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

/* ------------------------------------------------------------------ draw
 * Sprites drawn for this panel, after the classic look: the prince in a
 * white turban and baggy white trousers with a red sash, guards in blue
 * tunics and turbans, grey stone blocks, torches on the back wall,
 * arched recesses and a lattice gate for the door. No original assets. */

static void px(const FwSurface *s, int x, int y, FwRgb c){ fw_fill_rect(s, x, y, 1, 1, c); }

/* Curved scimitar. sword: 0 sheathed (hilt at the sash), 1 raised,
 * 2 swung out in front; blocking holds the blade up as a guard. */
static void draw_scimitar(const FwSurface *s, int x, int y, int facing,
                          int sword, bool blocking){
    int hx = x + (facing > 0 ? 5 : -1);        /* hand, just past the body */
    if (blocking) {
        fw_fill_rect(s, hx, y + 1, 1, 6, STEEL);
        px(s, hx + facing, y, STEEL);          /* curved tip */
        px(s, hx, y + 7, GOLD);                /* guard */
    } else if (sword == 1) {                   /* raised: about to strike */
        px(s, hx, y + 3, GOLD);
        fw_fill_rect(s, hx, y - 2, 1, 5, STEEL);
        px(s, hx + facing, y - 3, STEEL);
        px(s, hx + 2 * facing, y - 3, STEEL);
    } else if (sword == 2) {                   /* swung, tip curving up */
        px(s, hx, y + 4, GOLD);
        fw_fill_rect(s, facing > 0 ? hx + 1 : hx - 5, y + 4, 5, 1, STEEL);
        px(s, hx + 6 * facing, y + 3, STEEL);
        px(s, hx + 6 * facing, y + 2, STEEL);
    } else {
        px(s, x + (facing > 0 ? 0 : 4), y + 7, GOLD);   /* hilt at the sash */
    }
}

/* The prince, in a 5x12 box drawn a pixel wider each side: white turban
 * with a red jewel and a hanging tail, open vest over a bare chest, red
 * sash, baggy white trousers gathered at the ankle, curled slippers. */
static void draw_prince(const FwSurface *s, int x, int y, int facing,
                        bool running, bool airborne, uint32_t ticks,
                        int sword, bool blocking, bool hanging){
    int back = facing > 0 ? x - 1 : x + 5;     /* trailing side */
    int front = facing > 0 ? x + 5 : x - 1;
    /* turban: wrapped band, knot and jewel at the front, tail behind */
    fw_fill_rect(s, x, y, 5, 2, CLOTH);
    px(s, x, y, CLOTH_SH); px(s, x + 4, y, CLOTH_SH);
    px(s, facing > 0 ? x + 4 : x, y + 1, JEWEL);
    fw_fill_rect(s, back, y + 1, 1, 3, CLOTH);
    /* face */
    fw_fill_rect(s, x + 1, y + 2, 3, 2, SKIN);
    px(s, facing > 0 ? x + 3 : x + 1, y + 2, HAIR);     /* eye */
    px(s, facing > 0 ? x + 1 : x + 3, y + 2, HAIR);     /* hair at the back */
    /* open vest, bare chest, red sash with a knot tail */
    fw_fill_rect(s, x + 1, y + 4, 3, 3, SKIN);
    fw_fill_rect(s, x, y + 4, 1, 3, CLOTH);
    fw_fill_rect(s, x + 4, y + 4, 1, 3, CLOTH);
    fw_fill_rect(s, x, y + 7, 5, 1, SASH);
    px(s, back, y + 8, SASH);
    /* arms */
    if (hanging) {
        fw_fill_rect(s, front, y - 3, 1, 7, SKIN);      /* up to the ledge */
        fw_fill_rect(s, back, y + 4, 1, 3, SKIN);
    } else if (sword || blocking) {
        px(s, front, y + 4, SKIN); px(s, front, y + 5, SKIN);
        fw_fill_rect(s, back, y + 4, 1, 3, SKIN);
    } else if (running) {
        int swing = (int)(ticks / 3) % 2;
        px(s, swing ? front : back, y + 5, SKIN);
        px(s, swing ? back : front, y + 5, SKIN);
        px(s, swing ? back : front, y + 6, SKIN);
    } else {
        fw_fill_rect(s, back, y + 4, 1, 3, SKIN);
        fw_fill_rect(s, front, y + 4, 1, 3, SKIN);
    }
    /* baggy trousers: wide seat, legs gathered at the ankle */
    fw_fill_rect(s, x, y + 8, 5, 2, CLOTH);
    px(s, x, y + 9, CLOTH_SH); px(s, x + 4, y + 9, CLOTH_SH);
    if (hanging) {                             /* legs dangling, knees bent */
        fw_fill_rect(s, x, y + 10, 2, 1, CLOTH);
        fw_fill_rect(s, x + 3, y + 10, 2, 2, CLOTH);
        px(s, x, y + 11, SKIN);
    } else if (airborne) {                     /* split leap */
        fw_fill_rect(s, front - (facing > 0 ? 1 : 0), y + 10, 2, 1, CLOTH);
        px(s, front, y + 11, SLIPPER);
        fw_fill_rect(s, back - (facing > 0 ? 0 : 1), y + 10, 2, 1, CLOTH);
        px(s, back, y + 11, SLIPPER);
    } else if (running) {
        int ph = (int)(ticks / 3) % 4;         /* stride cycle */
        if (ph == 0 || ph == 2) {              /* legs passing */
            fw_fill_rect(s, x + 1, y + 10, 3, 1, CLOTH);
            px(s, x + 1, y + 11, SLIPPER); px(s, x + 3, y + 11, SLIPPER);
        } else {                               /* full stride, alternating */
            int fwd = ph == 1 ? front : back;
            int aft = ph == 1 ? back : front;
            fw_fill_rect(s, fwd - (fwd > x ? 1 : 0), y + 10, 2, 1, CLOTH);
            px(s, fwd, y + 11, SLIPPER);
            fw_fill_rect(s, aft - (aft > x ? 1 : 0), y + 10, 2, 1, CLOTH);
            px(s, aft, y + 11, SLIPPER);
        }
    } else {
        fw_fill_rect(s, x, y + 10, 2, 1, CLOTH);
        fw_fill_rect(s, x + 3, y + 10, 2, 1, CLOTH);
        px(s, x + 1, y + 11, CLOTH_SH); px(s, x + 3, y + 11, CLOTH_SH);
        px(s, x, y + 11, SLIPPER); px(s, x + 4, y + 11, SLIPPER);
    }
    draw_scimitar(s, x, y, facing, sword, blocking);
}

/* A palace guard: blue turban and tunic, dark beard, baggy blue
 * trousers, red sash. Drawn in the same box, a pixel taller. */
static void draw_guard(const FwSurface *s, int x, int y, int facing,
                       bool running, uint32_t ticks, int sword){
    int back = facing > 0 ? x - 1 : x + 5;
    int front = facing > 0 ? x + 5 : x - 1;
    fw_fill_rect(s, x, y, 5, 2, GUARD);                 /* turban */
    px(s, x + 1, y, CLOTH); px(s, x + 3, y, CLOTH);     /* wrap stripes */
    fw_fill_rect(s, back, y + 1, 1, 2, GUARD);
    fw_fill_rect(s, x + 1, y + 2, 3, 2, SKIN);          /* face */
    px(s, facing > 0 ? x + 3 : x + 1, y + 2, HAIR);     /* eye */
    fw_fill_rect(s, x + 1, y + 3, 3, 1, HAIR);          /* beard */
    fw_fill_rect(s, x, y + 4, 5, 3, GUARD);             /* tunic */
    px(s, x + 2, y + 4, GOLD); px(s, x + 2, y + 5, GOLD);
    fw_fill_rect(s, x, y + 7, 5, 1, SASH);
    if (sword) {
        px(s, front, y + 4, SKIN); px(s, front, y + 5, SKIN);
    } else {
        fw_fill_rect(s, front, y + 4, 1, 3, SKIN);
    }
    fw_fill_rect(s, back, y + 4, 1, 3, SKIN);
    fw_fill_rect(s, x, y + 8, 5, 2, GUARD_DARK);        /* baggy trousers */
    if (running) {
        int ph = (int)(ticks / 4) % 2;
        fw_fill_rect(s, ph ? x - 1 : x + 3, y + 10, 2, 1, GUARD_DARK);
        fw_fill_rect(s, ph ? x + 4 : x, y + 10, 2, 1, GUARD_DARK);
        px(s, ph ? x - 1 : x + 4, y + 11, SLIPPER);
        px(s, ph ? x + 5 : x, y + 11, SLIPPER);
    } else {
        fw_fill_rect(s, x, y + 10, 2, 1, GUARD_DARK);
        fw_fill_rect(s, x + 3, y + 10, 2, 1, GUARD_DARK);
        px(s, x, y + 11, SLIPPER); px(s, x + 4, y + 11, SLIPPER);
    }
    draw_scimitar(s, x, y, facing, sword, false);
}

/* Torch on the back wall: iron bracket, animated flame, dim halo. */
static void draw_torch(const FwSurface *s, int x, int y, uint32_t ticks){
    int flick = (int)((ticks / 3 + (uint32_t)x) % 3);
    fw_hline(s, x - 1, y - 5, 3, GLOW);
    fw_hline(s, x - 3, y - 3, 7, GLOW);
    fw_hline(s, x - 3, y - 2, 7, GLOW);
    fw_hline(s, x - 2, y - 1, 5, GLOW);
    px(s, x, y - 3 - (flick == 1), FLAME);              /* flame tip */
    fw_fill_rect(s, x - 1, y - 2, 3, 2, FLAME);
    px(s, x, y - 2, FLAME_CORE); px(s, x, y - 1, FLAME_CORE);
    px(s, x - 1 + flick, y - 3, FLAME);
    fw_fill_rect(s, x - 1, y, 3, 1, IRON);              /* cup */
    fw_vline(s, x, y + 1, 4, IRON);                     /* bracket */
    px(s, x, y + 5, IRON);
}

/* Arched recess in the back wall, with pillars either side. */
static void draw_arch(const FwSurface *s, int x){
    int top = FW_MASMORRA_TOP + 4, bottom = 64;
    fw_fill_rect(s, x, top + 6, 24, bottom - top - 6, ARCH);
    fw_fill_rect(s, x + 2, top + 3, 20, 4, ARCH);       /* stepped arch top */
    fw_fill_rect(s, x + 5, top + 1, 14, 2, ARCH);
    fw_fill_rect(s, x + 8, top, 8, 1, ARCH);
    fw_fill_rect(s, x - 2, top + 6, 2, bottom - top - 6, PILLAR);
    fw_fill_rect(s, x + 24, top + 6, 2, bottom - top - 6, PILLAR);
    fw_fill_rect(s, x - 3, top + 5, 4, 2, PILLAR);      /* capitals */
    fw_fill_rect(s, x + 23, top + 5, 4, 2, PILLAR);
    fw_hline(s, x + 2, top + 3, 20, ARCH_EDGE);
    fw_hline(s, x + 5, top + 1, 14, ARCH_EDGE);
    fw_hline(s, x + 8, top, 8, ARCH_EDGE);
    fw_vline(s, x, top + 6, bottom - top - 6, ARCH_EDGE);
    fw_vline(s, x + 23, top + 6, bottom - top - 6, ARCH_EDGE);
}

/* One stone block: lit top face when exposed, shaded foot, a vertical
 * joint that alternates by course, and the odd speckle. */
static void draw_block(const FwSurface *s, int room, int c, int r){
    int x = c * FW_MASMORRA_TILE, y = FW_MASMORRA_TOP + r * FW_MASMORRA_TILE;
    fw_fill_rect(s, x, y, 8, 8, BRICK);
    if (!solid(room, c, r - 1)) {
        fw_hline(s, x, y, 8, BRICK_TOP);                /* the floor you walk on */
        fw_hline(s, x, y + 1, 8, BRICK_FACE);
    }
    if (!solid(room, c, r + 1)) fw_hline(s, x, y + 7, 8, MORTAR);
    fw_vline(s, x + ((c + r) % 2 ? 7 : 3), y + 2, 5, MORTAR);
    if ((c * 7 + r * 13) % 5 == 0) px(s, x + 1 + (c * 3 + r) % 5, y + 4, MORTAR);
    if ((c * 11 + r * 5) % 7 == 0) px(s, x + 2 + (c + r * 3) % 4, y + 5, BRICK_FACE);
}

/* The door: a lattice gate in an arched stone frame. Locked, the bars
 * are down; once the room's guard falls they rise and warm light
 * spills through. */
static void draw_gate(const FwSurface *s, int x, int y, bool open){
    fw_fill_rect(s, x - 2, y - 9, 12, 17, PILLAR);      /* frame */
    fw_fill_rect(s, x - 1, y - 10, 10, 2, PILLAR);
    fw_fill_rect(s, x + 1, y - 11, 6, 1, PILLAR);       /* arch crown */
    fw_fill_rect(s, x, y - 8, 8, 16, open ? DOOR : ARCH);
    if (open) {
        fw_fill_rect(s, x + 2, y - 6, 4, 14, DOOR_CORE);
        fw_fill_rect(s, x, y - 8, 8, 3, IRON);          /* raised bars */
        for (int i = 0; i < 3; ++i) fw_vline(s, x + 1 + i * 3, y - 8, 3, STEEL);
    } else {
        for (int i = 0; i < 3; ++i) fw_vline(s, x + 1 + i * 3, y - 8, 16, IRON);
        fw_hline(s, x, y - 4, 8, IRON);
        fw_hline(s, x, y + 2, 8, IRON);
        px(s, x + 3, y - 1, GOLD); px(s, x + 4, y - 1, GOLD);   /* lock */
    }
}

/* A life triangle, as on the classic HUD; dim when spent. */
static void draw_life(const FwSurface *s, int x, bool full){
    FwRgb c = full ? HEART : LIFE_EMPTY;
    px(s, x + 2, 1, c);
    fw_hline(s, x + 1, 2, 3, c);
    fw_hline(s, x, 3, 5, c);
    fw_hline(s, x, 4, 5, c);
}

void fw_masmorra_draw(const FwMasmorra *g, const FwSurface *s){
    char text[24];
    int secs = (g->time_left * FW_GAME_TICK_MS + 999) / 1000;
    /* back wall: dark stone courses behind everything */
    fw_fill_rect(s, 0, 0, g->width, g->height, BG);
    for (int y = FW_MASMORRA_TOP + 7; y < g->height; y += 8)
        fw_hline(s, 0, y, g->width, WALL_LINE);
    for (int r = 0; r < FW_MASMORRA_ROWS; ++r)
        for (int c = 0; c < FW_MASMORRA_COLS; ++c)
            if ((c + r) % 2) fw_vline(s, c * 8 + 4, FW_MASMORRA_TOP + r * 8, 7, WALL_LINE);
    draw_arch(s, 10);
    draw_arch(s, 52);
    draw_arch(s, 94);
    /* torches, offset a little from room to room */
    draw_torch(s, 22 + (g->room % 2) * 8, 22, g->ticks);
    draw_torch(s, 106 - (g->room % 2) * 8, 22, g->ticks + 7);
    /* tiles */
    for (int r = 0; r < FW_MASMORRA_ROWS; ++r)
        for (int c = 0; c < FW_MASMORRA_COLS; ++c) {
            char t = fw_masmorra_tile(g->room, c, r);
            int x = c * FW_MASMORRA_TILE, y = FW_MASMORRA_TOP + r * FW_MASMORRA_TILE;
            if (t == '#') {
                draw_block(s, g->room, c, r);
            } else if (t == '^') {
                /* steel spikes rising from holes in the floor */
                fw_fill_rect(s, x, y + 6, 8, 2, ARCH);
                for (int i = 0; i < 3; ++i) {
                    int sx = x + 1 + i * 3;
                    px(s, sx, y + 1, SPIKE);
                    px(s, sx, y + 2, SPIKE);
                    fw_fill_rect(s, sx - 1, y + 3, 2, 1, SPIKE);
                    fw_fill_rect(s, sx - 1, y + 4, 2, 3, SPIKE_SH);
                    px(s, sx, y + 4, SPIKE);
                }
            } else if (t == 'D') {
                draw_gate(s, x, y, !g->guard[g->room].alive);
            }
        }
    /* guard, with his remaining life triangles over his turban */
    {
        const struct FwMasmorraGuard *gd = &g->guard[g->room];
        if (gd->alive) {
            int gx = gd->x / Q, gy = gd->y / Q;
            int sword = gd->state == 2 ? 1 : gd->state == 3 ? 2 : 0;
            draw_guard(s, gx, gy + 1, gd->facing, gd->state == 1, g->ticks, sword);
            for (int i = 0; i < gd->hp; ++i) {
                px(s, gx - 1 + i * 4, gy - 2, HEART);
                fw_hline(s, gx - 2 + i * 4, gy - 1, 3, HEART);
            }
        }
    }
    /* the prince (blinks while invulnerable) */
    if (!(g->iframes > 0 && (g->ticks / 3) % 2)) {
        int sword = g->swing > 4 ? 1 : g->swing > 0 ? 2 : 0;
        bool running = g->grounded && (g->vx > Q / 4 || g->vx < -Q / 4);
        bool blocking = (g->prev_held & FW_HELD_BLOCK) && g->grounded && !sword;
        draw_prince(s, g->x / Q, g->y / Q, g->facing, running,
                    !g->grounded && !g->hanging && g->climb <= 0, g->ticks,
                    sword, blocking, g->hanging || g->climb > 0);
    }
    /* HUD: life triangles, level, hourglass and time */
    fw_fill_rect(s, 0, 0, g->width, FW_MASMORRA_TOP, HUD_BG);
    for (int i = 0; i < FW_MASMORRA_HP; ++i) draw_life(s, 1 + i * 7, i < g->hp);
    snprintf(text, sizeof text, "LEVEL %d", g->room + 1);
    fw_text_draw(s, (g->width - (int)strlen(text) * FW_FONT_ADVANCE) / 2, 0, text, GOLD, 1);
    snprintf(text, sizeof text, "%d:%02d", secs / 60, secs % 60);
    {
        int tx = g->width - (int)strlen(text) * FW_FONT_ADVANCE;
        /* little hourglass before the clock */
        fw_hline(s, tx - 8, 1, 5, GOLD);
        px(s, tx - 7, 2, GOLD); px(s, tx - 5, 2, GOLD);
        px(s, tx - 6, 3, GOLD);
        px(s, tx - 7, 4, GOLD); px(s, tx - 5, 4, GOLD);
        fw_hline(s, tx - 8, 5, 5, GOLD);
        fw_text_draw(s, tx, 0, text, secs <= 30 ? HEART : HUD, 1);
    }
    fw_hline(s, 0, FW_MASMORRA_TOP - 1, g->width, MORTAR);
    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_READY ? "PRINCE OF PERSIA"
                             : g->won ? "ESCAPASTE!" : "GAME OVER";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        int bx = (g->width - w) / 2;
        fw_fill_rect(s, bx - 3, g->height / 2 - 7, w + 5, 13, HUD_BG);
        fw_hline(s, bx - 3, g->height / 2 - 7, w + 5, GOLD);
        fw_hline(s, bx - 3, g->height / 2 + 5, w + 5, GOLD);
        fw_text_draw(s, bx, g->height / 2 - 4, banner, BANNER, 1);
    }
}
