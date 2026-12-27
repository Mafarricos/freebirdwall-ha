#ifndef FW_GAMES_H
#define FW_GAMES_H
/* Pong, Breakout, Tetris, Snake, Prince of Persia and Bomberman for the panel (OWNED-FIRMWARE-PLAN.md
 * "Extras"). Not in the stock firmware: these are owned additions, played
 * from a phone over Wi-Fi because the board has no buttons.
 *
 * Portable C with no SDK dependency, drawn through FwSurface. Each game is a
 * plain struct advanced by fixed ticks (FW_GAME_TICK_MS); Pong and Breakout
 * keep positions in 1/256 px, Tetris and Snake in whole cells, so a seed and
 * an input sequence always replay the same game. No game allocates. */
#include <stdbool.h>
#include <stdint.h>
#include "fw_text.h"
#ifdef __cplusplus
extern "C" {
#endif

#define FW_GAME_TICK_MS 20      /* 50 ticks per second */
#define FW_GAME_NO_TARGET (-1)

/* A discrete key press, for the cell games: at most one per player per tick
 * (the session queues presses and feeds one a tick, in order). */
typedef enum {
    FW_KEY_NONE = 0,
    FW_KEY_LEFT,
    FW_KEY_RIGHT,
    FW_KEY_UP,
    FW_KEY_DOWN,
    FW_KEY_ROTATE,      /* Tetris: turn the piece (UP does the same) */
    FW_KEY_DROP,        /* Tetris: hard drop */
} FwGameKey;

/* One player's controls, as a phone sends them: hold a direction, or drag
 * to a position (the paddle's centre, in panel pixels along its axis). */
typedef struct {
    bool present;       /* a phone is playing this side (else the computer plays Pong's right side) */
    int8_t dir;         /* -1 up/left, 0 none, +1 down/right */
    int16_t target;     /* FW_GAME_NO_TARGET or a pixel position; overrides dir */
    bool action;        /* serve / start again */
    uint8_t key;        /* FwGameKey pressed for this tick, else FW_KEY_NONE */
    uint8_t held;       /* FW_HELD_* buttons currently down (Prince) */
} FwGamePlayer;

typedef struct {
    FwGamePlayer p[2];
} FwGameInput;

/* Held buttons, for games that need more than a direction (Prince): the
 * phone sends the whole mask whenever a button goes down or up. */
#define FW_HELD_LEFT   1
#define FW_HELD_RIGHT  2
#define FW_HELD_UP     4    /* jump / climb */
#define FW_HELD_DOWN   8    /* drop from a ledge */
#define FW_HELD_ATTACK 16
#define FW_HELD_BLOCK  32
#define FW_HELD_ALL    63

typedef enum {
    FW_GAME_READY,      /* waiting to serve */
    FW_GAME_PLAYING,
    FW_GAME_OVER,
} FwGamePhase;

/* ------------------------------------------------------------ Pong */

#define FW_PONG_WIN 11

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    int32_t ball_x, ball_y, ball_vx, ball_vy;   /* 1/256 px, per tick */
    int32_t paddle_y[2];                        /* top edge, 1/256 px */
    uint8_t score[2];
    uint8_t serve_to;                           /* side the next serve goes to */
    int wait;                                   /* ticks until the automatic serve */
    uint32_t ticks;
    uint8_t winner;
    bool cpu[2];                                /* side played by the computer */
} FwPong;

#define FW_PONG_PADDLE_H 12
#define FW_PONG_PADDLE_W 2
#define FW_GAME_BALL 2
/* Left edge of each paddle. */
int fw_pong_paddle_x(const FwPong *g, int side);

void fw_pong_init(FwPong *g, int width, int height, uint32_t seed);
void fw_pong_tick(FwPong *g, const FwGameInput *in);
void fw_pong_draw(const FwPong *g, const FwSurface *s);

/* ------------------------------------------------------------ Breakout */

#define FW_BREAKOUT_COLS 8
#define FW_BREAKOUT_ROWS 6
#define FW_BREAKOUT_LIVES 3

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    int32_t ball_x, ball_y, ball_vx, ball_vy;   /* 1/256 px, per tick */
    int32_t speed;                              /* ball speed, 1/256 px per tick */
    int32_t paddle_x;                           /* left edge, 1/256 px */
    int paddle_w;
    uint8_t bricks[FW_BREAKOUT_ROWS];           /* bit c = brick in column c */
    int bricks_left;
    int hits;                                   /* paddle hits this ball, for speed-ups */
    bool hit_top_rows, hit_ceiling;
    int32_t base_speed;                         /* speed of a new ball this level */
    uint32_t score;
    int lives, level;
    int wait;
    uint32_t ticks;
} FwBreakout;

void fw_breakout_init(FwBreakout *g, int width, int height, uint32_t seed);
void fw_breakout_tick(FwBreakout *g, const FwGameInput *in);   /* uses p[0] */
void fw_breakout_draw(const FwBreakout *g, const FwSurface *s);

/* Brick geometry: eight columns across the width, one pixel apart. */
int fw_breakout_brick_x(const FwBreakout *g, int col);
int fw_breakout_brick_y(int row);
int fw_breakout_brick_w(const FwBreakout *g);
#define FW_BREAKOUT_BRICK_H 3
#define FW_BREAKOUT_CEILING 8      /* rows above hold the score and lives */
#define FW_BREAKOUT_PADDLE_W 16
#define FW_BREAKOUT_PADDLE_W_SMALL 10

/* ------------------------------------------------------------ Tetris */

/* The classic 10x20 well, drawn rotated 90 degrees in software so it fills
 * the wide panel: logical rows run along the panel's width (pieces fall
 * towards the right edge) and logical columns down its height, at 5 px a
 * cell (100x50 px), with score / lines / level / next piece in the strip
 * left over on the right, drawn upright. Tilt your head left to play. */
#define FW_TETRIS_COLS 10
#define FW_TETRIS_ROWS 20
#define FW_TETRIS_CELL 5
#define FW_TETRIS_PIECES 7

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint8_t cell[FW_TETRIS_ROWS][FW_TETRIS_COLS];   /* 0 empty, else piece + 1 */
    uint8_t piece, next;                            /* 0..6: I O T S Z J L */
    uint8_t bag[FW_TETRIS_PIECES], bag_left;        /* 7-bag randomiser */
    int rot;                                        /* 0..3 */
    int x, y;                                       /* piece origin, in cells; y may be < 0 */
    int fall;                                       /* ticks since the last gravity step */
    int lock;                                       /* ticks grounded before locking */
    int lock_resets;                                /* move/rotate lock-delay resets used */
    uint32_t score;
    int lines, level;
    int wait;                                       /* READY: ticks until it starts */
    uint32_t ticks;
} FwTetris;

void fw_tetris_init(FwTetris *g, int width, int height, uint32_t seed);
void fw_tetris_tick(FwTetris *g, const FwGameInput *in);   /* uses p[0] */
void fw_tetris_draw(const FwTetris *g, const FwSurface *s);
/* Gravity: ticks per row at this level (level 1 is 800 ms a row). */
int fw_tetris_fall_ticks(int level);
/* Cells of a piece in a rotation, relative to its origin: 4 (x, y) pairs.
 * Exposed for tests and the next-piece preview. */
void fw_tetris_cells(int piece, int rot, int8_t out[4][2]);

/* ------------------------------------------------------------ Snake */

/* Horizontal, under an 8 px score strip: 32x14 cells of 4 px fill the
 * panel's width. Walls and the snake's own body end the game. */
#define FW_SNAKE_COLS 32
#define FW_SNAKE_ROWS 14
#define FW_SNAKE_CELL 4
#define FW_SNAKE_MAX (FW_SNAKE_COLS * FW_SNAKE_ROWS)

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint8_t body[FW_SNAKE_MAX][2];      /* head first: (col, row) per segment */
    int length;
    int8_t dir_x, dir_y;                /* heading */
    int8_t turn[3][2];                  /* queued headings, applied one a step */
    int turn_count;
    uint8_t apple[2];
    int step;                           /* ticks since the last move */
    uint32_t score;                     /* 10 an apple */
    int apples;
    int wait;                           /* READY: ticks until it starts */
    uint32_t ticks;
} FwSnake;

void fw_snake_init(FwSnake *g, int width, int height, uint32_t seed);
void fw_snake_tick(FwSnake *g, const FwGameInput *in);     /* uses p[0] */
void fw_snake_draw(const FwSnake *g, const FwSurface *s);
/* Ticks per step after this many apples (180 ms at the start, 80 ms floor). */
int fw_snake_step_ticks(int apples);


/* ------------------------------------------------------------ Masmorra */

/* Prince of Persia for the owner's own wall: a run-jump-climb-and-sword
 * platformer in the classic mould -- rooms in a grid, ledge grabs, spike
 * pits, sword guards, a timed escape through the gate. Sprites and rooms
 * are drawn/written for this project (no original assets); the internal
 * fw_masmorra names and the "masmorra" game id are kept from the
 * prototype. Four rooms of 16x7 tiles of 8 px under an 8 px HUD strip
 * fill the panel. Positions in 1/256 px, fixed ticks, no allocation. */
#define FW_MASMORRA_ROOMS 4
#define FW_MASMORRA_COLS 16
#define FW_MASMORRA_ROWS 7
#define FW_MASMORRA_TILE 8
#define FW_MASMORRA_TOP 8           /* HUD strip, panel px */
#define FW_MASMORRA_HP 5
#define FW_MASMORRA_GUARD_HP 3
#define FW_MASMORRA_TIME_S 180

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    bool won;                       /* OVER: escaped through the door */
    int room;                       /* 0..FW_MASMORRA_ROOMS-1 */
    int32_t x, y;                   /* player top-left, 1/256 px, panel coords */
    int32_t vx, vy;                 /* 1/256 px per tick */
    int8_t facing;                  /* -1 left, +1 right */
    bool grounded, hanging;         /* hanging from a ledge by the hands */
    int hp;
    int iframes;                    /* ticks of post-hit invulnerability */
    int attack_cd, swing;           /* sword cooldown / swing animation */
    int climb;                      /* ticks of climb-up animation left */
    uint8_t prev_held;              /* for jump/climb/drop edges */
    int time_left;                  /* ticks */
    int wait;                       /* READY: ticks until it starts */
    uint32_t ticks;
    /* one guard a room, kept across room changes */
    struct FwMasmorraGuard {
        int32_t x, y;               /* top-left, 1/256 px */
        int8_t facing;
        int hp;
        int state;                  /* 0 idle, 1 advance, 2 windup, 3 recover, 4 stagger */
        int timer;
        bool alive;
    } guard[FW_MASMORRA_ROOMS];
} FwMasmorra;

void fw_masmorra_init(FwMasmorra *g, int width, int height, uint32_t seed);
void fw_masmorra_tick(FwMasmorra *g, const FwGameInput *in);   /* uses p[0].held */
void fw_masmorra_draw(const FwMasmorra *g, const FwSurface *s);
/* Tile at (col,row) of a room: '#'=solid '^'=spikes 'D'=door '.'=empty.
 * Out of range is '.' (rooms connect sideways; the pit falls out below).
 * Exposed for tests. */
char fw_masmorra_tile(int room, int col, int row);

/* ------------------------------------------------------------ Bomberman */

/* A two-player bomb arena in the classic mould, drawn/written for this
 * project (no original assets): a 16x7 grid of 8 px cells under an 8 px
 * HUD strip fills the panel. Solid pillars on the even/even cells,
 * destructible blocks scattered between them (some hide a power-up:
 * longer flames, more bombs, quicker feet), cross-shaped explosions
 * that chain, and rounds scored first to FW_BOMBER_WIN. A side with no
 * phone is played by a simple computer opponent (it hunts blocks and
 * the other player, bombs only with a way out, and runs from flames),
 * so a second phone takes P2 over mid-round, exactly as in Pong, and
 * the computer takes the side back if it leaves. Positions are player
 * centres in 1/256 px; fixed ticks, no allocation. */
#define FW_BOMBER_COLS 16
#define FW_BOMBER_ROWS 7
#define FW_BOMBER_CELL 8
#define FW_BOMBER_TOP 8             /* HUD strip, panel px */
#define FW_BOMBER_WIN 3             /* rounds to win the match */
#define FW_BOMBER_MAX_BOMBS 8       /* bomb slots: 4 a player at most */
#define FW_BOMBER_FUSE 100          /* ticks a bomb waits (2 s) */
#define FW_BOMBER_FLAME 25          /* ticks an explosion burns */
#define FW_BOMBER_ROUND_S 90

enum { FW_BOMBER_EMPTY = 0, FW_BOMBER_SOLID, FW_BOMBER_BLOCK };
enum { FW_BOMBER_POWER_NONE = 0, FW_BOMBER_POWER_RANGE, FW_BOMBER_POWER_BOMBS,
       FW_BOMBER_POWER_SPEED };

typedef struct {
    int32_t x, y;                   /* centre, 1/256 px, panel coords */
    int8_t face_x, face_y;          /* last direction moved */
    bool alive, cpu, moving;
    uint8_t bombs;                  /* bombs at once, 1..4 */
    uint8_t range;                  /* flame reach in cells, 2..5 */
    uint8_t speed;                  /* speed level, 0..3 */
    uint8_t prev_held;              /* for the bomb-button edge */
    uint8_t ai_held;                /* the computer's current buttons */
    int ai_timer;                   /* ticks until it thinks again */
    int ai_cool;                    /* ticks before it may bomb again */
} FwBomberPlayer;

typedef struct {
    bool active;
    uint8_t col, row, owner, range;
    uint8_t pass;                   /* bit per player who may still walk off it */
    int fuse;                       /* ticks left */
} FwBomberBomb;

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint8_t score[2];               /* rounds won */
    int round;                      /* 1-based */
    int wait;                       /* READY / round-end pause, ticks */
    int time_left;                  /* ticks in this round */
    bool round_over;                /* somebody is down; bombs still burn */
    int banner;                     /* 0 none, 1/2 scorer, 3 draw (READY) */
    uint8_t winner;                 /* OVER: who took the match */
    uint8_t cell[FW_BOMBER_COLS * FW_BOMBER_ROWS];    /* FW_BOMBER_* */
    uint8_t power[FW_BOMBER_COLS * FW_BOMBER_ROWS];   /* FW_BOMBER_POWER_*;
        under a block until it burns, then a pickup on the empty cell */
    uint8_t flame[FW_BOMBER_COLS * FW_BOMBER_ROWS];   /* ticks of fire left */
    FwBomberPlayer player[2];
    FwBomberBomb bomb[FW_BOMBER_MAX_BOMBS];
    uint32_t ticks;
    /* computer-opponent pathfinding scratch, so nothing allocates and
     * the panel task's stack stays small */
    uint8_t bfs_queue[FW_BOMBER_COLS * FW_BOMBER_ROWS];
    int8_t bfs_prev[FW_BOMBER_COLS * FW_BOMBER_ROWS];
    uint8_t bfs_dist[FW_BOMBER_COLS * FW_BOMBER_ROWS];
} FwBomberman;

void fw_bomberman_init(FwBomberman *g, int width, int height, uint32_t seed);
void fw_bomberman_tick(FwBomberman *g, const FwGameInput *in);  /* both players' held */
void fw_bomberman_draw(const FwBomberman *g, const FwSurface *s);
/* Cell at (col,row): '#'=solid 'x'=destructible block '.'=empty (a revealed
 * power-up still reads '.'). Out of range is '#'. Exposed for tests. */
char fw_bomberman_cell(const FwBomberman *g, int col, int row);
/* Player speed in 1/256 px a tick at a speed level. */
int fw_bomberman_speed(int level);

#ifdef __cplusplus
}
#endif
#endif
