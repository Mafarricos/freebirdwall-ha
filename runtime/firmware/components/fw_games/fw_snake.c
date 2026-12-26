/* Snake: horizontal on a 32x14 grid of 4 px cells under a score strip.
 * Apples grow the snake and quicken it; walls and its own body end the
 * game. Turns queue (three deep) and apply one a step, so two quick turns
 * in one step cannot fold the snake back on itself. No allocation. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define READY_WAIT 50                 /* 1 s */
#define TOP 8                         /* score strip, panel px */
#define START_LEN 4

static const FwRgb HEAD = {120, 255, 120}, BODY = {40, 190, 70}, APPLE = {255, 60, 60};
static const FwRgb HUD = {150, 150, 150}, BORDER = {60, 60, 60}, BANNER = {255, 200, 0};

int fw_snake_step_ticks(int apples){
    int t = 9 - apples / 3;           /* 180 ms a step, 20 ms quicker every 3 apples */
    return t < 4 ? 4 : t;             /* floor: 80 ms a step */
}

static bool on_snake(const FwSnake *g, int x, int y, int skip_tail){
    for (int i = 0; i < g->length - skip_tail; ++i)
        if (g->body[i][0] == x && g->body[i][1] == y) return true;
    return false;
}

static void place_apple(FwSnake *g){
    int free_cells = FW_SNAKE_MAX - g->length, pick;
    if (free_cells <= 0) {            /* the board is full: a win, shown as game over */
        g->phase = FW_GAME_OVER;
        return;
    }
    pick = (int)(game_rand(&g->rng) % (uint32_t)free_cells);
    for (int y = 0; y < FW_SNAKE_ROWS; ++y)
        for (int x = 0; x < FW_SNAKE_COLS; ++x)
            if (!on_snake(g, x, y, 0) && pick-- == 0) {
                g->apple[0] = (uint8_t)x;
                g->apple[1] = (uint8_t)y;
                return;
            }
}

void fw_snake_init(FwSnake *g, int width, int height, uint32_t seed){
    memset(g, 0, sizeof *g);          /* padding too: two games from one seed are the same bytes */
    g->width = width;
    g->height = height;
    g->rng = seed ? seed : 1;
    g->phase = FW_GAME_READY;
    g->wait = READY_WAIT;
    g->length = START_LEN;
    g->dir_x = 1;
    for (int i = 0; i < START_LEN; ++i) {
        g->body[i][0] = (uint8_t)(FW_SNAKE_COLS / 2 - i);
        g->body[i][1] = FW_SNAKE_ROWS / 2;
    }
    place_apple(g);
}

/* Queue a heading unless it repeats or reverses the last queued one. */
static void queue_turn(FwSnake *g, int dx, int dy){
    int lx = g->turn_count ? g->turn[g->turn_count - 1][0] : g->dir_x;
    int ly = g->turn_count ? g->turn[g->turn_count - 1][1] : g->dir_y;
    if (g->turn_count >= 3) return;
    if ((dx == lx && dy == ly) || (dx == -lx && dy == -ly)) return;
    g->turn[g->turn_count][0] = (int8_t)dx;
    g->turn[g->turn_count][1] = (int8_t)dy;
    ++g->turn_count;
}

static void step(FwSnake *g){
    int hx, hy;
    bool eats;
    if (g->turn_count) {
        g->dir_x = g->turn[0][0];
        g->dir_y = g->turn[0][1];
        memmove(g->turn, g->turn + 1, sizeof g->turn[0] * (size_t)(--g->turn_count));
    }
    hx = g->body[0][0] + g->dir_x;
    hy = g->body[0][1] + g->dir_y;
    if (hx < 0 || hx >= FW_SNAKE_COLS || hy < 0 || hy >= FW_SNAKE_ROWS) {
        g->phase = FW_GAME_OVER;      /* wall */
        return;
    }
    eats = hx == g->apple[0] && hy == g->apple[1];
    /* the tail cell frees up this step unless the snake grows into it */
    if (on_snake(g, hx, hy, eats ? 0 : 1)) {
        g->phase = FW_GAME_OVER;      /* itself */
        return;
    }
    if (eats && g->length < FW_SNAKE_MAX) ++g->length;
    memmove(g->body + 1, g->body, sizeof g->body[0] * (size_t)(g->length - 1));
    g->body[0][0] = (uint8_t)hx;
    g->body[0][1] = (uint8_t)hy;
    if (eats) {
        ++g->apples;
        g->score += 10;
        place_apple(g);
    }
}

void fw_snake_tick(FwSnake *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    ++g->ticks;
    switch (g->phase) {
    case FW_GAME_READY:
        if (p->action || p->key != FW_KEY_NONE || --g->wait <= 0) g->phase = FW_GAME_PLAYING;
        return;
    case FW_GAME_OVER:
        if (p->action) {
            uint32_t rng = g->rng;
            fw_snake_init(g, g->width, g->height, rng);
            g->phase = FW_GAME_PLAYING;          /* straight back in */
        }
        return;
    case FW_GAME_PLAYING:
        break;
    }
    switch (p->key) {
    case FW_KEY_LEFT: queue_turn(g, -1, 0); break;
    case FW_KEY_RIGHT: queue_turn(g, 1, 0); break;
    case FW_KEY_UP: queue_turn(g, 0, -1); break;
    case FW_KEY_DOWN: queue_turn(g, 0, 1); break;
    default: break;
    }
    if (++g->step >= fw_snake_step_ticks(g->apples)) {
        g->step = 0;
        step(g);
    }
}

void fw_snake_draw(const FwSnake *g, const FwSurface *s){
    char text[24];
    fw_clear(s);
    snprintf(text, sizeof text, "%u", (unsigned)g->score);
    fw_text_draw(s, 0, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "LEN %d", g->length);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);
    fw_hline(s, 0, TOP - 1, g->width, BORDER);
    fw_fill_rect(s, g->apple[0] * FW_SNAKE_CELL, TOP + g->apple[1] * FW_SNAKE_CELL,
                 FW_SNAKE_CELL - 1, FW_SNAKE_CELL - 1, APPLE);
    for (int i = g->length - 1; i >= 0; --i)
        fw_fill_rect(s, g->body[i][0] * FW_SNAKE_CELL, TOP + g->body[i][1] * FW_SNAKE_CELL,
                     FW_SNAKE_CELL - 1, FW_SNAKE_CELL - 1, i ? BODY : HEAD);
    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_OVER ? "GAME OVER" : "SNAKE";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER, (FwRgb){0, 0, 0}, 1);
    }
}
