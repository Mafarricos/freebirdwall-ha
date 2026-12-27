#ifndef FW_GAMES_H
#define FW_GAMES_H
/* Pong, Breakout, Tetris, Snake, Minesweeper, Boulder Dash and Prince of Persia for the panel (OWNED-FIRMWARE-PLAN.md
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
    FW_KEY_DROP,        /* Tetris: hard drop; Minesweeper: reveal */
    FW_KEY_FLAG,        /* Minesweeper: flag / unflag the cursor cell */
    FW_KEY_RESTART,     /* Minesweeper / Boulder Dash: new game */
    FW_KEY_MODE,        /* Minesweeper: next difficulty */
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


/* ------------------------------------------------------------ Minesweeper */

/* 18x8 cells of 7 px under an 8 px HUD fill the panel (126x56); a number
 * is the 5x7 font glyph inside its cell, so it stays legible on the wall.
 * Mines are placed on the first reveal, never on or next to it, so the
 * first click always opens an area. Reveal a numbered cell whose flags
 * already match its number to chord-reveal the rest. */
#define FW_MINES_COLS 18
#define FW_MINES_ROWS 8
#define FW_MINES_CELL 7
#define FW_MINES_TOP 8
#define FW_MINES_DIFFICULTIES 3

#define FW_MINE_BIT 1
#define FW_MINE_REVEALED 2
#define FW_MINE_FLAGGED 4

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    bool won;                       /* OVER: every safe cell revealed */
    bool placed;                    /* mines placed (on the first reveal) */
    uint8_t cell[FW_MINES_ROWS][FW_MINES_COLS];   /* FW_MINE_* bits */
    uint8_t difficulty;             /* 0 easy, 1 medium, 2 hard */
    int mines;                      /* mines this difficulty */
    int flags, revealed;
    int cursor_x, cursor_y;
    int exploded_x, exploded_y;     /* the mine that ended it, -1 if none */
    uint32_t ticks;                 /* ticks since the first reveal (the clock) */
    uint32_t clock;                 /* every tick, for the cursor blink */
    uint32_t seed;                  /* seed of this board, for restart */
} FwMinesweeper;

void fw_minesweeper_init(FwMinesweeper *g, int width, int height, uint32_t seed);
void fw_minesweeper_tick(FwMinesweeper *g, const FwGameInput *in);  /* uses p[0] */
void fw_minesweeper_draw(const FwMinesweeper *g, const FwSurface *s);
/* Mines for a difficulty (0..2); exposed for tests and the phone page. */
int fw_minesweeper_mines_for(int difficulty);
/* Neighbouring mines of a cell (0 before the mines are placed). */
int fw_minesweeper_adjacent(const FwMinesweeper *g, int x, int y);

/* ------------------------------------------------------------ Boulder Dash */

/* Caves of 24x12 tiles of 8 px, seen through a 16x7 window under an 8 px
 * HUD that follows the miner. Dig dirt, collect the diamond quota, reach
 * the exit; rocks and diamonds fall and roll, a falling one kills, rocks
 * can be pushed sideways, and fireflies / butterflies patrol the walls
 * (a rock dropped on one blows it up). Levels, sprites and layout are
 * written for this project. */
#define FW_BOULDER_COLS 24
#define FW_BOULDER_ROWS 12
#define FW_BOULDER_TILE 8
#define FW_BOULDER_TOP 8
#define FW_BOULDER_VIEW_COLS 16
#define FW_BOULDER_VIEW_ROWS 7
#define FW_BOULDER_LEVELS 3
#define FW_BOULDER_LIVES 3
#define FW_BOULDER_MAX_ENEMIES 6
#define FW_BOULDER_STEP_TICKS 6     /* one cave step every 120 ms */

typedef enum {
    FW_BD_EMPTY = 0,
    FW_BD_DIRT,
    FW_BD_WALL,                     /* brick: solid, rocks rest on it */
    FW_BD_STEEL,                    /* indestructible border */
    FW_BD_ROCK,
    FW_BD_DIAMOND,
    FW_BD_EXIT,
} FwBoulderTile;
#define FW_BD_FALLING 0x80          /* ORed on a rock/diamond in mid-fall */

typedef struct {
    int8_t x, y;
    int8_t dir;                     /* 0 up, 1 right, 2 down, 3 left */
    uint8_t kind;                   /* 0 firefly (left-hand wall), 1 butterfly */
    bool alive;
} FwBoulderEnemy;

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    bool won;                       /* OVER: the last cave cleared */
    uint8_t cell[FW_BOULDER_ROWS][FW_BOULDER_COLS];   /* FwBoulderTile | FW_BD_FALLING */
    FwBoulderEnemy enemy[FW_BOULDER_MAX_ENEMIES];
    int enemies;
    int level;                      /* 0..FW_BOULDER_LEVELS-1 */
    int lives;
    int diamonds, quota;
    uint32_t score;
    int px, py;                     /* miner, in tiles */
    int8_t facing;
    int8_t pending_x, pending_y;    /* latched direction for the next step */
    int step;                       /* ticks since the last cave step */
    int banner;                     /* ticks of level-clear / death banner left */
    int banner_kind;                /* 1 death (retry cave), 2 level clear */
    int time_left;                  /* ticks */
    uint32_t ticks;
} FwBoulder;

void fw_boulder_init(FwBoulder *g, int width, int height, uint32_t seed);
void fw_boulder_tick(FwBoulder *g, const FwGameInput *in);   /* uses p[0].held / key */
void fw_boulder_draw(const FwBoulder *g, const FwSurface *s);
/* Tile char of a level's map ('#' steel 'W' wall '.' dirt ' ' empty 'R'
 * rock 'D' diamond 'E' exit 'P' miner 'F' firefly 'B' butterfly), or 0
 * out of range. Exposed for tests. */
char fw_boulder_map_char(int level, int x, int y);
/* Diamonds needed to open the exit on a level. */
int fw_boulder_quota_for(int level);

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
#ifdef __cplusplus
}
#endif
#endif
