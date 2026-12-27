/* 2048: slide the 4x4 grid, equal tiles merge once per move. Board 64x64
 * on the left, score / session best / biggest tile on the right. A 2 (90%)
 * or 4 (10%) spawns after every move that changed the board; reaching 2048
 * wins and play carries on until no slide is left. No allocation. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define FLASH_TICKS 6                 /* merged / spawned tile outline */

static const FwRgb HUD = {150, 150, 150}, BANNER = {255, 200, 0}, WHITE = {255, 255, 255};
static const FwRgb BOARD_BG = {40, 42, 52}, EMPTY = {58, 60, 72};

/* Tile colours by exponent (1 = 2 ... 11 = 2048, then it cycles brighter). */
static const FwRgb TILE[] = {
    {238, 228, 218}, {237, 224, 200}, {242, 177, 121}, {245, 149, 99},
    {246, 124, 95}, {246, 94, 59}, {237, 207, 114}, {237, 204, 97},
    {237, 200, 80}, {237, 197, 63}, {237, 194, 46}, {120, 220, 120},
    {80, 200, 220}, {120, 140, 255}, {200, 120, 255}, {255, 120, 200},
};
#define TILE_COLOURS (sizeof TILE / sizeof TILE[0])

/* Tiny 3x5 digits (and K), rows top first, bit 2 = left column: "2048"
 * fits a 16 px tile, "32K" stands in past 8192. */
static const uint8_t MINI[11][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7},
    {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2},
    {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}, {5, 6, 4, 6, 5},   /* 0-9, K */
};

static void draw_mini(const FwSurface *s, int x, int y, const char *text, FwRgb colour){
    for (const char *c = text; *c; ++c, x += 4) {
        int glyph = *c == 'K' ? 10 : *c - '0';
        if (glyph < 0 || glyph > 10) continue;
        for (int r = 0; r < 5; ++r)
            for (int col = 0; col < 3; ++col)
                if ((MINI[glyph][r] >> (2 - col)) & 1)
                    fw_fill_rect(s, x + col, y + r, 1, 1, colour);
    }
}

static void tile_text(int exp, char *buf, size_t cap){
    uint32_t value = 1u << exp;
    if (value < 10000) snprintf(buf, cap, "%lu", (unsigned long)value);
    else snprintf(buf, cap, "%luK", (unsigned long)(value / 1024));
}

static void spawn(Fw2048 *g){
    int empty = 0, pick;
    for (int y = 0; y < FW_2048_SIZE; ++y)
        for (int x = 0; x < FW_2048_SIZE; ++x) empty += !g->cell[y][x];
    if (!empty) return;
    pick = (int)(game_rand(&g->rng) % (uint32_t)empty);
    for (int y = 0; y < FW_2048_SIZE; ++y)
        for (int x = 0; x < FW_2048_SIZE; ++x)
            if (!g->cell[y][x] && pick-- == 0) {
                g->cell[y][x] = game_rand(&g->rng) % 10 == 0 ? 2 : 1;   /* 4 one time in ten */
                g->flash |= (uint16_t)(1u << (y * FW_2048_SIZE + x));
                if (g->cell[y][x] > g->max_exp) g->max_exp = g->cell[y][x];
                return;
            }
}

static void new_game(Fw2048 *g){
    uint32_t best = g->best, rng = g->rng;
    int width = g->width, height = g->height;
    memset(g, 0, sizeof *g);          /* padding too: same bytes from one seed */
    g->width = width;
    g->height = height;
    g->rng = rng ? rng : 1;
    g->best = best;
    g->phase = FW_GAME_PLAYING;
    spawn(g);
    spawn(g);
    g->flash = 0;
}

void fw_2048_init(Fw2048 *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    new_game(g);
}

bool fw_2048_can_move(const Fw2048 *g){
    for (int y = 0; y < FW_2048_SIZE; ++y)
        for (int x = 0; x < FW_2048_SIZE; ++x) {
            if (!g->cell[y][x]) return true;
            if (x + 1 < FW_2048_SIZE && g->cell[y][x + 1] == g->cell[y][x]) return true;
            if (y + 1 < FW_2048_SIZE && g->cell[y + 1][x] == g->cell[y][x]) return true;
        }
    return false;
}

bool fw_2048_slide(Fw2048 *g, int dx, int dy){
    uint8_t before[FW_2048_SIZE][FW_2048_SIZE];
    if ((dx == 0) == (dy == 0)) return false;   /* exactly one axis */
    memcpy(before, g->cell, sizeof before);
    g->flash = 0;
    for (int line = 0; line < FW_2048_SIZE; ++line) {
        uint8_t vals[FW_2048_SIZE], merged[FW_2048_SIZE] = {0};
        int n = 0, out = 0;
        for (int i = 0; i < FW_2048_SIZE; ++i) {   /* read from the edge we slide to */
            int x = dx ? (dx > 0 ? FW_2048_SIZE - 1 - i : i) : line;
            int y = dy ? (dy > 0 ? FW_2048_SIZE - 1 - i : i) : line;
            if (g->cell[y][x]) vals[n++] = g->cell[y][x];
        }
        for (int i = 0; i < n; ++i) {
            if (i + 1 < n && vals[i] == vals[i + 1]) {
                merged[out] = (uint8_t)(vals[i] + 1);   /* merge once, score the new tile */
                g->score += 1u << merged[out];
                if (merged[out] > g->max_exp) g->max_exp = merged[out];
                if (merged[out] >= 11 && !g->won) { g->won = true; g->won_wait = 100; }
                ++i;
            } else merged[out] = vals[i];
            ++out;
        }
        for (int i = 0; i < FW_2048_SIZE; ++i) {
            int x = dx ? (dx > 0 ? FW_2048_SIZE - 1 - i : i) : line;
            int y = dy ? (dy > 0 ? FW_2048_SIZE - 1 - i : i) : line;
            g->cell[y][x] = merged[i];
            if (merged[i] && i < out && merged[i] > 1 &&
                before[y][x] != merged[i])
                g->flash |= (uint16_t)(1u << (y * FW_2048_SIZE + x));
        }
    }
    if (!memcmp(before, g->cell, sizeof before)) { g->flash = 0; return false; }
    ++g->moves;
    if (g->score > g->best) g->best = g->score;
    spawn(g);
    g->anim = FLASH_TICKS;
    if (!fw_2048_can_move(g)) g->phase = FW_GAME_OVER;
    return true;
}

void fw_2048_tick(Fw2048 *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    ++g->ticks;
    if (g->anim > 0) --g->anim;
    if (g->won_wait > 0) --g->won_wait;
    if (p->action || p->key == FW_KEY_RESTART) { new_game(g); return; }
    if (g->phase != FW_GAME_PLAYING) return;
    switch (p->key) {
    case FW_KEY_LEFT: fw_2048_slide(g, -1, 0); break;
    case FW_KEY_RIGHT: fw_2048_slide(g, 1, 0); break;
    case FW_KEY_UP: fw_2048_slide(g, 0, -1); break;
    case FW_KEY_DOWN: fw_2048_slide(g, 0, 1); break;
    default: break;
    }
}

void fw_2048_draw(const Fw2048 *g, const FwSurface *s){
    char text[24];
    fw_clear(s);
    fw_fill_rect(s, 0, 0, FW_2048_SIZE * FW_2048_CELL, FW_2048_SIZE * FW_2048_CELL, BOARD_BG);
    for (int y = 0; y < FW_2048_SIZE; ++y)
        for (int x = 0; x < FW_2048_SIZE; ++x) {
            int exp = g->cell[y][x];
            int cx = x * FW_2048_CELL, cy = y * FW_2048_CELL;
            if (!exp) {
                fw_fill_rect(s, cx + 1, cy + 1, FW_2048_CELL - 2, FW_2048_CELL - 2, EMPTY);
                continue;
            }
            fw_fill_rect(s, cx + 1, cy + 1, FW_2048_CELL - 2, FW_2048_CELL - 2,
                         TILE[(exp - 1) % (int)TILE_COLOURS]);
            if (g->anim > 0 && ((g->flash >> (y * FW_2048_SIZE + x)) & 1)) {
                fw_hline(s, cx, cy, FW_2048_CELL, WHITE);
                fw_hline(s, cx, cy + FW_2048_CELL - 1, FW_2048_CELL, WHITE);
                fw_vline(s, cx, cy, FW_2048_CELL, WHITE);
                fw_vline(s, cx + FW_2048_CELL - 1, cy, FW_2048_CELL, WHITE);
            }
            tile_text(exp, text, sizeof text);
            draw_mini(s, cx + (FW_2048_CELL - ((int)strlen(text) * 4 - 1)) / 2,
                      cy + (FW_2048_CELL - 5) / 2, text,
                      exp <= 2 ? (FwRgb){90, 80, 70} : WHITE);
        }
    /* right panel: title, score, session best, biggest tile */
    fw_text_draw(s, 70, 2, "2048", BANNER, 2);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->score);
    fw_text_draw(s, 70, 20, "SCORE", HUD, 1);
    fw_text_draw(s, 70, 28, text, WHITE, 1);
    snprintf(text, sizeof text, "%lu", (unsigned long)g->best);
    fw_text_draw(s, 70, 38, "BEST", HUD, 1);
    fw_text_draw(s, 70, 46, text, WHITE, 1);
    if (g->max_exp) {
        tile_text(g->max_exp, text, sizeof text);
        fw_text_draw(s, 104, 38, "MAX", HUD, 1);
        fw_text_draw(s, 104, 46, text, BANNER, 1);
    }
    if (g->phase == FW_GAME_OVER || g->won_wait > 0) {
        const char *banner = g->phase == FW_GAME_OVER ? "GAME OVER" : "2048!";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (64 - w) / 2, 28, banner, BANNER, (FwRgb){0, 0, 0}, 1);
    }
}
