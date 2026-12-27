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
    FW_KEY_UNDO,        /* Sokoban: take back the last move */
    FW_KEY_RESTART,     /* Sokoban / 2048: start the level / game again */
    FW_KEY_FLAG = FW_KEY_UNDO,  /* Minesweeper: flag (same key slot as Sokoban undo) */
    FW_KEY_MODE = FW_KEY_RESTART + 1,        /* Minesweeper: next difficulty */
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
    int16_t aim_x, aim_y; /* crosshair in panel pixels (Missile Command) */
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


/* ------------------------------------------------------------ Frogger */

/* Frogger for the owner's own wall, in the classic mould: five home bays
 * over a river of logs and diving turtles, a median, five road lanes of
 * cars and trucks, and a start bank. Sprites are drawn for this project
 * (no original assets). The 128x64 panel is an 8 px HUD, thirteen 4 px
 * rows (0 homes, 1-5 river, 6 median, 7-11 road, 12 start) and a 4 px
 * timer bar. The frog hops on an 8x4 grid; on the river it is carried in
 * 1/256 px. Lane objects repeat every period px from lane_phase (1/256
 * px), so a seed and an input sequence replay the same game. */
#define FW_FROGGER_COLS 16
#define FW_FROGGER_CELL_W 8
#define FW_FROGGER_CELL_H 4
#define FW_FROGGER_TOP 8            /* HUD strip, panel px */
#define FW_FROGGER_ROWS 13          /* rows 0..12; the timer bar sits below */
#define FW_FROGGER_HOME_ROW 0
#define FW_FROGGER_RIVER_FIRST 1
#define FW_FROGGER_RIVER_LAST 5
#define FW_FROGGER_MEDIAN_ROW 6
#define FW_FROGGER_ROAD_FIRST 7
#define FW_FROGGER_ROAD_LAST 11
#define FW_FROGGER_START_ROW 12
#define FW_FROGGER_HOMES 5
#define FW_FROGGER_LIVES 3
#define FW_FROGGER_TIME_S 30        /* seconds a frog */
#define FW_FROGGER_LANES 10         /* the five river and five road lanes */
#define FW_FROGGER_FROG_W 6

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    int32_t x;                      /* frog left edge, 1/256 px */
    int row;                        /* 0..12 */
    uint8_t facing;                 /* 0 up, 1 right, 2 down, 3 left */
    int hop_cd;                     /* ticks until the next hop */
    int hop_anim;                   /* ticks of hop stretch left */
    uint8_t prev_held;              /* for D-pad edges */
    uint8_t queue[3];               /* FwGameKey hops waiting out the cooldown */
    int queue_count;
    int32_t lane_phase[FW_FROGGER_LANES];   /* river rows first, then road */
    uint8_t homes;                  /* bit i = home bay i filled */
    int homes_filled;
    uint32_t score;
    uint32_t next_extra;            /* score of the next extra life */
    int lives, level;
    int time_left;                  /* ticks for this frog */
    int wait;                       /* READY: ticks until it starts */
    int banner;                     /* READY banner: 1 title, 2 next level */
    int dead;                       /* ticks of death animation left, 0 alive */
    int best_row;                   /* highest row this frog reached (scoring) */
    int fly_home;                   /* bay with the bonus fly, -1 none */
    int fly_timer;                  /* ticks the fly stays */
    int fly_wait;                   /* ticks until the next fly */
    uint32_t ticks;
} FwFrogger;

void fw_frogger_init(FwFrogger *g, int width, int height, uint32_t seed);
void fw_frogger_tick(FwFrogger *g, const FwGameInput *in);   /* uses p[0] held/key */
void fw_frogger_draw(const FwFrogger *g, const FwSurface *s);
/* Centre px of home bay i (0..4). */
int fw_frogger_home_x(int i);
/* Lane speed at this level, 1/256 px a tick, signed; 0 on safe rows. */
int32_t fw_frogger_lane_velocity(const FwFrogger *g, int row);
/* Does a log/turtle (not dived) or vehicle cover panel px x on this row?
 * Exposed for tests. */
bool fw_frogger_lane_covers(const FwFrogger *g, int row, int x);


/* ------------------------------------------------------------ Asteroids */

/* Vector Asteroids for the owner's wall: rotate / thrust / fire / hyperspace
 * from held buttons (FW_HELD_LEFT/RIGHT/UP/ATTACK/BLOCK), rocks that split
 * large -> medium -> small, an occasional saucer (the small one aims), extra
 * ship every 10000. The field wraps on both axes under an 8 px HUD strip.
 * Positions in 1/256 px, fixed ticks, no allocation; the whole state is one
 * small struct (24 rocks is the worst case: six large splitting all the way
 * down). Shapes are drawn as line polygons, no original assets. */
#define FW_ASTEROIDS_TOP 8            /* HUD strip, panel px */
#define FW_ASTEROIDS_MAX_ROCKS 24
#define FW_ASTEROIDS_MAX_SHOTS 6
#define FW_ASTEROIDS_UFO_SHOTS 3
#define FW_ASTEROIDS_DEBRIS 12
#define FW_ASTEROIDS_LIVES 3
#define FW_ASTEROIDS_EXTRA_LIFE 10000
/* Rock sizes: 0 = no rock, else small / medium / large. */
#define FW_ROCK_SMALL 1
#define FW_ROCK_MEDIUM 2
#define FW_ROCK_LARGE 3

typedef struct {
    int32_t x, y;                     /* 1/256 px */
    int16_t vx, vy;                   /* 1/256 px a tick */
    uint8_t size;                     /* FW_ROCK_* or 0 */
    uint8_t shape;                    /* polygon seed */
    uint8_t angle;                    /* 0..255, slow tumble */
    int8_t spin;                      /* angle steps a tick */
} FwAsteroidRock;

typedef struct {
    int32_t x, y;                     /* 1/256 px */
    int16_t vx, vy;                   /* 1/256 px a tick */
    int16_t ttl;                      /* ticks left, 0 = free slot */
} FwAsteroidShot;

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    /* the ship: angle 0 = up, clockwise, 256 steps a turn */
    int32_t ship_x, ship_y, ship_vx, ship_vy;
    uint8_t angle;
    bool ship_alive, thrusting;
    int respawn;                      /* ticks until the ship may return */
    int invuln;                       /* ticks of spawn/hyperspace grace */
    int fire_cd, hyper_cd;
    uint8_t prev_held;                /* for fire/hyperspace edges */
    FwAsteroidRock rocks[FW_ASTEROIDS_MAX_ROCKS];
    int rocks_left;
    FwAsteroidShot shots[FW_ASTEROIDS_MAX_SHOTS];
    FwAsteroidShot ufo_shots[FW_ASTEROIDS_UFO_SHOTS];
    FwAsteroidShot debris[FW_ASTEROIDS_DEBRIS];
    /* the saucer */
    bool ufo_alive, ufo_small;
    int32_t ufo_x, ufo_y, ufo_vx, ufo_vy;
    int ufo_timer;                    /* ticks to spawn, then to next zigzag */
    int ufo_fire_cd;
    uint32_t score;
    uint32_t next_extra;              /* score of the next extra ship */
    int lives, level;
    int wait;                         /* READY: ticks until play; OVER: ticks since */
    uint32_t ticks;
} FwAsteroids;

void fw_asteroids_init(FwAsteroids *g, int width, int height, uint32_t seed);
void fw_asteroids_tick(FwAsteroids *g, const FwGameInput *in);   /* uses p[0].held */
void fw_asteroids_draw(const FwAsteroids *g, const FwSurface *s);
/* Collision radius in px of a rock size (exposed for tests). */
int fw_asteroids_rock_radius(int size);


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


/* ------------------------------------------------------------ Lode Runner */

/* Lode Runner for the owner's own wall, in the classic mould: run, climb
 * ladders, hang from ropes, dig holes in brick floors to trap the guards,
 * take every gold bar, then climb the escape ladder that appears at the
 * top. Levels and sprites are written for this project (no original
 * assets). A 32x14 grid of 4 px cells under an 8 px HUD strip fills the
 * panel; actors move a cell at a time on fixed ticks and are drawn
 * gliding between cells, so a seed and an input sequence replay exactly.
 * No allocation; the guard pathfinding scratch lives in the struct. */
#define FW_LODE_COLS 32
#define FW_LODE_ROWS 14
#define FW_LODE_CELL 4
#define FW_LODE_TOP 8               /* HUD strip, panel px */
#define FW_LODE_LEVELS 5
#define FW_LODE_GUARDS 4
#define FW_LODE_HOLES 8
#define FW_LODE_LIVES 3

typedef struct {
    int8_t x, y;                    /* cell */
    int8_t px, py;                  /* previous cell, for the glide */
    int8_t facing;                  /* -1 left, +1 right */
    uint8_t step;                   /* ticks since the last cell move */
    uint8_t interval;               /* ticks per cell move now */
} FwLodeActor;

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    bool won;                       /* OVER: cleared the last level */
    int level;                      /* 1..FW_LODE_LEVELS */
    int lives;
    uint32_t score;
    int gold_left, gold_total;
    uint8_t tile[FW_LODE_ROWS][FW_LODE_COLS];   /* level copy; gold clears */
    FwLodeActor player;
    struct FwLodeGuard {
        FwLodeActor a;
        bool alive;
        int trap;                   /* ticks stuck in a hole */
        int respawn;                /* ticks until back at the top */
    } guard[FW_LODE_GUARDS];
    int guard_count;
    struct { int8_t x, y; int16_t timer; } hole[FW_LODE_HOLES];  /* timer 0 = none */
    int dig_cd;                     /* ticks before digging again */
    uint8_t prev_held;              /* for dig edges */
    int wait;                       /* READY: ticks until it starts */
    uint32_t ticks;
    /* guard pathfinding scratch (breadth-first, reused, never allocated) */
    int8_t bfs_came[FW_LODE_COLS * FW_LODE_ROWS];
    uint16_t bfs_queue[FW_LODE_COLS * FW_LODE_ROWS];
} FwLode;

void fw_lode_init(FwLode *g, int width, int height, uint32_t seed);
void fw_lode_tick(FwLode *g, const FwGameInput *in);   /* uses p[0].held + action */
void fw_lode_draw(const FwLode *g, const FwSurface *s);
/* Tile of a level as written: '#'=brick (diggable) '='=solid 'H'=ladder
 * '-'=rope '$'=gold 'P'=player 'G'=guard 'X'=escape ladder (hidden until
 * the gold is gone) '.'=empty. Out of range is '='. Exposed for tests. */
char fw_lode_level_tile(int level, int col, int row);
/* Tile in play (gold taken is '.', a dug hole is ' '). Out of range '='. */
char fw_lode_tile(const FwLode *g, int col, int row);


/* ------------------------------------------------------------ Centipede */

/* The arcade shooter on Snake's 32x14 grid of 4 px cells under an 8 px
 * HUD strip: a segmented centipede winds down through a mushroom field,
 * reversing and dropping a row at every mushroom or wall; shooting a
 * segment turns it into a mushroom and splits the chain (the next segment
 * becomes a head). The player roams the bottom four rows and fires up;
 * a spider hunts in the player's zone eating mushrooms, a flea drops
 * from the top leaving mushrooms behind when the player's zone runs low,
 * and a scorpion crosses the field poisoning mushrooms (a segment that
 * touches one dives straight down). Classic scoring: mushroom 1, body
 * segment 10, head 100, flea 200, spider 300/600/900 by range, scorpion
 * 1000, an extra life every 10000. Later levels trade body length for
 * extra lone heads and speed. Held buttons (FW_HELD_*): arrows move,
 * ATTACK fires. Positions: cells for the centipede and mushrooms,
 * 1/256 px for the player, bullets and the three visitors. No allocation;
 * mushrooms pack two to a byte (4 bits: hit points 0-4 plus a poison bit). */
#define FW_CENTIPEDE_COLS 32
#define FW_CENTIPEDE_ROWS 14
#define FW_CENTIPEDE_CELL 4
#define FW_CENTIPEDE_TOP 8          /* HUD strip, panel px */
#define FW_CENTIPEDE_PLAYER_ROW 10  /* player zone: rows 10..13 */
#define FW_CENTIPEDE_LIVES 3
#define FW_CENTIPEDE_SEGMENTS 12    /* segments a level starts with */
#define FW_CENTIPEDE_MAX_SEGMENTS 16
#define FW_CENTIPEDE_BULLETS 4
#define FW_CENTIPEDE_MUSHROOM_HP 4
#define FW_CENTIPEDE_POISON 8       /* poison bit in a mushroom nibble */

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint32_t score;
    int lives, level;
    uint32_t next_extra;            /* score of the next extra life */
    int32_t player_x, player_y;     /* top-left, 1/256 px, panel coords */
    struct FwCentipedeSegment {
        int8_t x, y;                /* cell */
        int8_t dir;                 /* -1 left, +1 right */
        int8_t vy;                  /* +1 descending, -1 bouncing in the player zone */
        uint8_t delay;              /* steps until it enters (lone heads) */
        bool head, alive, diving;   /* diving: poisoned, straight down */
    } seg[FW_CENTIPEDE_MAX_SEGMENTS];
    uint8_t mush[FW_CENTIPEDE_ROWS][FW_CENTIPEDE_COLS / 2];  /* nibbles, see above */
    struct FwCentipedeBullet {
        bool alive;
        int x;                      /* panel px */
        int32_t y;                  /* 1/256 px */
    } bullet[FW_CENTIPEDE_BULLETS];
    /* the three visitors; x/y/vx/vy in 1/256 px (per tick), panel coords */
    struct FwCentipedeVisitor {
        bool alive;
        int32_t x, y, vx, vy;
        int hp;
        int timer;                  /* ticks until it may appear */
    } spider, flea, scorpion;
    int step;                       /* ticks since the last centipede step */
    int fire_cd;                    /* ticks until the next shot */
    uint8_t prev_held;              /* for the restart edge */
    int wait;                       /* READY: ticks until it starts */
    uint32_t ticks;
} FwCentipede;

void fw_centipede_init(FwCentipede *g, int width, int height, uint32_t seed);
void fw_centipede_tick(FwCentipede *g, const FwGameInput *in);   /* uses p[0].held */
void fw_centipede_draw(const FwCentipede *g, const FwSurface *s);
/* Mushroom nibble at a cell: 0 none, else hit points 1..4, plus
 * FW_CENTIPEDE_POISON when poisoned. Out of range reads 0 and ignores
 * writes. Exposed for tests. */
int fw_centipede_mushroom(const FwCentipede *g, int col, int row);
void fw_centipede_set_mushroom(FwCentipede *g, int col, int row, int nibble);
/* Segments still alive (entered or not). */
int fw_centipede_segments_left(const FwCentipede *g);
/* Ticks per centipede step at this level with this many segments left. */
int fw_centipede_step_ticks(int level, int segments_left);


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


/* ------------------------------------------------------------ Missile Command */

/* Six cities and three missile bases along the bottom of the panel;
 * enemy missiles rain down leaving trails, aimed at a city or a base.
 * The phone drags a crosshair over the sky (aim_x/aim_y, or the held
 * D-pad) and fires interceptors from the nearest base with ammunition
 * left; they burst at the crosshair and the fireball chains: an enemy
 * missile caught in it bursts too. Waves get faster and heavier, and
 * from wave 2 some missiles split in flight. Positions in 1/256 px,
 * fixed ticks, no allocation. */
#define FW_MISSILE_CITIES 6
#define FW_MISSILE_BASES 3
#define FW_MISSILE_ENEMIES 12       /* enemy missiles in flight at most */
#define FW_MISSILE_SHOTS 8          /* interceptors in flight at most */
#define FW_MISSILE_BOOMS 16         /* fireballs at most */
#define FW_MISSILE_AMMO 10          /* per base, refilled every wave */
#define FW_MISSILE_GROUND 60        /* first ground row, panel px */

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint32_t score;
    int wave;
    int cx, cy;                     /* crosshair, panel px */
    uint8_t city[FW_MISSILE_CITIES];    /* 1 standing, 0 rubble */
    int8_t ammo[FW_MISSILE_BASES];      /* -1 = base destroyed this wave */
    struct FwMissileEnemy {
        int32_t x, y, vx, vy;       /* head, 1/256 px */
        int32_t ox, oy;             /* where it came from (the trail) */
        uint8_t alive, can_split, target;   /* target 0..5 city, 6..8 base */
    } enemy[FW_MISSILE_ENEMIES];
    struct FwMissileShot {
        int32_t x, y, vx, vy, tx, ty;
        uint8_t alive;
    } shot[FW_MISSILE_SHOTS];
    struct FwMissileBoom {
        int32_t x, y;               /* centre, 1/256 px */
        int8_t r, max_r, dir;       /* radius px; dir +1 growing, -1 shrinking */
        uint8_t alive, age;
    } boom[FW_MISSILE_BOOMS];
    int to_spawn;                   /* enemy missiles still to come this wave */
    int spawn_in;                   /* ticks until the next one */
    int fire_cd;                    /* ticks until the next interceptor */
    uint32_t next_bonus_city;       /* score that rebuilds a city */
    uint8_t prev_held;
    int wait;                       /* READY: ticks until the wave starts */
    uint32_t ticks;
} FwMissile;

void fw_missile_init(FwMissile *g, int width, int height, uint32_t seed);
void fw_missile_tick(FwMissile *g, const FwGameInput *in);   /* uses p[0] */
void fw_missile_draw(const FwMissile *g, const FwSurface *s);
/* Centre x of a city (0..5) or a base (0..2), panel px. For tests. */
int fw_missile_city_x(int city);
int fw_missile_base_x(int base);
int fw_missile_cities_left(const FwMissile *g);

/* ------------------------------------------------------------ Galaga */

/* A ship along the bottom against a 4x8 formation (bosses on top, two
 * hits; butterflies; bees) that sways as one, sends divers looping down
 * at the ship and shoots back. Enemies swoop in to their slots at the
 * start of a wave and after a dive. Two shots in flight at most, as in
 * the arcade game. Positions in 1/256 px, fixed ticks, no allocation. */
#define FW_GALAGA_COLS 8
#define FW_GALAGA_ROWS 4
#define FW_GALAGA_ENEMIES (FW_GALAGA_COLS * FW_GALAGA_ROWS)
#define FW_GALAGA_LIVES 3
#define FW_GALAGA_SHOTS 2           /* player bullets in flight at most */
#define FW_GALAGA_EBULLETS 6

typedef enum {
    FW_GALAGA_DEAD = 0,
    FW_GALAGA_ENTER,                /* swooping to its formation slot */
    FW_GALAGA_FORMATION,
    FW_GALAGA_DIVE,                 /* looping down at the ship */
    FW_GALAGA_RETURN,               /* back in from the top after a dive */
} FwGalagaState;

typedef struct {
    int width, height;
    uint32_t rng;
    FwGamePhase phase;
    uint32_t score;
    int wave, lives;
    int32_t ship_x;                 /* ship centre, 1/256 px */
    int ship_wait;                  /* ticks until the ship is back (0 = flying) */
    int invuln;                     /* ticks of post-respawn invulnerability */
    int fire_cd;
    uint32_t next_extra_life;
    struct FwGalagaEnemy {
        int32_t x, y, vx, vy;       /* centre, 1/256 px */
        uint8_t state;              /* FwGalagaState */
        uint8_t hp;
        int16_t t;                  /* enter delay / dive clock, ticks */
        uint8_t fired;              /* this dive's shot is away */
    } enemy[FW_GALAGA_ENEMIES];
    struct FwGalagaBullet {
        int32_t x, y, vx, vy;
        uint8_t alive;
    } shot[FW_GALAGA_SHOTS], ebullet[FW_GALAGA_EBULLETS];
    int dive_in;                    /* ticks until the next dive */
    uint8_t prev_held;
    int wait;                       /* READY: ticks until the wave starts */
    uint32_t ticks;
} FwGalaga;

void fw_galaga_init(FwGalaga *g, int width, int height, uint32_t seed);
void fw_galaga_tick(FwGalaga *g, const FwGameInput *in);     /* uses p[0] */
void fw_galaga_draw(const FwGalaga *g, const FwSurface *s);
/* Enemies still in the wave. For tests and the status line. */
int fw_galaga_left(const FwGalaga *g);

#ifdef __cplusplus
}
#endif
#endif
