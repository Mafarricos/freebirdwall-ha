#ifndef FW_GAMES_H
#define FW_GAMES_H
/* Pong, Breakout, Tetris, Snake, Prince of Persia and Pac-Man for the panel (OWNED-FIRMWARE-PLAN.md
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

/* ------------------------------------------------------------ Pac-Man */

/* The classic maze chase, redrawn for the wide panel at the owner's
 * request for his own wall (sprites drawn for this project, no original
 * assets): a 32x14 maze of 4 px cells under an 8 px HUD strip fills the
 * panel, with a side tunnel, a ghost house, 178 dots and four power
 * pellets. Positions are in 1/256 cell; direction changes happen on cell
 * centres, so a seed and an input sequence replay the same game. The
 * four ghosts keep their classic personalities (chaser, ambusher,
 * flanker, shy) with scatter/chase waves, a frightened mode from the
 * power pellets, eyes that find their way home, a bonus fruit, three
 * lives (an extra at 10000) and quicker levels. No allocation. */
#define FW_PACMAN_COLS 32
#define FW_PACMAN_ROWS 14
#define FW_PACMAN_CELL 4
#define FW_PACMAN_TOP 8             /* HUD strip, panel px */
#define FW_PACMAN_GHOSTS 4
#define FW_PACMAN_LIVES 3
#define FW_PACMAN_DOTS 178          /* dots + power pellets a level */
#define FW_PACMAN_EXTRA_LIFE 10000

/* Headings, in the classic tie-break preference order. */
enum { FW_PAC_UP = 0, FW_PAC_LEFT, FW_PAC_DOWN, FW_PAC_RIGHT };

typedef enum {
    FW_PAC_GHOST_HOUSE,             /* waiting for its release */
    FW_PAC_GHOST_LEAVING,           /* on its way out of the house */
    FW_PAC_GHOST_ACTIVE,
    FW_PAC_GHOST_EYES,              /* eaten: heading home */
    FW_PAC_GHOST_ENTERING,          /* eyes at the door, going in */
} FwPacGhostState;

typedef struct {
    int32_t x, y;                   /* 1/256 cell, cell centres are whole cells */
    int8_t dir;                     /* FW_PAC_* */
    uint8_t state;                  /* FwPacGhostState */
    int timer;                      /* HOUSE: ticks until release */
} FwPacGhost;

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint32_t score;
    int lives, level;
    uint32_t dots[FW_PACMAN_ROWS];  /* bit c: a dot (or power pellet) left in column c */
    int dots_left;
    int32_t pac_x, pac_y;           /* 1/256 cell */
    int8_t pac_dir, want_dir;       /* FW_PAC_*; want is the buffered turn */
    bool pac_stopped;               /* against a wall */
    FwPacGhost ghost[FW_PACMAN_GHOSTS];
    int frightened;                 /* ticks of frightened mode left */
    int chain;                      /* ghosts eaten in this frightened spell */
    int mode;                       /* 0 scatter, 1 chase */
    int mode_index;                 /* which wave of the schedule */
    int mode_timer;                 /* ticks left in this wave */
    int wait;                       /* READY: ticks until it starts */
    int dying;                      /* ticks of the death animation left */
    int fruit_timer;                /* ticks the bonus fruit stays, 0 = none */
    int fruit_shown;                /* fruits offered this level (at 70 / 140 dots) */
    bool extra_life;                /* the 10000-point life has been given */
    uint8_t prev_held;              /* for held-direction edges */
    uint32_t ticks;
} FwPacman;

void fw_pacman_init(FwPacman *g, int width, int height, uint32_t seed);
void fw_pacman_tick(FwPacman *g, const FwGameInput *in);   /* uses p[0] key + held */
void fw_pacman_draw(const FwPacman *g, const FwSurface *s);
/* Maze tile: '#'=wall '.'=dot 'o'=power pellet '-'=ghost-house door
 * ' '=empty corridor (tunnel / house). Out of range is '#' except the
 * tunnel mouths. Exposed for tests. */
char fw_pacman_tile(int col, int row);
/* Speeds in 1/256 cell a tick, and frightened ticks, at a level. */
int fw_pacman_pac_speed(int level);
int fw_pacman_ghost_speed(int level);
int fw_pacman_fright_ticks(int level);


/* ------------------------------------------------------------ Invaders */

/* Space Invaders for the owner's own wall, sprites drawn for this project:
 * an 11x5 formation marching, dropping and quickening as it thins, a cannon
 * under four shields that shots (and marching invaders) eat away pixel by
 * pixel, answering enemy fire, a mystery ship for bonus points, three
 * lives and an extra cannon every 1500 points. Levels start lower and
 * faster; the game ends when the lives run out or the formation lands.
 * Positions in 1/256 px where they move smoothly, fixed ticks, no
 * allocation. Controls: held left/right and attack (fire), or dir/target. */
#define FW_INVADERS_COLS 11
#define FW_INVADERS_ROWS 5
#define FW_INVADERS_LIVES 3
#define FW_INVADERS_SHIELDS 4
#define FW_INVADERS_SHIELD_Y 48
#define FW_INVADERS_CANNON_Y 57

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    int32_t cannon_x;                   /* left edge, 1/256 px */
    bool shot_active;                   /* the cannon's one shot */
    int32_t shot_x, shot_y;             /* 1/256 px */
    int fire_cd;                        /* ticks before the next shot */
    struct FwInvadersShot {
        int32_t x, y;                   /* 1/256 px */
        bool active;
    } eshot[4];                         /* the invaders' answering fire */
    uint16_t alive[FW_INVADERS_ROWS];   /* bit c = invader in column c */
    int alive_count;
    int form_x, form_y;                 /* formation origin, panel px */
    int8_t form_dir;                    /* -1 / +1 */
    int step_timer;                     /* ticks to the next march step */
    uint8_t frame;                      /* marching animation frame */
    int fire_timer;                     /* ticks to the next enemy shot */
    bool mystery_active;
    int32_t mystery_x;                  /* left edge, 1/256 px */
    int8_t mystery_dir;
    int mystery_timer;                  /* ticks to the next mystery ship */
    uint16_t shields[FW_INVADERS_SHIELDS][6];   /* 12 px a row, bit 11 leftmost */
    uint32_t score;
    int lives, level;
    int next_extra;                     /* score of the next extra cannon */
    int wait;                           /* READY: ticks until it starts */
    int boom_x, boom_y, boom_timer;     /* the last explosion */
    bool cannon_boom;                   /* the cannon is the explosion */
    uint8_t prev_held;                  /* for the fire edge (start / restart) */
    uint32_t ticks;
} FwInvaders;

void fw_invaders_init(FwInvaders *g, int width, int height, uint32_t seed);
void fw_invaders_tick(FwInvaders *g, const FwGameInput *in);   /* uses p[0] */
void fw_invaders_draw(const FwInvaders *g, const FwSurface *s);
/* Formation and shield geometry, exposed for tests. */
int fw_invaders_invader_x(const FwInvaders *g, int col);
int fw_invaders_invader_y(const FwInvaders *g, int row);
int fw_invaders_shield_x(const FwInvaders *g, int i);
/* Ticks between march steps with this many invaders left at this level. */
int fw_invaders_step_ticks(int alive, int level);

#ifdef __cplusplus
}
#endif
#endif
