/* Lode Runner: 32x14 cells of 4 px under an 8 px HUD strip. Run, climb,
 * hang from ropes, dig holes in the brick floors to trap the guards, take
 * every gold bar and climb the escape ladder that then appears at the
 * top. Actors move a cell at a time on fixed ticks (drawn gliding between
 * cells); guards chase by breadth-first search over the same movement
 * rules the player obeys, so they climb ladders, drop off ropes and fall
 * into holes -- where they are stuck a while, can be run over, then climb
 * out; a hole refilling on a guard kills him (he respawns at the top),
 * and on the player costs a life. Levels and sprites are written for this
 * project. No allocation. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define PLAYER_STEP 5                 /* ticks a cell: 100 ms */
#define PLAYER_FALL 2
#define GUARD_FALL 3
#define HOLE_TICKS 300                /* 6 s before a hole refills */
#define TRAP_TICKS 70                 /* a guard stuck in a hole */
#define RESPAWN_TICKS 100
#define DIG_CD 25
#define GOLD_SCORE 100
#define GUARD_SCORE 75
#define LEVEL_SCORE 500

static const uint8_t GUARD_STEP[FW_LODE_LEVELS] = {8, 8, 7, 7, 6};

static const FwRgb BRICK = {176, 92, 44}, BRICK_TOP = {224, 144, 84};
static const FwRgb SOLID = {96, 110, 140}, SOLID_EDGE = {60, 72, 100};
static const FwRgb LADDER = {64, 200, 220}, EXIT = {80, 255, 120}, EXIT_DIM = {44, 60, 52};
static const FwRgb ROPE = {230, 220, 170}, GOLD = {255, 205, 40};
static const FwRgb HUD = {150, 150, 150}, BANNER = {255, 200, 0}, BORDER = {60, 60, 60};
static const FwRgb P_BODY = {60, 230, 110}, P_HEAD = {255, 240, 220};
static const FwRgb G_BODY = {240, 60, 60}, G_HEAD = {255, 205, 170};

/* '#' brick (diggable) '=' solid 'H' ladder '-' rope '$' gold
 * 'P' player 'G' guard 'X' escape ladder '.' empty */
static const char *const LEVELS[FW_LODE_LEVELS][FW_LODE_ROWS] = {
    {  /* level 1 */
        "...........X....................",
        "...........X....................",
        "...........X....................",
        "....$..H...X..........$...H.....",
        "..#####H#######....#######H###..",
        ".......H..................H.....",
        ".......H..G.$..H..---..H..H..$..",
        ".....##########H##...##H########",
        "...............H.......H........",
        "...H....$.....----.....H.$..H...",
        ".##H##########....##########H##.",
        "...H........................H...",
        "..PH..$.............$...G...H...",
        "================================",
    },
    {  /* level 2 */
        ".................X..............",
        "..........H...$..X..............",
        "........==H==========...........",
        "..........H.....................",
        "...H....$.H.----.....H..G$......",
        "###H########....#####H#####.....",
        "...H.................H..........",
        "..$H.....G...H..----.H..H.$.....",
        "....#########H##....####H######.",
        ".............H..........H.......",
        "......$...----....H.....H..$.H..",
        "######H###....####H#####...##H##",
        ".P....H.$.......$.H.G........H$.",
        "================================",
    },
    {  /* level 3 */
        "............................X...",
        "............................X...",
        "............................X...",
        "..H...$...----..$.H....---..X$..",
        "##H#######....####H####...######",
        "..H...............H.............",
        "..H..$.G.H..----..H.H.$.......H.",
        "...######H##....####H####...##H#",
        ".........H..........H.........H.",
        "..$..H..----...H.$..----...H..$.",
        "#####H##....###H####....###H####",
        ".....H.........H...........H....",
        ".$.G.H........PH.........$.HG...",
        "================================",
    },
    {  /* level 4 */
        ".............X..................",
        "............$X......H$..........",
        "...........#########H##.........",
        "....................H...........",
        ".......$....H...----H$..H..G....",
        ".....#######H###....####H######.",
        "............H...........H.......",
        "..$....H.----..G.H....----...H$.",
        "#######H#....====H====....###H##",
        ".......H.........H...........H..",
        "....H..H..$..------...$....H.H..",
        "..##H########......########H##..",
        "...$H.G........P.........G.H$...",
        "================================",
    },
    {  /* level 5 */
        ".............X..................",
        "........H.$..X...----...H..$....",
        "......##H########....===H=====..",
        "........H...............H.......",
        ".....H..---..$.H.....---HG.H.$..",
        "#####H##...####H#####...###H####",
        ".....H.........H...........H....",
        "..$..H..G..H..----.$..H....H....",
        "...########H##....####H######...",
        "...........H..........H.........",
        "..H..$.....--....H....H..$..H...",
        "##H########..####H####..####H###",
        "..H.G...$......P.H..$......GH.$.",
        "================================",
    },
};

char fw_lode_level_tile(int level, int col, int row){
    if (level < 1 || level > FW_LODE_LEVELS || col < 0 || col >= FW_LODE_COLS ||
        row < 0 || row >= FW_LODE_ROWS)
        return '=';
    return LEVELS[level - 1][row][col];
}

static bool is_hole(const FwLode *g, int x, int y){
    for (int i = 0; i < FW_LODE_HOLES; ++i)
        if (g->hole[i].timer > 0 && g->hole[i].x == x && g->hole[i].y == y) return true;
    return false;
}

char fw_lode_tile(const FwLode *g, int col, int row){
    if (col < 0 || col >= FW_LODE_COLS || row < 0 || row >= FW_LODE_ROWS) return '=';
    if (is_hole(g, col, row)) return ' ';
    return (char)g->tile[row][col];
}

static bool solid(char c){ return c == '#' || c == '='; }
static bool ladder_at(const FwLode *g, int x, int y){
    char c = fw_lode_tile(g, x, y);
    return c == 'H' || (c == 'X' && g->gold_left == 0);
}
static bool passable(const FwLode *g, int x, int y){
    return x >= 0 && x < FW_LODE_COLS && y >= 0 && y < FW_LODE_ROWS &&
           !solid(fw_lode_tile(g, x, y));
}

/* Would an actor in this cell stay put rather than fall? A guard in a
 * hole is stuck in it (its bottom holds him); the player falls through a
 * hole unless something solid is under it, but can stand on a trapped
 * guard's head. */
static bool supported_at(const FwLode *g, int x, int y, bool guard){
    char c = fw_lode_tile(g, x, y), below = fw_lode_tile(g, x, y + 1);
    if (c == 'H' || c == '-' || (c == 'X' && g->gold_left == 0)) return true;
    if (guard && c == ' ') return true;
    if (solid(below) || below == 'H' || (below == 'X' && g->gold_left == 0)) return true;
    if (!guard)
        for (int i = 0; i < g->guard_count; ++i)
            if (g->guard[i].alive && g->guard[i].a.x == x && g->guard[i].a.y == y + 1 &&
                fw_lode_tile(g, x, y + 1) == ' ')
                return true;          /* on a trapped guard's head */
    return false;
}

static bool can_move(const FwLode *g, int x, int y, int dx, int dy){
    if (!passable(g, x + dx, y + dy)) return false;
    if (dy < 0) return ladder_at(g, x, y) || ladder_at(g, x, y - 1);
    if (dy > 0) {
        char c = fw_lode_tile(g, x, y);
        return c == 'H' || c == '-' || (c == 'X' && g->gold_left == 0) ||
               ladder_at(g, x, y + 1);
    }
    return true;
}

static void actor_place(FwLodeActor *a, int x, int y){
    a->x = a->px = (int8_t)x;
    a->y = a->py = (int8_t)y;
    a->step = 0;
}
static void actor_move(FwLodeActor *a, int dx, int dy, int interval){
    a->px = a->x;
    a->py = a->y;
    a->x = (int8_t)(a->x + dx);
    a->y = (int8_t)(a->y + dy);
    if (dx) a->facing = (int8_t)dx;
    a->step = 0;
    a->interval = (uint8_t)interval;
}
static void actor_stay(FwLodeActor *a, int interval){
    a->px = a->x;
    a->py = a->y;
    a->step = 0;
    a->interval = (uint8_t)interval;
}

static void load_level(FwLode *g){
    memset(g->hole, 0, sizeof g->hole);
    g->guard_count = 0;
    g->gold_left = g->gold_total = 0;
    g->dig_cd = 0;
    for (int y = 0; y < FW_LODE_ROWS; ++y)
        for (int x = 0; x < FW_LODE_COLS; ++x) {
            char c = LEVELS[g->level - 1][y][x];
            if (c == 'P') {
                actor_place(&g->player, x, y);
                g->player.facing = 1;
                g->player.interval = PLAYER_STEP;
                c = '.';
            } else if (c == 'G') {
                if (g->guard_count < FW_LODE_GUARDS) {
                    struct FwLodeGuard *gd = &g->guard[g->guard_count++];
                    actor_place(&gd->a, x, y);
                    gd->a.facing = -1;
                    gd->a.interval = GUARD_STEP[g->level - 1];
                    gd->alive = true;
                    gd->trap = gd->respawn = 0;
                }
                c = '.';
            } else if (c == '$') {
                ++g->gold_left;
                ++g->gold_total;
            }
            g->tile[y][x] = (uint8_t)c;
        }
    for (int i = g->guard_count; i < FW_LODE_GUARDS; ++i) g->guard[i].alive = false;
}

void fw_lode_init(FwLode *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: same seed, same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->level = 1;
    g->lives = FW_LODE_LIVES;
    load_level(g);
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

static void die(FwLode *g){
    if (--g->lives <= 0) {
        g->lives = 0;
        g->phase = FW_GAME_OVER;
        g->won = false;
        return;
    }
    load_level(g);                    /* same level again, score kept */
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

static void level_done(FwLode *g){
    g->score += LEVEL_SCORE;
    if (g->lives < 9) ++g->lives;
    if (g->level >= FW_LODE_LEVELS) {
        g->phase = FW_GAME_OVER;
        g->won = true;
        return;
    }
    ++g->level;
    load_level(g);
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
}

/* Dig the brick diagonally below: the cell above it must be empty, and
 * the player must be standing on a floor (not hanging or climbing). */
static void dig(FwLode *g, int dir){
    int tx = g->player.x + dir, ty = g->player.y + 1;
    if (g->dig_cd > 0 || !solid(fw_lode_tile(g, g->player.x, g->player.y + 1))) return;
    if (tx < 0 || tx >= FW_LODE_COLS || fw_lode_tile(g, tx, ty) != '#' ||
        fw_lode_tile(g, tx, g->player.y) != '.')
        return;
    for (int i = 0; i < g->guard_count; ++i)
        if (g->guard[i].alive && g->guard[i].a.x == tx && g->guard[i].a.y == g->player.y)
            return;                   /* not under a guard's feet */
    for (int i = 0; i < FW_LODE_HOLES; ++i)
        if (g->hole[i].timer <= 0) {
            g->hole[i].x = (int8_t)tx;
            g->hole[i].y = (int8_t)ty;
            g->hole[i].timer = HOLE_TICKS;
            g->dig_cd = DIG_CD;
            g->player.facing = (int8_t)dir;
            return;
        }
}

/* One player cell move; returns true if he moved. */
static bool player_step(FwLode *g, uint8_t held){
    FwLodeActor *p = &g->player;
    int hx = (held & FW_HELD_RIGHT ? 1 : 0) - (held & FW_HELD_LEFT ? 1 : 0);
    int vy = (held & FW_HELD_DOWN ? 1 : 0) - (held & FW_HELD_UP ? 1 : 0);
    int order[2][2], n = 0;
    if (!supported_at(g, p->x, p->y, false)) {
        if (passable(g, p->x, p->y + 1)) {
            actor_move(p, 0, 1, PLAYER_FALL);
            return true;
        }
        actor_stay(p, PLAYER_FALL);
        return false;
    }
    /* On a ladder up/down wins; elsewhere left/right wins, so holding a
     * direction and tapping another still turns the corner. */
    if (ladder_at(g, p->x, p->y) && vy) {
        order[n][0] = 0; order[n++][1] = vy;
        if (hx) { order[n][0] = hx; order[n++][1] = 0; }
    } else {
        if (hx) { order[n][0] = hx; order[n++][1] = 0; }
        if (vy) { order[n][0] = 0; order[n++][1] = vy; }
    }
    for (int i = 0; i < n; ++i)
        if (can_move(g, p->x, p->y, order[i][0], order[i][1])) {
            actor_move(p, order[i][0], order[i][1], PLAYER_STEP);
            return true;
        }
    if (hx) p->facing = (int8_t)hx;
    actor_stay(p, PLAYER_STEP);
    return false;
}

/* Breadth-first first step from a guard to the player, over the guard's
 * own movement rules (falling, ladders, ropes, holes). False: no path. */
static bool guard_path(FwLode *g, const struct FwLodeGuard *gd, int *dx, int *dy){
    static const int8_t DIRS[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    int start = gd->a.y * FW_LODE_COLS + gd->a.x;
    int target = g->player.y * FW_LODE_COLS + g->player.x;
    int head = 0, tail = 0, order[4], no = 0;
    if (start == target) return false;
    memset(g->bfs_came, -2, sizeof g->bfs_came);
    g->bfs_came[start] = -1;
    g->bfs_queue[tail++] = (uint16_t)start;
    /* try the way towards the player first, so ties break usefully */
    order[no++] = g->player.x < gd->a.x ? 0 : 1;
    order[no++] = g->player.x < gd->a.x ? 1 : 0;
    order[no++] = g->player.y < gd->a.y ? 2 : 3;
    order[no++] = g->player.y < gd->a.y ? 3 : 2;
    while (head < tail) {
        int cur = g->bfs_queue[head++];
        int x = cur % FW_LODE_COLS, y = cur / FW_LODE_COLS;
        bool hole = fw_lode_tile(g, x, y) == ' ';
        bool sup = supported_at(g, x, y, true) || (cur == start && gd->trap < 0);
        for (int i = 0; i < 4; ++i) {
            int d = order[i], nx = x + DIRS[d][0], ny = y + DIRS[d][1], ni;
            if (hole) { if (d != 2) continue; }              /* climb out only */
            else if (!sup) { if (d != 3) continue; }         /* falling */
            else if (!can_move(g, x, y, DIRS[d][0], DIRS[d][1])) continue;
            if (!passable(g, nx, ny)) continue;
            ni = ny * FW_LODE_COLS + nx;
            if (g->bfs_came[ni] != -2) continue;
            g->bfs_came[ni] = (int8_t)d;
            if (ni == target) {
                while (ni != start) {
                    int pd = g->bfs_came[ni];
                    int prev = ni - DIRS[pd][1] * FW_LODE_COLS - DIRS[pd][0];
                    if (prev == start) {
                        *dx = DIRS[pd][0];
                        *dy = DIRS[pd][1];
                        return true;
                    }
                    ni = prev;
                }
                return false;
            }
            g->bfs_queue[tail++] = (uint16_t)ni;
        }
    }
    return false;
}

static bool guard_at(const FwLode *g, int x, int y, const struct FwLodeGuard *skip){
    for (int i = 0; i < g->guard_count; ++i)
        if (&g->guard[i] != skip && g->guard[i].alive &&
            g->guard[i].a.x == x && g->guard[i].a.y == y)
            return true;
    return false;
}

/* One guard cell move. */
static void guard_step(FwLode *g, struct FwLodeGuard *gd){
    int interval = GUARD_STEP[g->level - 1], dx = 0, dy = 0;
    if (fw_lode_tile(g, gd->a.x, gd->a.y) == ' ') {
        /* stuck in a hole: climb out sideways onto the floor if he can */
        int toward = g->player.x < gd->a.x ? -1 : 1;
        for (int i = 0; i < 2; ++i) {
            int sx = i ? -toward : toward;
            if (passable(g, gd->a.x + sx, gd->a.y - 1) &&
                solid(fw_lode_tile(g, gd->a.x + sx, gd->a.y)) &&
                !(g->player.x == gd->a.x + sx && g->player.y == gd->a.y - 1) &&
                !guard_at(g, gd->a.x + sx, gd->a.y - 1, gd)) {
                actor_move(&gd->a, sx, -1, interval);
                gd->trap = 0;
                return;
            }
        }
        if (passable(g, gd->a.x, gd->a.y - 1) &&
            !(g->player.x == gd->a.x && g->player.y == gd->a.y - 1) &&
            !guard_at(g, gd->a.x, gd->a.y - 1, gd)) {
            actor_move(&gd->a, 0, -1, interval);
            gd->trap = -interval;     /* grace: do not fall straight back in */
            return;
        }
        actor_stay(&gd->a, interval); /* the player is standing on his head */
        return;
    }
    if (!supported_at(g, gd->a.x, gd->a.y, true) && gd->trap >= 0) {
        if (passable(g, gd->a.x, gd->a.y + 1))
            actor_move(&gd->a, 0, 1, GUARD_FALL);
        else
            actor_stay(&gd->a, GUARD_FALL);
        return;
    }
    /* Chasing straight at the player on his own level, a guard does not
     * look down: he walks the floor towards him and steps over a dug
     * hole, falling in, instead of pathfinding round it. That is what
     * the digging is for. (Across a gap he does use the pathfinder.) */
    if (g->player.x != gd->a.x) {
        int toward = g->player.x < gd->a.x ? -1 : 1;
        int tx = gd->a.x + toward;
        bool over_hole = passable(g, tx, gd->a.y) &&
                         fw_lode_tile(g, tx, gd->a.y + 1) == ' ';
        if ((g->player.y == gd->a.y && passable(g, tx, gd->a.y) &&
             (supported_at(g, tx, gd->a.y, true) || over_hole)) ||
            (g->player.y > gd->a.y && over_hole)) {
            actor_move(&gd->a, toward, 0, interval);
            return;
        }
    }
    if (!guard_path(g, gd, &dx, &dy)) {
        /* no path (the player is somewhere he cannot reach): wander */
        static const int8_t DIRS[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        int start = (int)(game_rand(&g->rng) % 4), found = 0;
        for (int i = 0; i < 4 && !found; ++i) {
            int d = (start + i) % 4;
            if (can_move(g, gd->a.x, gd->a.y, DIRS[d][0], DIRS[d][1])) {
                dx = DIRS[d][0];
                dy = DIRS[d][1];
                found = 1;
            }
        }
        if (!found) {
            actor_stay(&gd->a, interval);
            return;
        }
    }
    actor_move(&gd->a, dx, dy, interval);
}

static void guard_respawn(FwLode *g, struct FwLodeGuard *gd){
    for (int tries = 0; tries < FW_LODE_COLS; ++tries) {
        int x = (int)(game_rand(&g->rng) % FW_LODE_COLS);
        if (fw_lode_tile(g, x, 0) == '.' && !(g->player.x == x && g->player.y == 0) &&
            !guard_at(g, x, 0, gd)) {
            actor_place(&gd->a, x, 0);
            gd->a.interval = GUARD_STEP[g->level - 1];
            gd->alive = true;
            gd->trap = 0;
            return;
        }
    }
    gd->respawn = 10;                 /* try again shortly */
}

void fw_lode_tick(FwLode *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    uint8_t held = (uint8_t)(p->held & FW_HELD_ALL);
    ++g->ticks;
    switch (g->phase) {
    case FW_GAME_READY:
        if (p->action || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        g->prev_held = held;
        return;
    case FW_GAME_OVER:
        if (p->action) {
            uint32_t rng = g->rng;
            fw_lode_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;          /* straight back in */
        }
        g->prev_held = held;
        return;
    case FW_GAME_PLAYING:
        break;
    }
    if (g->dig_cd > 0) --g->dig_cd;
    /* holes refill; on the player that is a life, on a guard his death */
    for (int i = 0; i < FW_LODE_HOLES; ++i) {
        if (g->hole[i].timer <= 0 || --g->hole[i].timer > 0) continue;
        if (g->player.x == g->hole[i].x && g->player.y == g->hole[i].y) {
            die(g);
            g->prev_held = held;
            return;
        }
        for (int j = 0; j < g->guard_count; ++j)
            if (g->guard[j].alive && g->guard[j].a.x == g->hole[i].x &&
                g->guard[j].a.y == g->hole[i].y) {
                g->guard[j].alive = false;
                g->guard[j].trap = 0;
                g->guard[j].respawn = RESPAWN_TICKS;
                g->score += GUARD_SCORE;
            }
    }
    if ((held & FW_HELD_ATTACK) && !(g->prev_held & FW_HELD_ATTACK)) dig(g, -1);
    else if ((held & FW_HELD_BLOCK) && !(g->prev_held & FW_HELD_BLOCK)) dig(g, 1);
    g->prev_held = held;
    /* the player */
    {
        int interval = supported_at(g, g->player.x, g->player.y, false) ?
                       PLAYER_STEP : PLAYER_FALL;
        bool moved = false;
        if (++g->player.step >= interval) moved = player_step(g, held);
        if (moved) {
            if (fw_lode_tile(g, g->player.x, g->player.y) == '$') {
                g->tile[g->player.y][g->player.x] = '.';
                --g->gold_left;
                g->score += GOLD_SCORE;
            }
            if (g->gold_left == 0 && g->player.y == 0 &&
                fw_lode_tile(g, g->player.x, 0) == 'X') {
                level_done(g);
                return;
            }
            for (int i = 0; i < g->guard_count; ++i)
                if (g->guard[i].alive && g->guard[i].a.x == g->player.x &&
                    g->guard[i].a.y == g->player.y) {
                    die(g);
                    return;
                }
        }
        /* the guards */
        for (int i = 0; i < g->guard_count; ++i) {
            struct FwLodeGuard *gd = &g->guard[i];
            int interval_g;
            if (!gd->alive) {
                if (--gd->respawn <= 0) guard_respawn(g, gd);
                continue;
            }
            if (gd->trap < 0) ++gd->trap;          /* climb-out grace */
            if (fw_lode_tile(g, gd->a.x, gd->a.y) == ' ') {
                if (++gd->trap < TRAP_TICKS) {
                    if (++gd->a.step >= GUARD_STEP[g->level - 1])
                        actor_stay(&gd->a, GUARD_STEP[g->level - 1]);
                    continue;
                }
            } else if (gd->trap > 0) {
                gd->trap = 0;
            }
            interval_g = supported_at(g, gd->a.x, gd->a.y, true) || gd->trap < 0 ?
                         GUARD_STEP[g->level - 1] : GUARD_FALL;
            if (++gd->a.step < interval_g) continue;
            guard_step(g, gd);
            if ((gd->a.x == g->player.x && gd->a.y == g->player.y) ||
                (moved && gd->a.px == g->player.x && gd->a.py == g->player.y &&
                 gd->a.x == g->player.px && gd->a.y == g->player.py)) {
                die(g);
                return;
            }
        }
    }
}

/* ------------------------------------------------------------ drawing */

static void draw_tile(const FwLode *g, const FwSurface *s, int x, int y){
    int px = x * FW_LODE_CELL, py = FW_LODE_TOP + y * FW_LODE_CELL;
    char c = fw_lode_tile(g, x, y);
    switch (c) {
    case '#':
        fw_fill_rect(s, px, py + 1, 4, 3, BRICK);
        fw_hline(s, px, py, 4, BRICK_TOP);
        fw_fill_rect(s, px + (y & 1 ? 1 : 3), py + 1, 1, 3, BRICK_TOP);
        break;
    case '=':
        fw_fill_rect(s, px, py, 4, 4, SOLID);
        fw_hline(s, px, py, 4, SOLID_EDGE);
        break;
    case 'H':
        fw_vline(s, px, py, 4, LADDER);
        fw_vline(s, px + 3, py, 4, LADDER);
        fw_hline(s, px, py + 1, 4, LADDER);
        fw_hline(s, px, py + 3, 4, LADDER);
        break;
    case 'X':
        if (g->gold_left == 0) {
            FwRgb col = (g->ticks / 10) & 1 ? EXIT : LADDER;
            fw_vline(s, px, py, 4, col);
            fw_vline(s, px + 3, py, 4, col);
            fw_hline(s, px, py + 1, 4, col);
            fw_hline(s, px, py + 3, 4, col);
        } else {
            fw_fill_rect(s, px + 1, py + 1, 1, 1, EXIT_DIM);   /* a hint */
            fw_fill_rect(s, px + 2, py + 2, 1, 1, EXIT_DIM);
        }
        break;
    case '-':
        fw_hline(s, px, py, 4, ROPE);
        fw_fill_rect(s, px + 1, py + 1, 1, 1, ROPE);
        fw_fill_rect(s, px + 2, py + 1, 1, 1, ROPE);
        break;
    case '$':
        fw_fill_rect(s, px + 1, py + 1, 2, 2, GOLD);
        if ((g->ticks / 15 + (uint32_t)(x + y)) & 1)
            fw_fill_rect(s, px + 1, py, 1, 1, (FwRgb){255, 255, 200});
        break;
    case ' ': {                       /* a dug hole, blinking before refill */
        int timer = 0;
        for (int i = 0; i < FW_LODE_HOLES; ++i)
            if (g->hole[i].timer > 0 && g->hole[i].x == x && g->hole[i].y == y)
                timer = g->hole[i].timer;
        if (timer < 60 && (g->ticks / 5) & 1) {
            fw_fill_rect(s, px, py + 1, 4, 3, BRICK);
            fw_hline(s, px, py, 4, BRICK_TOP);
        } else {
            fw_fill_rect(s, px, py, 1, 4, BRICK);
            fw_fill_rect(s, px + 3, py, 1, 4, BRICK);
        }
        break;
    }
    default:
        break;
    }
}

static void draw_actor(const FwLode *g, const FwSurface *s, const FwLodeActor *a,
                       FwRgb body, FwRgb head){
    int interval = a->interval ? a->interval : PLAYER_STEP;
    int px = a->px * FW_LODE_CELL + (a->x - a->px) * FW_LODE_CELL * a->step / interval;
    int py = FW_LODE_TOP + a->py * FW_LODE_CELL +
             (a->y - a->py) * FW_LODE_CELL * a->step / interval;
    bool moving = a->x != a->px || a->y != a->py;
    int stride = moving && ((g->ticks / 5) & 1);
    if (fw_lode_tile(g, a->x, a->y) == '-') {          /* hanging from a rope */
        fw_fill_rect(s, px, py, 1, 1, body);
        fw_fill_rect(s, px + 2, py, 1, 1, body);
        fw_fill_rect(s, px + 1, py + 1, 1, 1, head);
        fw_fill_rect(s, px, py + 2, 3, 1, body);
        fw_fill_rect(s, px + (stride ? 0 : 2), py + 3, 1, 1, body);
        fw_fill_rect(s, px + (stride ? 2 : 0), py + 3, 1, 1, body);
        return;
    }
    fw_fill_rect(s, px + 1, py, 1, 1, head);
    fw_fill_rect(s, px + (a->facing > 0 ? 2 : 0), py, 1, 1, body);  /* cap brim */
    fw_fill_rect(s, px, py + 1, 3, 1, body);
    if (moving) {
        fw_fill_rect(s, px + (stride ? 0 : 2), py + 2, 1, 1, body);
        fw_fill_rect(s, px + (stride ? 2 : 0), py + 3, 1, 1, body);
        fw_fill_rect(s, px + 1, py + 2, 1, 1, body);
    } else {
        fw_fill_rect(s, px, py + 2, 1, 2, body);
        fw_fill_rect(s, px + 2, py + 2, 1, 2, body);
    }
}

void fw_lode_draw(const FwLode *g, const FwSurface *s){
    char text[24];
    fw_clear(s);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 0, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "LV%d", g->level);
    fw_text_draw(s, 48, 0, text, HUD, 1);
    snprintf(text, sizeof text, "$%d", g->gold_left);
    fw_text_draw(s, 78, 0, text, g->gold_left ? GOLD : EXIT, 1);
    for (int i = 0; i < g->lives && i < 9; ++i)
        fw_fill_rect(s, 104 + i * 3, 2, 2, 2, G_BODY);        /* lives */
    fw_hline(s, 0, FW_LODE_TOP - 1, g->width, BORDER);
    for (int y = 0; y < FW_LODE_ROWS; ++y)
        for (int x = 0; x < FW_LODE_COLS; ++x) draw_tile(g, s, x, y);
    for (int i = 0; i < g->guard_count; ++i)
        if (g->guard[i].alive) draw_actor(g, s, &g->guard[i].a, G_BODY, G_HEAD);
    draw_actor(g, s, &g->player, P_BODY, P_HEAD);
    if (g->phase != FW_GAME_PLAYING) {
        char banner[16];
        int w;
        if (g->phase == FW_GAME_OVER)
            snprintf(banner, sizeof banner, "%s", g->won ? "YOU WIN!" : "GAME OVER");
        else
            snprintf(banner, sizeof banner, "LEVEL %d", g->level);
        w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
