/* Minesweeper: 18x8 cells of 7 px under an 8 px HUD. The phone moves a
 * blinking cursor with a D-pad (holding repeats), reveals and flags with
 * big buttons; revealing a satisfied number chords. Mines are placed on
 * the first reveal, away from it and its neighbours, so the first click
 * always opens an area and can never lose. No allocation: the flood fill
 * uses a fixed stack the size of the board. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

static const int MINES_FOR[FW_MINES_DIFFICULTIES] = {12, 20, 28};
static const char *const DIFF_NAME[FW_MINES_DIFFICULTIES] = {"EASY", "MED", "HARD"};

static const FwRgb HUD = {150, 150, 150}, BORDER = {60, 60, 60};
static const FwRgb COVER = {52, 74, 104}, COVER_LIT = {96, 128, 168};
static const FwRgb OPEN = {18, 20, 26}, FLAG = {255, 64, 64}, POLE = {230, 230, 230};
static const FwRgb MINE = {235, 235, 235}, BOOM = {255, 40, 40};
static const FwRgb CURSOR = {255, 210, 0}, BANNER = {255, 200, 0};
/* the classic number colours, brightened for the panel */
static const FwRgb NUM[9] = {{0, 0, 0},        {90, 160, 255}, {80, 230, 110},
                             {255, 90, 90},    {190, 130, 255}, {255, 170, 60},
                             {80, 230, 230},   {245, 245, 245}, {170, 170, 170}};

int fw_minesweeper_mines_for(int difficulty){
    if (difficulty < 0) difficulty = 0;
    if (difficulty >= FW_MINES_DIFFICULTIES) difficulty = FW_MINES_DIFFICULTIES - 1;
    return MINES_FOR[difficulty];
}

static bool inside(int x, int y){
    return x >= 0 && x < FW_MINES_COLS && y >= 0 && y < FW_MINES_ROWS;
}

int fw_minesweeper_adjacent(const FwMinesweeper *g, int x, int y){
    int n = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if ((dx || dy) && inside(x + dx, y + dy) &&
                (g->cell[y + dy][x + dx] & FW_MINE_BIT))
                ++n;
    return n;
}

static void new_board(FwMinesweeper *g, int difficulty, uint32_t seed){
    int width = g->width, height = g->height;
    memset(g, 0, sizeof *g);          /* padding too: same seed, same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->seed = g->rng;
    g->phase = FW_GAME_PLAYING;       /* the cursor is the ready state */
    g->difficulty = (uint8_t)difficulty;
    g->mines = fw_minesweeper_mines_for(difficulty);
    g->cursor_x = FW_MINES_COLS / 2;
    g->cursor_y = FW_MINES_ROWS / 2;
    g->exploded_x = g->exploded_y = -1;
}

void fw_minesweeper_init(FwMinesweeper *g, int width, int height, uint32_t seed){
    g->width = width;
    g->height = height;
    new_board(g, 0, seed);
}

/* Place the mines, keeping the first reveal and its neighbours clear. */
static void place_mines(FwMinesweeper *g, int safe_x, int safe_y){
    int placed = 0;
    while (placed < g->mines) {
        int x = (int)(game_rand(&g->rng) % FW_MINES_COLS);
        int y = (int)(game_rand(&g->rng) % FW_MINES_ROWS);
        int dx = x - safe_x, dy = y - safe_y;
        if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) continue;
        if (g->cell[y][x] & FW_MINE_BIT) continue;
        g->cell[y][x] |= FW_MINE_BIT;
        ++placed;
    }
    g->placed = true;
}

static void lose(FwMinesweeper *g, int x, int y){
    g->phase = FW_GAME_OVER;
    g->won = false;
    g->exploded_x = x;
    g->exploded_y = y;
    for (int cy = 0; cy < FW_MINES_ROWS; ++cy)      /* show every mine */
        for (int cx = 0; cx < FW_MINES_COLS; ++cx)
            if (g->cell[cy][cx] & FW_MINE_BIT) g->cell[cy][cx] |= FW_MINE_REVEALED;
}

static void check_win(FwMinesweeper *g){
    if (g->phase != FW_GAME_PLAYING) return;
    if (g->revealed < FW_MINES_COLS * FW_MINES_ROWS - g->mines) return;
    g->phase = FW_GAME_OVER;
    g->won = true;
    g->flags = 0;                     /* flag the mines for the player */
    for (int cy = 0; cy < FW_MINES_ROWS; ++cy)
        for (int cx = 0; cx < FW_MINES_COLS; ++cx)
            if (g->cell[cy][cx] & FW_MINE_BIT) {
                g->cell[cy][cx] = (uint8_t)((g->cell[cy][cx] & ~FW_MINE_REVEALED) | FW_MINE_FLAGGED);
                ++g->flags;
            }
}

/* Reveal one covered, unflagged cell, flooding through empty ground.
 * Returns false when it was a mine. */
#define QUEUED 8                      /* flood-fill mark, cleared as cells open */

static bool reveal_cell(FwMinesweeper *g, int x, int y){
    uint8_t stack[FW_MINES_COLS * FW_MINES_ROWS];
    int top = 0;
    if (g->cell[y][x] & (FW_MINE_REVEALED | FW_MINE_FLAGGED)) return true;
    if (g->cell[y][x] & FW_MINE_BIT) {
        lose(g, x, y);
        return false;
    }
    g->cell[y][x] |= QUEUED;
    stack[top++] = (uint8_t)(y * FW_MINES_COLS + x);
    while (top > 0) {
        int at = stack[--top], cx = at % FW_MINES_COLS, cy = at / FW_MINES_COLS;
        g->cell[cy][cx] = (uint8_t)(g->cell[cy][cx] & ~QUEUED);
        if (g->cell[cy][cx] & (FW_MINE_REVEALED | FW_MINE_FLAGGED | FW_MINE_BIT)) continue;
        g->cell[cy][cx] |= FW_MINE_REVEALED;
        ++g->revealed;
        if (fw_minesweeper_adjacent(g, cx, cy) != 0) continue;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if ((dx || dy) && inside(cx + dx, cy + dy) &&
                    !(g->cell[cy + dy][cx + dx] & (FW_MINE_REVEALED | QUEUED))) {
                    g->cell[cy + dy][cx + dx] |= QUEUED;
                    stack[top++] = (uint8_t)((cy + dy) * FW_MINES_COLS + cx + dx);
                }
    }
    return true;
}

static void reveal(FwMinesweeper *g){
    int x = g->cursor_x, y = g->cursor_y;
    if (!g->placed) place_mines(g, x, y);
    if (g->cell[y][x] & FW_MINE_FLAGGED) return;
    if (g->cell[y][x] & FW_MINE_REVEALED) {
        /* chord: flags already match the number, open the rest */
        int n = fw_minesweeper_adjacent(g, x, y), flags = 0;
        if (!n) return;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if ((dx || dy) && inside(x + dx, y + dy) &&
                    (g->cell[y + dy][x + dx] & FW_MINE_FLAGGED))
                    ++flags;
        if (flags != n) return;
        for (int dy = -1; dy <= 1 && g->phase == FW_GAME_PLAYING; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if ((dx || dy) && inside(x + dx, y + dy) &&
                    !reveal_cell(g, x + dx, y + dy))
                    return;
    } else if (!reveal_cell(g, x, y)) {
        return;
    }
    check_win(g);
}

static void flag(FwMinesweeper *g){
    uint8_t *c = &g->cell[g->cursor_y][g->cursor_x];
    if (*c & FW_MINE_REVEALED) return;
    if (*c & FW_MINE_FLAGGED) {
        *c = (uint8_t)(*c & ~FW_MINE_FLAGGED);
        --g->flags;
    } else {
        *c |= FW_MINE_FLAGGED;
        ++g->flags;
    }
}

void fw_minesweeper_tick(FwMinesweeper *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    ++g->clock;
    if (g->phase == FW_GAME_PLAYING && g->placed) ++g->ticks;   /* clock from the first reveal */
    switch (p->key) {
    case FW_KEY_LEFT:
        if (g->cursor_x > 0) --g->cursor_x;
        return;
    case FW_KEY_RIGHT:
        if (g->cursor_x < FW_MINES_COLS - 1) ++g->cursor_x;
        return;
    case FW_KEY_UP:
        if (g->cursor_y > 0) --g->cursor_y;
        return;
    case FW_KEY_DOWN:
        if (g->cursor_y < FW_MINES_ROWS - 1) ++g->cursor_y;
        return;
    case FW_KEY_MODE:
        new_board(g, (g->difficulty + 1) % FW_MINES_DIFFICULTIES,
                  g->rng * 1664525u + 1013904223u);
        return;
    case FW_KEY_RESTART:
        new_board(g, g->difficulty, g->rng * 1664525u + 1013904223u);
        return;
    case FW_KEY_FLAG:
        if (g->phase == FW_GAME_PLAYING) flag(g);
        return;
    case FW_KEY_DROP:
    case FW_KEY_ROTATE:               /* the phone's Reveal button */
        if (g->phase == FW_GAME_PLAYING) reveal(g);
        return;
    default:
        break;
    }
    if (p->action) {                  /* Serve button: reveal, or again when over */
        if (g->phase == FW_GAME_OVER)
            new_board(g, g->difficulty, g->rng * 1664525u + 1013904223u);
        else
            reveal(g);
    }
}

static void draw_flag(const FwSurface *s, int x, int y){
    fw_vline(s, x + 2, y + 1, 5, POLE);
    fw_fill_rect(s, x + 3, y + 1, 3, 2, FLAG);
    fw_hline(s, x + 1, y + 6, 4, POLE);
}

static void draw_mine(const FwSurface *s, int x, int y, bool exploded){
    if (exploded) fw_fill_rect(s, x, y, FW_MINES_CELL - 1, FW_MINES_CELL - 1, BOOM);
    fw_fill_rect(s, x + 2, y + 2, 3, 3, exploded ? (FwRgb){0, 0, 0} : MINE);
    fw_hline(s, x + 1, y + 3, 5, exploded ? (FwRgb){0, 0, 0} : MINE);
    fw_vline(s, x + 3, y + 1, 5, exploded ? (FwRgb){0, 0, 0} : MINE);
}

void fw_minesweeper_draw(const FwMinesweeper *g, const FwSurface *s){
    char text[28];
    int left = (g->width - FW_MINES_COLS * FW_MINES_CELL) / 2;
    fw_clear(s);
    snprintf(text, sizeof text, "MINES %d", g->mines - g->flags);
    fw_text_draw(s, 0, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "%s %u", DIFF_NAME[g->difficulty],
             (unsigned)(g->ticks * FW_GAME_TICK_MS / 1000));
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);
    fw_hline(s, 0, FW_MINES_TOP - 1, g->width, BORDER);
    for (int y = 0; y < FW_MINES_ROWS; ++y)
        for (int x = 0; x < FW_MINES_COLS; ++x) {
            int px = left + x * FW_MINES_CELL, py = FW_MINES_TOP + y * FW_MINES_CELL;
            uint8_t c = g->cell[y][x];
            if (c & FW_MINE_REVEALED) {
                fw_fill_rect(s, px, py, FW_MINES_CELL - 1, FW_MINES_CELL - 1, OPEN);
                if (c & FW_MINE_BIT) {
                    draw_mine(s, px, py, x == g->exploded_x && y == g->exploded_y);
                } else {
                    int n = fw_minesweeper_adjacent(g, x, y);
                    if (n) {
                        char digit[2] = {(char)('0' + n), 0};
                        fw_text_draw(s, px + 1, py, digit, NUM[n], 1);
                    }
                }
            } else {
                fw_fill_rect(s, px, py, FW_MINES_CELL - 1, FW_MINES_CELL - 1, COVER);
                fw_hline(s, px, py, FW_MINES_CELL - 1, COVER_LIT);
                fw_vline(s, px, py, FW_MINES_CELL - 1, COVER_LIT);
                if (c & FW_MINE_FLAGGED) draw_flag(s, px, py);
            }
        }
    /* cursor: a blinking outline, corner ticks while it is off */
    {
        int px = left + g->cursor_x * FW_MINES_CELL - 1;
        int py = FW_MINES_TOP + g->cursor_y * FW_MINES_CELL - 1;
        bool on = (g->clock / 13) % 2 == 0 || g->phase == FW_GAME_OVER;
        if (on) {
            fw_hline(s, px, py, FW_MINES_CELL + 1, CURSOR);
            fw_hline(s, px, py + FW_MINES_CELL, FW_MINES_CELL + 1, CURSOR);
            fw_vline(s, px, py, FW_MINES_CELL + 1, CURSOR);
            fw_vline(s, px + FW_MINES_CELL, py, FW_MINES_CELL + 1, CURSOR);
        } else {
            fw_fill_rect(s, px, py, 2, 1, CURSOR);
            fw_fill_rect(s, px + FW_MINES_CELL - 1, py, 2, 1, CURSOR);
            fw_fill_rect(s, px, py + FW_MINES_CELL, 2, 1, CURSOR);
            fw_fill_rect(s, px + FW_MINES_CELL - 1, py + FW_MINES_CELL, 2, 1, CURSOR);
        }
    }
    if (g->phase == FW_GAME_OVER) {
        const char *banner = g->won ? "YOU WIN!" : "BOOM!";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner,
                        g->won ? BANNER : BOOM, (FwRgb){0, 0, 0}, 1);
    }
}
