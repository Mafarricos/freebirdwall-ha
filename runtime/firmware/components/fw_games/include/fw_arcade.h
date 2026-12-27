#ifndef FW_ARCADE_H
#define FW_ARCADE_H
/* A games session played from phones (GAMES.md "Phone controller"): up to
 * two players, their input messages, the game clock and when the session
 * ends. Portable C; the board's server (main/games_server.c) feeds it
 * WebSocket messages and the panel task advances and draws it.
 *
 * Phone -> board messages (text, one per WebSocket frame):
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G c"  start Pong / Breakout /
 *                      Tetris / Snake / Prince of Persia / Pac-Man
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G i"  start Pong / Breakout /
 *                      Tetris / Snake / Prince of Persia / Space Invaders
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G f"  start Pong / Breakout /
 *                      Tetris / Snake / Prince of Persia / Frogger
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G o"  start Pong / Breakout /
 *                      Tetris / Snake / Prince of Persia / Bomberman
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G k" / "G 2"  start Pong /
 *                      Breakout / Tetris / Snake / Prince of Persia /
 *                      Sokoban / 2048
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G l"  start Pong / Breakout /
 *                      Tetris / Snake / Prince of Persia / Lode Runner
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G e"  start Pong / Breakout /
 *                      Tetris / Snake / Prince of Persia / Centipede
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G i" / "G d"  start Pong /
 *                      Breakout / Tetris / Snake / Prince of Persia /
 *                      Minesweeper / Boulder Dash
 *   "G p" / "G b" / "G t" / "G s" / "G m" / "G r" / "G g"
 *                      start Pong / Breakout / Tetris / Snake /
 *                      Prince of Persia / Missile Command / Galaga
 *   "P <x> <y>"    crosshair at panel pixels (Missile Command)
 *   "B <0..63>"    held-button mask (FW_HELD_*), sent on every change
 *   "X"  end the game
 *   "T <px>"       drag: paddle centre at px (-1 = finger lifted)
 *   "D <-1|0|1>"   held direction             "A"  serve / start again
 *   "K <l|r|u|d|o|f|z|n>"  key press (cell games): left/right/up/down,
 *                      rotate (Sokoban: next level), hard drop, undo,
 *                      restart; queued, one fed a tick
 *   "K <l|r|u|d|o|f|z|n|e>"  key press: left/right/up/down, rotate,
 *                      hard drop / reveal, flag, new game, difficulty;
 *                      queued, one fed a tick
 * Board -> phone: fw_arcade_status() JSON. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "fw_games.h"
#ifdef __cplusplus
extern "C" {
#endif

#define FW_ARCADE_PLAYERS 2
#define FW_ARCADE_IDLE_MS 60000      /* nobody touched a control: the game ends */
#define FW_ARCADE_EMPTY_MS 15000     /* no phone connected: the game ends */
#define FW_ARCADE_MAX_CATCHUP 10     /* game ticks run per advance at most */

typedef enum {
    FW_ARCADE_OFF,
    FW_ARCADE_PONG,
    FW_ARCADE_BREAKOUT,
    FW_ARCADE_TETRIS,
    FW_ARCADE_SNAKE,
    FW_ARCADE_MASMORRA,
    FW_ARCADE_PACMAN,
    FW_ARCADE_INVADERS,
    FW_ARCADE_FROGGER,
    FW_ARCADE_ASTEROIDS,
    FW_ARCADE_BOMBERMAN,
    FW_ARCADE_SOKOBAN,
    FW_ARCADE_2048,
    FW_ARCADE_LODE,
    FW_ARCADE_CENTIPEDE,
    FW_ARCADE_MINESWEEPER,
    FW_ARCADE_BOULDER,
    FW_ARCADE_MISSILE,
    FW_ARCADE_GALAGA,
} FwArcadeGame;

#define FW_ARCADE_KEY_QUEUE 16

typedef struct {
    int width, height;
    FwArcadeGame game;
    /* Only one game is ever on, and start() re-initialises the one it
     * starts, so the states share one slot (the largest, Lode Runner's
     * BFS scratch): keeping all eighteen side by side cost several KiB
     * of BSS permanently on a wall with no PSRAM, heap the network
     * stack then could not use (UPDATES.md "Network watchdog").
     * best_2048 stays outside: it must survive switching games. */
    union {
        FwPong pong;
        FwBreakout breakout;
        FwTetris tetris;
        FwSnake snake;
        FwMasmorra masmorra;
        FwPacman pacman;
        FwInvaders invaders;
        FwFrogger frogger;
        FwAsteroids asteroids;
        FwBomberman bomberman;
        FwSokoban sokoban;
        Fw2048 game2048;
        FwLode lode;
        FwCentipede centipede;
        FwMinesweeper minesweeper;
        FwBoulder boulder;
        FwMissile missile;
        FwGalaga galaga;
    };
    uint32_t best_2048;          /* 2048 session record, kept between starts */
    uint8_t keys[FW_ARCADE_KEY_QUEUE];   /* FwGameKey ring, oldest at key_head */
    uint8_t key_head, key_count;
    FwGamePlayer player[FW_ARCADE_PLAYERS];
    bool joined[FW_ARCADE_PLAYERS];
    uint32_t next_tick;          /* ms of the next game tick */
    uint32_t last_input;         /* ms of the last message from any player */
    uint32_t empty_since;        /* ms when the last phone left */
    uint32_t seed;
    uint32_t serial;             /* changes when something phones should see changes */
} FwArcade;

void fw_arcade_init(FwArcade *a, int width, int height, uint32_t seed);

/* A phone connected: its slot (0 = left / bottom player), or -1 when full. */
int fw_arcade_join(FwArcade *a, uint32_t now);
void fw_arcade_leave(FwArcade *a, int slot, uint32_t now);

/* One message from a player. Returns false (and changes nothing) when it is
 * not a valid message or the slot is not joined. */
bool fw_arcade_message(FwArcade *a, int slot, const char *msg, size_t len, uint32_t now);

/* Runs the game ticks due by `now` (at most FW_ARCADE_MAX_CATCHUP; a longer
 * stall skips ahead) and ends the session on the idle or empty timeouts.
 * Returns true while a game is on. */
bool fw_arcade_advance(FwArcade *a, uint32_t now);

bool fw_arcade_active(const FwArcade *a);
void fw_arcade_draw(const FwArcade *a, const FwSurface *s);

/* {"game":"pong","phase":"playing","you":0,"players":2,"score":[3,5]} or for
 * Breakout "score":120,"lives":3,"level":1, Tetris "score":..,"lines":..,
 * "level":.., Snake "score":..,"length":.., Prince "hp":..,"time":..,
 * "room":..,"won":.., Pac-Man "score":..,"lives":..,"level":..;
 * "room":..,"won":.., Invaders "score":..,"lives":..,"level":..;
 * "game":"none" when off. Returns
 * "room":..,"won":..; Frogger "score":..,"lives":..,"level":..,
 * "time":..,"homes":..; "game":"none" when off. Returns
 * "room":..,"won":.., Asteroids "score":..,"lives":..,"level":..;
 * "room":..,"won":.., Bomberman "score":[2,1],"round":..,"cpu":..;
 * "game":"none" when off. Returns
 * "room":..,"won":..; Sokoban "level":..,"levels":..,"moves":..,
 * "pushes":..,"boxes":..,"on":..; 2048 "score":..,"best":..,"max":..,
 * "won":..; "game":"none" when off. Returns
 * "room":..,"won":.., Lode Runner "score":..,"lives":..,"level":..,
 * "gold":..,"won":..; "game":"none" when off. Returns
 * "room":..,"won":.., Centipede "score":..,"lives":..,"level":..;
 * "room":..,"won":.., Minesweeper "mines":..,"flags":..,"revealed":..,
 * "time":..,"difficulty":..,"won":.., Boulder Dash "score":..,
 * "diamonds":..,"quota":..,"lives":..,"level":..,"time":..,"won":..;
 * "game":"none" when off. Returns
 * "room":..,"won":.., Missile "score":..,"wave":..,"cities":.., Galaga
 * "score":..,"lives":..,"wave":..; "game":"none" when off. Returns
 * the full length (like snprintf). */
size_t fw_arcade_status(const FwArcade *a, int slot, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
#endif
