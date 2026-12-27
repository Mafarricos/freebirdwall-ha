#ifndef FW_GAMES_H
#define FW_GAMES_H
/* Pong, Breakout, Tetris, Snake, Prince of Persia, Sokoban and 2048 for the panel (OWNED-FIRMWARE-PLAN.md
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
    FW_KEY_ROTATE,      /* Tetris: turn the piece (UP does the same); Sokoban: next level */
    FW_KEY_DROP,        /* Tetris: hard drop */
    FW_KEY_UNDO,        /* Sokoban: take back the last move */
    FW_KEY_RESTART,     /* Sokoban / 2048: start the level / game again */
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

/* ------------------------------------------------------------ Sokoban */

/* Push every crate onto a target. Six hand-made levels (written for this
 * project), at most 16x8 cells of 7 px under an 8 px HUD strip, centred on
 * the panel. Undo takes back up to FW_SOKOBAN_HISTORY moves (the oldest
 * fall off); restart resets the level; clearing a level moves to the next
 * after a short banner, and clearing the last wins. A crate wedged in a
 * corner off its target is drawn red (undo or restart). No allocation:
 * walls and targets are bit rows, crates a small array. */
#define FW_SOKOBAN_LEVELS 6
#define FW_SOKOBAN_COLS 16
#define FW_SOKOBAN_ROWS 8
#define FW_SOKOBAN_CELL 7
#define FW_SOKOBAN_TOP 8            /* HUD strip, panel px */
#define FW_SOKOBAN_BOXES 8
#define FW_SOKOBAN_HISTORY 256

typedef struct {
    int width, height;
    FwGamePhase phase;              /* READY: level-clear banner; OVER: all levels done */
    int level;                      /* 0..FW_SOKOBAN_LEVELS-1 */
    int cols, rows;                 /* this level's size, in cells */
    uint16_t wall[FW_SOKOBAN_ROWS];     /* bit c = wall at column c */
    uint16_t target[FW_SOKOBAN_ROWS];   /* bit c = target at column c */
    uint8_t box[FW_SOKOBAN_BOXES][2];   /* crate (col, row) */
    int boxes, on_target;
    int px, py;                     /* player cell */
    int8_t facing_x, facing_y;
    int moves, pushes;              /* this level */
    int total_moves, total_pushes;  /* cleared levels, for the win screen */
    uint8_t history[FW_SOKOBAN_HISTORY]; /* move dir 0..3, +4 when it pushed */
    int history_count;
    int wait;                       /* READY: ticks of banner left */
    uint32_t ticks;
} FwSokoban;

void fw_sokoban_init(FwSokoban *g, int width, int height, uint32_t seed);
void fw_sokoban_tick(FwSokoban *g, const FwGameInput *in);  /* uses p[0].key / action */
void fw_sokoban_draw(const FwSokoban *g, const FwSurface *s);
/* Load a level directly (tests; also the next-level and restart path). */
void fw_sokoban_load(FwSokoban *g, int level);
/* Is there a crate / wall / target at this cell? Exposed for tests. */
bool fw_sokoban_box_at(const FwSokoban *g, int col, int row);
bool fw_sokoban_wall_at(const FwSokoban *g, int col, int row);
bool fw_sokoban_target_at(const FwSokoban *g, int col, int row);
/* A crate in a corner off its target can never move again. */
bool fw_sokoban_stuck(const FwSokoban *g);

/* ------------------------------------------------------------ 2048 */

/* Slide the 4x4 grid; equal tiles merge once per move and score their new
 * value; a 2 (90%) or 4 (10%) spawns after every move that changed the
 * board. The board is 64x64 on the left (16 px tiles, the value in a tiny
 * 3x5 font, "32K" past 8192), score / best / biggest tile on the right.
 * Reaching 2048 sets won and play carries on; no slide left is game over.
 * best is the session record: restart keeps it, and the arcade hands it
 * back in when the game is started again. No allocation. */
#define FW_2048_SIZE 4
#define FW_2048_CELL 16

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;              /* PLAYING, or OVER when no slide is left */
    uint8_t cell[FW_2048_SIZE][FW_2048_SIZE]; /* [row][col] exponent: 0 empty, 1 = 2, 11 = 2048 */
    uint32_t score, best;           /* best: session record, kept over restarts */
    int max_exp;                    /* biggest tile this game, as an exponent */
    bool won;                       /* a 2048 tile has been made this game */
    int won_wait;                   /* ticks the 2048! banner stays up */
    int moves;
    uint16_t flash;                 /* bit r*4+c: tile merged or spawned last move */
    int anim;                       /* ticks the flash stays */
    uint32_t ticks;
} Fw2048;

void fw_2048_init(Fw2048 *g, int width, int height, uint32_t seed);
void fw_2048_tick(Fw2048 *g, const FwGameInput *in);        /* uses p[0].key / action */
void fw_2048_draw(const Fw2048 *g, const FwSurface *s);
/* Slide in a direction (-1/0/1 each, one axis): true when the board
 * changed (and a tile spawned). Exposed for tests. */
bool fw_2048_slide(Fw2048 *g, int dx, int dy);
/* Any slide left? Exposed for tests. */
bool fw_2048_can_move(const Fw2048 *g);
#ifdef __cplusplus
}
#endif
#endif
