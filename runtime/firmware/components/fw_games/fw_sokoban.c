/* Sokoban: push every crate onto a target, six levels. D-pad / swipe steps
 * (one queued key a tick from the session), undo takes back up to
 * FW_SOKOBAN_HISTORY moves, restart resets the level, clearing a level
 * banners and moves on. No allocation. */
#include <stdio.h>
#include <string.h>
#include "games_common.h"

#define CLEAR_WAIT 75                 /* 1.5 s level-clear banner */

/* '#' wall, '.' target, '$' crate, '@' player, '*' crate on target,
 * '+' player on target. Hand-made for this project; every level is
 * solved by a scripted player in tests/test_puzzles.c. */
static const char *const LEVELS[FW_SOKOBAN_LEVELS][FW_SOKOBAN_ROWS] = {
    { "########",
      "#      #",
      "# @$ . #",
      "#  $ . #",
      "#      #",
      "########" },
    { "#########",
      "# . . . #",
      "# $ $ $ #",
      "#   @   #",
      "#       #",
      "#########" },
    { "###########",
      "# .   # . #",
      "#  $  # $ #",
      "#  ##     #",
      "# @    $  #",
      "#     .   #",
      "###########" },
    { "############",
      "#  .    .  #",
      "# $  ##  $ #",
      "#    ##    #",
      "#  $    $  #",
      "# @ .  .   #",
      "############" },
    { "#############",
      "# .   #   . #",
      "#  $  #  $  #",
      "#  ##   ##  #",
      "#   $ @ $   #",
      "#  ##   ##  #",
      "# .       . #",
      "#############" },
    { "##############",
      "# .   ## .   #",
      "#  $      $  #",
      "#   ##  ##   #",
      "# $   @  . $ #",
      "#   ##  ##   #",
      "# .   $    . #",
      "##############" },
};

static const FwRgb HUD = {150, 150, 150}, BORDER = {60, 60, 60}, BANNER = {255, 200, 0};
static const FwRgb WALL = {70, 80, 110}, WALL_TOP = {110, 125, 165}, FLOOR = {24, 26, 34};
static const FwRgb TARGET = {60, 200, 110}, CRATE = {190, 120, 50}, CRATE_EDGE = {120, 70, 25};
static const FwRgb CRATE_ON = {90, 190, 90}, CRATE_STUCK = {210, 60, 60};
static const FwRgb PLAYER = {255, 220, 80}, PLAYER_EYE = {30, 30, 30};

bool fw_sokoban_wall_at(const FwSokoban *g, int col, int row){
    if (col < 0 || row < 0 || col >= FW_SOKOBAN_COLS || row >= FW_SOKOBAN_ROWS) return true;
    return (g->wall[row] >> col) & 1;
}

bool fw_sokoban_target_at(const FwSokoban *g, int col, int row){
    if (col < 0 || row < 0 || col >= FW_SOKOBAN_COLS || row >= FW_SOKOBAN_ROWS) return false;
    return (g->target[row] >> col) & 1;
}

bool fw_sokoban_box_at(const FwSokoban *g, int col, int row){
    for (int i = 0; i < g->boxes; ++i)
        if (g->box[i][0] == col && g->box[i][1] == row) return true;
    return false;
}

static int box_index(const FwSokoban *g, int col, int row){
    for (int i = 0; i < g->boxes; ++i)
        if (g->box[i][0] == col && g->box[i][1] == row) return i;
    return -1;
}

static void recount(FwSokoban *g){
    g->on_target = 0;
    for (int i = 0; i < g->boxes; ++i)
        g->on_target += fw_sokoban_target_at(g, g->box[i][0], g->box[i][1]);
}

bool fw_sokoban_stuck(const FwSokoban *g){
    for (int i = 0; i < g->boxes; ++i) {
        int x = g->box[i][0], y = g->box[i][1];
        bool vert, horiz;
        if (fw_sokoban_target_at(g, x, y)) continue;
        vert = fw_sokoban_wall_at(g, x, y - 1) || fw_sokoban_wall_at(g, x, y + 1);
        horiz = fw_sokoban_wall_at(g, x - 1, y) || fw_sokoban_wall_at(g, x + 1, y);
        if (vert && horiz) return true;   /* wedged in a corner */
    }
    return false;
}

void fw_sokoban_load(FwSokoban *g, int level){
    if (level < 0) level = 0;
    if (level >= FW_SOKOBAN_LEVELS) level = FW_SOKOBAN_LEVELS - 1;
    g->level = level;
    g->cols = g->rows = 0;
    g->boxes = 0;
    g->moves = g->pushes = 0;
    g->history_count = 0;
    g->facing_x = 0;
    g->facing_y = 1;
    memset(g->wall, 0, sizeof g->wall);
    memset(g->target, 0, sizeof g->target);
    for (int y = 0; y < FW_SOKOBAN_ROWS && LEVELS[level][y]; ++y) {
        const char *row = LEVELS[level][y];
        int len = (int)strlen(row);
        if (len > FW_SOKOBAN_COLS) len = FW_SOKOBAN_COLS;
        if (len > g->cols) g->cols = len;
        g->rows = y + 1;
        for (int x = 0; x < len; ++x) {
            switch (row[x]) {
            case '#': g->wall[y] |= (uint16_t)(1u << x); break;
            case '.': g->target[y] |= (uint16_t)(1u << x); break;
            case '$':
            case '*':
                if (row[x] == '*') g->target[y] |= (uint16_t)(1u << x);
                if (g->boxes < FW_SOKOBAN_BOXES) {
                    g->box[g->boxes][0] = (uint8_t)x;
                    g->box[g->boxes][1] = (uint8_t)y;
                    ++g->boxes;
                }
                break;
            case '@':
            case '+':
                if (row[x] == '+') g->target[y] |= (uint16_t)(1u << x);
                g->px = x;
                g->py = y;
                break;
            default: break;
            }
        }
    }
    recount(g);
    g->phase = FW_GAME_PLAYING;
}

void fw_sokoban_init(FwSokoban *g, int width, int height, uint32_t seed){
    (void)seed;                       /* fixed levels: nothing to shuffle */
    memset(g, 0, sizeof *g);          /* padding too: same bytes every start */
    g->width = width;
    g->height = height;
    fw_sokoban_load(g, 0);
}

static const int8_t DIR_X[4] = {-1, 1, 0, 0};   /* left, right, up, down */
static const int8_t DIR_Y[4] = {0, 0, -1, 1};

static void record(FwSokoban *g, int dir, bool pushed){
    if (g->history_count == FW_SOKOBAN_HISTORY) {   /* oldest falls off */
        memmove(g->history, g->history + 1, FW_SOKOBAN_HISTORY - 1);
        --g->history_count;
    }
    g->history[g->history_count++] = (uint8_t)(dir + (pushed ? 4 : 0));
}

static void step(FwSokoban *g, int dir){
    int dx = DIR_X[dir], dy = DIR_Y[dir];
    int nx = g->px + dx, ny = g->py + dy, bi;
    g->facing_x = (int8_t)dx;
    g->facing_y = (int8_t)dy;
    if (fw_sokoban_wall_at(g, nx, ny)) return;
    bi = box_index(g, nx, ny);
    if (bi >= 0) {
        int bx = nx + dx, by = ny + dy;
        if (fw_sokoban_wall_at(g, bx, by) || box_index(g, bx, by) >= 0) return;
        g->box[bi][0] = (uint8_t)bx;
        g->box[bi][1] = (uint8_t)by;
        ++g->pushes;
        recount(g);
    }
    g->px = nx;
    g->py = ny;
    ++g->moves;
    record(g, dir, bi >= 0);
    if (g->boxes && g->on_target == g->boxes) {
        g->total_moves += g->moves;
        g->total_pushes += g->pushes;
        if (g->level + 1 >= FW_SOKOBAN_LEVELS) g->phase = FW_GAME_OVER;
        else {
            g->phase = FW_GAME_READY;   /* banner, then the next level */
            g->wait = CLEAR_WAIT;
        }
    }
}

static void undo(FwSokoban *g){
    int entry, dir, dx, dy, bi;
    if (!g->history_count) return;
    entry = g->history[--g->history_count];
    dir = entry & 3;
    dx = DIR_X[dir];
    dy = DIR_Y[dir];
    if (entry & 4) {                  /* pull the crate back behind us */
        bi = box_index(g, g->px + dx, g->py + dy);
        if (bi >= 0) {
            g->box[bi][0] = (uint8_t)g->px;
            g->box[bi][1] = (uint8_t)g->py;
            --g->pushes;
            recount(g);
        }
    }
    g->px -= dx;
    g->py -= dy;
    g->facing_x = (int8_t)-dx;
    g->facing_y = (int8_t)-dy;
    --g->moves;
}

void fw_sokoban_tick(FwSokoban *g, const FwGameInput *in){
    const FwGamePlayer *p = &in->p[0];
    ++g->ticks;
    switch (g->phase) {
    case FW_GAME_READY:               /* level cleared: banner, then next */
        if (p->action || p->key != FW_KEY_NONE || --g->wait <= 0)
            fw_sokoban_load(g, g->level + 1);
        return;
    case FW_GAME_OVER:                /* every level done */
        if (p->action || p->key == FW_KEY_RESTART) {
            int width = g->width, height = g->height;
            fw_sokoban_init(g, width, height, 0);
        }
        return;
    case FW_GAME_PLAYING:
        break;
    }
    if (p->action || p->key == FW_KEY_RESTART) { fw_sokoban_load(g, g->level); return; }
    switch (p->key) {
    case FW_KEY_LEFT: step(g, 0); break;
    case FW_KEY_RIGHT: step(g, 1); break;
    case FW_KEY_UP: step(g, 2); break;
    case FW_KEY_DOWN: step(g, 3); break;
    case FW_KEY_UNDO: undo(g); break;
    case FW_KEY_ROTATE:               /* skip to the next level */
        if (g->level + 1 < FW_SOKOBAN_LEVELS) fw_sokoban_load(g, g->level + 1);
        break;
    default: break;
    }
}

void fw_sokoban_draw(const FwSokoban *g, const FwSurface *s){
    char text[32];
    int ox = (g->width - g->cols * FW_SOKOBAN_CELL) / 2;
    int oy = FW_SOKOBAN_TOP + (g->height - FW_SOKOBAN_TOP - g->rows * FW_SOKOBAN_CELL) / 2;
    fw_clear(s);
    snprintf(text, sizeof text, "SOKOBAN %d/%d", g->level + 1, FW_SOKOBAN_LEVELS);
    fw_text_draw(s, 0, 0, text, (FwRgb){255, 255, 255}, 1);
    snprintf(text, sizeof text, "%d/%d M%d", g->on_target, g->boxes, g->moves);
    fw_text_draw(s, g->width - (int)strlen(text) * FW_FONT_ADVANCE, 0, text, HUD, 1);
    fw_hline(s, 0, FW_SOKOBAN_TOP - 1, g->width, BORDER);
    for (int y = 0; y < g->rows; ++y)
        for (int x = 0; x < g->cols; ++x) {
            int cx = ox + x * FW_SOKOBAN_CELL, cy = oy + y * FW_SOKOBAN_CELL;
            if (fw_sokoban_wall_at(g, x, y)) {
                fw_fill_rect(s, cx, cy, FW_SOKOBAN_CELL, FW_SOKOBAN_CELL, WALL);
                fw_hline(s, cx, cy, FW_SOKOBAN_CELL, WALL_TOP);
            } else {
                fw_fill_rect(s, cx, cy, FW_SOKOBAN_CELL, FW_SOKOBAN_CELL, FLOOR);
                if (fw_sokoban_target_at(g, x, y)) {   /* green ring */
                    fw_hline(s, cx + 1, cy + 1, 5, TARGET);
                    fw_hline(s, cx + 1, cy + 5, 5, TARGET);
                    fw_vline(s, cx + 1, cy + 1, 5, TARGET);
                    fw_vline(s, cx + 5, cy + 1, 5, TARGET);
                }
            }
        }
    for (int i = 0; i < g->boxes; ++i) {
        int x = g->box[i][0], y = g->box[i][1];
        int cx = ox + x * FW_SOKOBAN_CELL, cy = oy + y * FW_SOKOBAN_CELL;
        bool on = fw_sokoban_target_at(g, x, y);
        bool stuck = !on &&
            (fw_sokoban_wall_at(g, x, y - 1) || fw_sokoban_wall_at(g, x, y + 1)) &&
            (fw_sokoban_wall_at(g, x - 1, y) || fw_sokoban_wall_at(g, x + 1, y));
        FwRgb body = on ? CRATE_ON : stuck ? CRATE_STUCK : CRATE;
        fw_fill_rect(s, cx + 1, cy + 1, 5, 5, body);
        fw_hline(s, cx + 1, cy + 1, 5, CRATE_EDGE);
        fw_hline(s, cx + 1, cy + 5, 5, CRATE_EDGE);
        fw_vline(s, cx + 1, cy + 1, 5, CRATE_EDGE);
        fw_vline(s, cx + 5, cy + 1, 5, CRATE_EDGE);
        fw_fill_rect(s, cx + 3, cy + 3, 1, 1, CRATE_EDGE);   /* cross centre */
    }
    {                                 /* the keeper: round, eyes look where he walks */
        int cx = ox + g->px * FW_SOKOBAN_CELL, cy = oy + g->py * FW_SOKOBAN_CELL;
        fw_fill_rect(s, cx + 2, cy + 1, 3, 5, PLAYER);
        fw_fill_rect(s, cx + 1, cy + 2, 5, 3, PLAYER);
        fw_fill_rect(s, cx + 2 + g->facing_x, cy + 2 + g->facing_y, 1, 1, PLAYER_EYE);
        fw_fill_rect(s, cx + 4 + g->facing_x, cy + 2 + g->facing_y, 1, 1, PLAYER_EYE);
    }
    if (g->phase != FW_GAME_PLAYING) {
        const char *banner = g->phase == FW_GAME_OVER ? "YOU WIN!" : "LEVEL CLEAR!";
        int w = (int)strlen(banner) * FW_FONT_ADVANCE;
        fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 - 4, banner, BANNER, (FwRgb){0, 0, 0}, 1);
        if (g->phase == FW_GAME_OVER) {
            snprintf(text, sizeof text, "MOVES %d", g->total_moves);
            w = (int)strlen(text) * FW_FONT_ADVANCE;
            fw_text_draw_bg(s, (g->width - w) / 2, g->height / 2 + 5, text, HUD, (FwRgb){0, 0, 0}, 1);
        }
    }
}
