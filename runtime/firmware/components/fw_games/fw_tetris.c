/* Tetris: the 10x20 well drawn rotated 90 degrees so the falling direction
 * runs along the panel's long axis (see fw_games.h). 7-bag pieces, wall
 * kicks, a ghost piece, lock delay, soft and hard drop; a level every ten
 * lines and gravity to match. Cell logic only: no allocation, no float. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define LOCK_TICKS 25                 /* 500 ms grounded before locking */
#define LOCK_RESETS 10
#define FIELD_X 0                     /* panel px: field is ROWS*CELL wide */
#define FIELD_Y 7                     /* (64 - COLS*CELL) / 2 */
#define HUD_X 102

static const FwRgb PIECE_COLOR[FW_TETRIS_PIECES] = {
    {0, 220, 230}, {240, 210, 0}, {170, 80, 255}, {60, 210, 80},
    {240, 60, 60}, {70, 110, 255}, {255, 140, 0},
};                                    /* I O T S Z J L */
static const FwRgb HUD = {150, 150, 150}, BORDER = {60, 60, 60}, BANNER = {255, 200, 0};
static const uint16_t LINE_POINTS[5] = {0, 100, 300, 500, 800};

/* Base cells in each piece's bounding box; rotation turns the box. */
static const int8_t BASE[FW_TETRIS_PIECES][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}},   /* I */
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}},   /* O */
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}},   /* T */
    {{1, 0}, {2, 0}, {0, 1}, {1, 1}},   /* S */
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}},   /* Z */
    {{0, 0}, {0, 1}, {1, 1}, {2, 1}},   /* J */
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}},   /* L */
};
static const int8_t BOX[FW_TETRIS_PIECES] = {4, 2, 3, 3, 3, 3, 3};

void fw_tetris_cells(int piece, int rot, int8_t out[4][2]){
    int box = BOX[piece];
    for (int i = 0; i < 4; ++i) {
        int x = BASE[piece][i][0], y = BASE[piece][i][1];
        for (int r = 0; r < (rot & 3); ++r) {   /* clockwise */
            int t = box - 1 - y;
            y = x;
            x = t;
        }
        out[i][0] = (int8_t)x;
        out[i][1] = (int8_t)y;
    }
}

int fw_tetris_fall_ticks(int level){
    int t = 40 - (level - 1) * 4;               /* 800 ms a row, 80 ms less a level */
    return t < 3 ? 3 : t;                       /* floor: 60 ms a row */
}

static bool fits(const FwTetris *g, int piece, int rot, int x, int y){
    int8_t cells[4][2];
    fw_tetris_cells(piece, rot, cells);
    for (int i = 0; i < 4; ++i) {
        int cx = x + cells[i][0], cy = y + cells[i][1];
        if (cx < 0 || cx >= FW_TETRIS_COLS || cy >= FW_TETRIS_ROWS) return false;
        if (cy >= 0 && g->cell[cy][cx]) return false;
    }
    return true;
}

static int draw_piece(FwTetris *g){
    if (!g->bag_left) {                          /* refill and shuffle the 7-bag */
        for (int i = 0; i < FW_TETRIS_PIECES; ++i) g->bag[i] = (uint8_t)i;
        for (int i = FW_TETRIS_PIECES - 1; i > 0; --i) {
            int j = (int)(game_rand(&g->rng) % (uint32_t)(i + 1));
            uint8_t t = g->bag[i];
            g->bag[i] = g->bag[j];
            g->bag[j] = t;
        }
        g->bag_left = FW_TETRIS_PIECES;
    }
    return g->bag[--g->bag_left];
}

static void spawn(FwTetris *g){
    g->piece = g->next;
    g->next = (uint8_t)draw_piece(g);
    g->rot = 0;
    g->x = (FW_TETRIS_COLS - BOX[g->piece]) / 2;
    g->y = BOX[g->piece] == 2 ? 0 : -1;
    g->fall = 0;
    g->lock = 0;
    g->lock_resets = 0;
    if (!fits(g, g->piece, g->rot, g->x, g->y)) g->phase = FW_GAME_OVER;   /* blocked out */
}

void fw_tetris_init(FwTetris *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
    g->level = 1;
    g->next = (uint8_t)draw_piece(g);
    spawn(g);
}

/* Locks the falling piece, clears full rows, spawns the next. */
static void lock_piece(FwTetris *g){
    int8_t cells[4][2];
    int cleared = 0, write;
    bool above = false;
    fw_tetris_cells(g->piece, g->rot, cells);
    for (int i = 0; i < 4; ++i) {
        int cx = g->x + cells[i][0], cy = g->y + cells[i][1];
        if (cy < 0) above = true;
        else g->cell[cy][cx] = (uint8_t)(g->piece + 1);
    }
    if (above) {                                 /* locked partly above the well */
        g->phase = FW_GAME_OVER;
        return;
    }
    write = FW_TETRIS_ROWS - 1;
    for (int r = FW_TETRIS_ROWS - 1; r >= 0; --r) {
        bool full = true;
        for (int c = 0; c < FW_TETRIS_COLS; ++c) full = full && g->cell[r][c];
        if (full) ++cleared;
        else {
            if (write != r) memcpy(g->cell[write], g->cell[r], FW_TETRIS_COLS);
            --write;
        }
    }
    for (; write >= 0; --write) memset(g->cell[write], 0, FW_TETRIS_COLS);
    if (cleared) {
        g->score += (uint32_t)LINE_POINTS[cleared] * (uint32_t)g->level;
        g->lines += cleared;
        g->level = g->lines / 10 + 1;
    }
    spawn(g);
}

static bool grounded(const FwTetris *g){ return !fits(g, g->piece, g->rot, g->x, g->y + 1); }

/* A successful move or turn while grounded buys lock time, up to a cap. */
static void nudged(FwTetris *g){
    if (grounded(g) && g->lock_resets < LOCK_RESETS) {
        g->lock = 0;
        ++g->lock_resets;
    }
}

static void try_move(FwTetris *g, int dx){
    if (fits(g, g->piece, g->rot, g->x + dx, g->y)) {
        g->x += dx;
        nudged(g);
    }
}

static void try_rotate(FwTetris *g){
    static const int8_t KICK[6][2] = {{0, 0}, {-1, 0}, {1, 0}, {-2, 0}, {2, 0}, {0, -1}};
    int rot = (g->rot + 1) & 3;
    if (g->piece == 1) return;                   /* O does not turn */
    for (int i = 0; i < 6; ++i)
        if (fits(g, g->piece, rot, g->x + KICK[i][0], g->y + KICK[i][1])) {
            g->x += KICK[i][0];
            g->y += KICK[i][1];
            g->rot = rot;
            nudged(g);
            return;
        }
}

static int drop_distance(const FwTetris *g){
    int d = 0;
    while (fits(g, g->piece, g->rot, g->x, g->y + d + 1)) ++d;
    return d;
}

void fw_tetris_tick(FwTetris *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    ++g->ticks;
    switch (g->phase) {
    case FW_GAME_READY:
        if (p->action || p->key != FW_KEY_NONE || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        return;
    case FW_GAME_OVER:
        if (p->action) {
            uint32_t rng = g->rng;
            fw_tetris_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;          /* straight back in */
        }
        return;
    case FW_GAME_PLAYING:
        break;
    }
    switch (p->key) {
    case FW_KEY_LEFT: try_move(g, -1); break;
    case FW_KEY_RIGHT: try_move(g, 1); break;
    case FW_KEY_UP:
    case FW_KEY_ROTATE: try_rotate(g); break;
    case FW_KEY_DOWN:                            /* soft drop: one row, one point */
        if (!grounded(g)) {
            ++g->y;
            ++g->score;
            g->fall = 0;
            g->lock = 0;
            g->lock_resets = 0;
        }
        break;
    case FW_KEY_DROP: {                          /* hard drop: two points a row, locks */
        int d = drop_distance(g);
        g->y += d;
        g->score += (uint32_t)(2 * d);
        lock_piece(g);
        return;
    }
    default: break;
    }
    if (p->action) {                             /* the Serve button drops too */
        int d = drop_distance(g);
        g->y += d;
        g->score += (uint32_t)(2 * d);
        lock_piece(g);
        return;
    }
    if (grounded(g)) {
        if (++g->lock >= LOCK_TICKS) lock_piece(g);
        g->fall = 0;
    } else if (++g->fall >= fw_tetris_fall_ticks(g->level)) {
        g->fall = 0;
        ++g->y;
        g->lock = 0;
        g->lock_resets = 0;
    }
}

/* Logical (col, row) -> panel: rows along +x (falling rightwards), columns
 * down +y with col 0 at the bottom, so a leftward head-tilt reads upright. */
static void draw_cell(const FwSurface *s, int col, int row, FwRgb color){
    int x = FIELD_X + row * FW_TETRIS_CELL;
    int y = FIELD_Y + (FW_TETRIS_COLS - 1 - col) * FW_TETRIS_CELL;
    fw_fill_rect(s, x, y, FW_TETRIS_CELL - 1, FW_TETRIS_CELL - 1, color);
}

static void draw_piece_at(const FwSurface *s, int piece, int rot, int x, int y, FwRgb color){
    int8_t cells[4][2];
    fw_tetris_cells(piece, rot, cells);
    for (int i = 0; i < 4; ++i) {
        int cy = y + cells[i][1];
        if (cy >= 0) draw_cell(s, x + cells[i][0], cy, color);
    }
}

void fw_tetris_draw(const FwTetris *g, const FwSurface *s){
    char text[16];
    fw_clear(s);
    fw_hline(s, FIELD_X, FIELD_Y - 1, FW_TETRIS_ROWS * FW_TETRIS_CELL, BORDER);
    fw_hline(s, FIELD_X, FIELD_Y + FW_TETRIS_COLS * FW_TETRIS_CELL,
             FW_TETRIS_ROWS * FW_TETRIS_CELL, BORDER);
    fw_vline(s, FIELD_X + FW_TETRIS_ROWS * FW_TETRIS_CELL, FIELD_Y - 1,
             FW_TETRIS_COLS * FW_TETRIS_CELL + 2, BORDER);
    for (int r = 0; r < FW_TETRIS_ROWS; ++r)
        for (int c = 0; c < FW_TETRIS_COLS; ++c)
            if (g->cell[r][c]) draw_cell(s, c, r, PIECE_COLOR[g->cell[r][c] - 1]);
    if (g->phase != FW_GAME_OVER) {
        FwRgb ghost = PIECE_COLOR[g->piece];
        ghost.r = (uint8_t)(ghost.r / 4);
        ghost.g = (uint8_t)(ghost.g / 4);
        ghost.b = (uint8_t)(ghost.b / 4);
        draw_piece_at(s, g->piece, g->rot, g->x, g->y + drop_distance(g), ghost);
        draw_piece_at(s, g->piece, g->rot, g->x, g->y, PIECE_COLOR[g->piece]);
    }
    /* HUD strip, upright: next piece, score, lines, level */
    fw_text_draw(s, HUD_X, 0, "NXT", HUD, 1);
    {
        int8_t cells[4][2];
        int min_x = 4, min_y = 4;
        fw_tetris_cells(g->next, 0, cells);
        for (int i = 0; i < 4; ++i) {
            if (cells[i][0] < min_x) min_x = cells[i][0];
            if (cells[i][1] < min_y) min_y = cells[i][1];
        }
        for (int i = 0; i < 4; ++i)
            fw_fill_rect(s, HUD_X + (cells[i][0] - min_x) * 3, 9 + (cells[i][1] - min_y) * 3, 2, 2,
                         PIECE_COLOR[g->next]);
    }
    fw_text_draw(s, HUD_X, 22, "PTS", HUD, 1);
    if (g->score < 10000) snprintf(text, sizeof text, "%u", (unsigned)g->score);
    else snprintf(text, sizeof text, "%uk%u", (unsigned)(g->score / 1000),
                  (unsigned)(g->score % 1000 / 100));   /* the strip holds 4 glyphs */
    fw_text_draw(s, HUD_X, 30, text, (FwRgb){255, 255, 255}, 1);
    fw_text_draw(s, HUD_X, 39, "LIN", HUD, 1);
    snprintf(text, sizeof text, "%d", g->lines);
    fw_text_draw(s, HUD_X, 47, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "LV%d", g->level);
    fw_text_draw(s, HUD_X, 56, text, HUD, 1);
    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_OVER ? "GAME OVER" : "TETRIS";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (FW_TETRIS_ROWS * FW_TETRIS_CELL - w) / 2, g->height / 2 - 4, banner, BANNER,
                        (FwRgb){0, 0, 0}, 1);
    }
}
