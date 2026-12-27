/* A games session played from phones; see fw_arcade.h. */
#include "fw_arcade.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void release(FwGamePlayer *p){
    p->dir = 0;
    p->target = FW_GAME_NO_TARGET;
    p->action = false;
    p->key = FW_KEY_NONE;
    p->held = 0;
    p->aim_x = p->aim_y = FW_GAME_NO_TARGET;
}

void fw_arcade_init(FwArcade *a, int width, int height, uint32_t seed){
    memset(a, 0, sizeof *a);
    a->width = width;
    a->height = height;
    a->seed = seed ? seed : 1;
    for (int i = 0; i < FW_ARCADE_PLAYERS; ++i) release(&a->player[i]);
}

bool fw_arcade_active(const FwArcade *a){ return a->game != FW_ARCADE_OFF; }

static int players(const FwArcade *a){
    int n = 0;
    for (int i = 0; i < FW_ARCADE_PLAYERS; ++i) n += a->joined[i];
    return n;
}

int fw_arcade_join(FwArcade *a, uint32_t now){
    for (int i = 0; i < FW_ARCADE_PLAYERS; ++i)
        if (!a->joined[i]) {
            a->joined[i] = true;
            a->player[i].present = true;
            release(&a->player[i]);
            a->last_input = now;
            ++a->serial;
            return i;
        }
    return -1;
}

void fw_arcade_leave(FwArcade *a, int slot, uint32_t now){
    if (slot < 0 || slot >= FW_ARCADE_PLAYERS || !a->joined[slot]) return;
    a->joined[slot] = false;
    a->player[slot].present = false;
    release(&a->player[slot]);
    if (!players(a)) a->empty_since = now;
    ++a->serial;
}

static void start(FwArcade *a, FwArcadeGame game, uint32_t now){
    a->seed = a->seed * 1664525u + 1013904223u + now;
    switch (game) {
    case FW_ARCADE_PONG: fw_pong_init(&a->pong, a->width, a->height, a->seed); break;
    case FW_ARCADE_BREAKOUT: fw_breakout_init(&a->breakout, a->width, a->height, a->seed); break;
    case FW_ARCADE_TETRIS: fw_tetris_init(&a->tetris, a->width, a->height, a->seed); break;
    case FW_ARCADE_SNAKE: fw_snake_init(&a->snake, a->width, a->height, a->seed); break;
    case FW_ARCADE_MASMORRA: fw_masmorra_init(&a->masmorra, a->width, a->height, a->seed); break;
    case FW_ARCADE_MISSILE: fw_missile_init(&a->missile, a->width, a->height, a->seed); break;
    case FW_ARCADE_GALAGA: fw_galaga_init(&a->galaga, a->width, a->height, a->seed); break;
    case FW_ARCADE_OFF: break;
    }
    a->game = game;
    a->next_tick = now;
    a->key_head = a->key_count = 0;
    for (int i = 0; i < FW_ARCADE_PLAYERS; ++i) release(&a->player[i]);
    ++a->serial;
}

/* "T -12", "D 1": an integer after one space, nothing else. */
static bool number(const char *s, size_t len, long lo, long hi, long *out){
    char buf[12], *end;
    if (len < 3 || len - 2 >= sizeof buf || s[1] != ' ') return false;
    memcpy(buf, s + 2, len - 2);
    buf[len - 2] = 0;
    *out = strtol(buf, &end, 10);
    return end != buf && !*end && *out >= lo && *out <= hi;
}

bool fw_arcade_message(FwArcade *a, int slot, const char *msg, size_t len, uint32_t now){
    FwGamePlayer *p;
    long v;
    if (slot < 0 || slot >= FW_ARCADE_PLAYERS || !a->joined[slot] || !msg || !len) return false;
    p = &a->player[slot];
    switch (msg[0]) {
    case 'G':
        if (len != 3 || msg[1] != ' ') return false;
        switch (msg[2]) {
        case 'p': start(a, FW_ARCADE_PONG, now); break;
        case 'b': start(a, FW_ARCADE_BREAKOUT, now); break;
        case 't': start(a, FW_ARCADE_TETRIS, now); break;
        case 's': start(a, FW_ARCADE_SNAKE, now); break;
        case 'm': start(a, FW_ARCADE_MASMORRA, now); break;
        case 'r': start(a, FW_ARCADE_MISSILE, now); break;
        case 'g': start(a, FW_ARCADE_GALAGA, now); break;
        default: return false;
        }
        break;
    case 'K': {
        /* one key press for the cell games; any joined phone may send it, so
         * a second phone can join in or take over. Queued in order and fed
         * one a tick; a full queue drops the newest press. */
        static const char codes[] = "lrudof";
        const char *hit;
        if (len != 3 || msg[1] != ' ' || !(hit = strchr(codes, msg[2]))) return false;
        if (a->key_count < FW_ARCADE_KEY_QUEUE) {
            a->keys[(a->key_head + a->key_count) % FW_ARCADE_KEY_QUEUE] =
                (uint8_t)(FW_KEY_LEFT + (hit - codes));
            ++a->key_count;
        }
        break;
    }
    case 'B':
        /* held-button mask for Masmorra; the phone sends the whole mask
         * whenever a button goes down or up */
        if (!number(msg, len, 0, FW_HELD_ALL, &v)) return false;
        p->held = (uint8_t)v;
        break;
    case 'P': {
        /* "P <x> <y>": the Missile Command crosshair, in panel pixels */
        char buf[16], *end;
        long x, y;
        if (len < 5 || len >= sizeof buf || msg[1] != ' ') return false;
        memcpy(buf, msg + 2, len - 2);
        buf[len - 2] = 0;
        x = strtol(buf, &end, 10);
        if (end == buf || *end != ' ') return false;
        y = strtol(end + 1, &end, 10);
        if (*end || x < 0 || x > 1000 || y < 0 || y > 1000) return false;
        p->aim_x = (int16_t)x;
        p->aim_y = (int16_t)y;
        break;
    }
    case 'X':
        if (len != 1) return false;
        a->game = FW_ARCADE_OFF;
        a->key_head = a->key_count = 0;
        ++a->serial;
        break;
    case 'T':
        if (!number(msg, len, -1, 1000, &v)) return false;
        p->target = (int16_t)(v < 0 ? FW_GAME_NO_TARGET : v);
        break;
    case 'D':
        if (!number(msg, len, -1, 1, &v)) return false;
        p->dir = (int8_t)v;
        break;
    case 'A':
        if (len != 1) return false;
        p->action = true;
        break;
    default:
        return false;
    }
    a->last_input = now;
    return true;
}

static FwGamePhase phase(const FwArcade *a){
    switch (a->game) {
    case FW_ARCADE_PONG: return a->pong.phase;
    case FW_ARCADE_BREAKOUT: return a->breakout.phase;
    case FW_ARCADE_TETRIS: return a->tetris.phase;
    case FW_ARCADE_SNAKE: return a->snake.phase;
    case FW_ARCADE_MASMORRA: return a->masmorra.phase;
    case FW_ARCADE_MISSILE: return a->missile.phase;
    case FW_ARCADE_GALAGA: return a->galaga.phase;
    case FW_ARCADE_OFF: return FW_GAME_READY;
    }
    return FW_GAME_READY;
}

/* The phone steering a one-player game: the first joined, else the second. */
static FwGamePlayer solo_player(FwArcade *a){
    FwGamePlayer p = a->joined[0] || !a->joined[1] ? a->player[0] : a->player[1];
    p.held = (uint8_t)(a->player[0].held | a->player[1].held);  /* either phone may hold buttons */
    if (p.aim_x == FW_GAME_NO_TARGET) {         /* either phone may aim */
        p.aim_x = a->player[0].aim_x != FW_GAME_NO_TARGET ? a->player[0].aim_x : a->player[1].aim_x;
        p.aim_y = a->player[0].aim_x != FW_GAME_NO_TARGET ? a->player[0].aim_y : a->player[1].aim_y;
    }
    if (a->key_count) {                  /* one queued press a tick, in order */
        p.key = a->keys[a->key_head];
        a->key_head = (uint8_t)((a->key_head + 1) % FW_ARCADE_KEY_QUEUE);
        --a->key_count;
    }
    return p;
}

static void tick(FwArcade *a){
    FwGameInput in;
    FwGamePhase before = phase(a);
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].aim_x = in.p[0].aim_y = in.p[1].aim_x = in.p[1].aim_y = FW_GAME_NO_TARGET;
    switch (a->game) {
    case FW_ARCADE_PONG: {
        uint8_t s0 = a->pong.score[0], s1 = a->pong.score[1];
        in.p[0] = a->player[0];
        in.p[1] = a->player[1];
        fw_pong_tick(&a->pong, &in);
        if (s0 != a->pong.score[0] || s1 != a->pong.score[1]) ++a->serial;
        break;
    }
    case FW_ARCADE_BREAKOUT: {
        uint32_t score = a->breakout.score;
        int lives = a->breakout.lives;
        in.p[0] = solo_player(a);        /* one paddle */
        fw_breakout_tick(&a->breakout, &in);
        if (score != a->breakout.score || lives != a->breakout.lives) ++a->serial;
        break;
    }
    case FW_ARCADE_TETRIS: {
        uint32_t score = a->tetris.score;
        int lines = a->tetris.lines;
        in.p[0] = solo_player(a);
        fw_tetris_tick(&a->tetris, &in);
        if (score != a->tetris.score || lines != a->tetris.lines) ++a->serial;
        break;
    }
    case FW_ARCADE_SNAKE: {
        uint32_t score = a->snake.score;
        in.p[0] = solo_player(a);
        fw_snake_tick(&a->snake, &in);
        if (score != a->snake.score) ++a->serial;
        break;
    }
    case FW_ARCADE_MASMORRA: {
        int hp = a->masmorra.hp, room = a->masmorra.room;
        in.p[0] = solo_player(a);
        fw_masmorra_tick(&a->masmorra, &in);
        if (hp != a->masmorra.hp || room != a->masmorra.room) ++a->serial;
        break;
    }
    case FW_ARCADE_MISSILE: {
        uint32_t score = a->missile.score;
        int wave = a->missile.wave;
        in.p[0] = solo_player(a);
        fw_missile_tick(&a->missile, &in);
        if (score != a->missile.score || wave != a->missile.wave) ++a->serial;
        break;
    }
    case FW_ARCADE_GALAGA: {
        uint32_t score = a->galaga.score;
        int lives = a->galaga.lives, wave = a->galaga.wave;
        in.p[0] = solo_player(a);
        fw_galaga_tick(&a->galaga, &in);
        if (score != a->galaga.score || lives != a->galaga.lives || wave != a->galaga.wave)
            ++a->serial;
        break;
    }
    case FW_ARCADE_OFF:
        break;
    }
    if (phase(a) != before) ++a->serial;
    for (int i = 0; i < FW_ARCADE_PLAYERS; ++i) a->player[i].action = false;   /* one-shot */
}

bool fw_arcade_advance(FwArcade *a, uint32_t now){
    int ran = 0;
    if (a->game == FW_ARCADE_OFF) return false;
    if (now - a->last_input >= FW_ARCADE_IDLE_MS || (!players(a) && now - a->empty_since >= FW_ARCADE_EMPTY_MS)) {
        a->game = FW_ARCADE_OFF;
        ++a->serial;
        return false;
    }
    while ((int32_t)(now - a->next_tick) >= 0) {
        if (ran == FW_ARCADE_MAX_CATCHUP) {          /* stalled: skip ahead, do not race */
            a->next_tick = now + FW_GAME_TICK_MS;
            break;
        }
        tick(a);
        a->next_tick += FW_GAME_TICK_MS;
        ++ran;
    }
    return true;
}

void fw_arcade_draw(const FwArcade *a, const FwSurface *s){
    switch (a->game) {
    case FW_ARCADE_PONG: fw_pong_draw(&a->pong, s); break;
    case FW_ARCADE_BREAKOUT: fw_breakout_draw(&a->breakout, s); break;
    case FW_ARCADE_TETRIS: fw_tetris_draw(&a->tetris, s); break;
    case FW_ARCADE_SNAKE: fw_snake_draw(&a->snake, s); break;
    case FW_ARCADE_MASMORRA: fw_masmorra_draw(&a->masmorra, s); break;
    case FW_ARCADE_MISSILE: fw_missile_draw(&a->missile, s); break;
    case FW_ARCADE_GALAGA: fw_galaga_draw(&a->galaga, s); break;
    case FW_ARCADE_OFF: break;
    }
}

size_t fw_arcade_status(const FwArcade *a, int slot, char *buf, size_t cap){
    static const char *const phases[] = {"ready", "playing", "over"};
    int n;
    switch (a->game) {
    case FW_ARCADE_OFF:
        n = snprintf(buf, cap, "{\"game\":\"none\",\"you\":%d,\"players\":%d}", slot, players(a));
        break;
    case FW_ARCADE_PONG:
        n = snprintf(buf, cap, "{\"game\":\"pong\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"score\":[%u,%u]}",
                     phases[a->pong.phase], slot, players(a), (unsigned)a->pong.score[0], (unsigned)a->pong.score[1]);
        break;
    case FW_ARCADE_BREAKOUT:
        n = snprintf(buf, cap,
                     "{\"game\":\"breakout\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"score\":%lu,\"lives\":%d,"
                     "\"level\":%d}",
                     phases[a->breakout.phase], slot, players(a), (unsigned long)a->breakout.score, a->breakout.lives,
                     a->breakout.level);
        break;
    case FW_ARCADE_TETRIS:
        n = snprintf(buf, cap,
                     "{\"game\":\"tetris\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"score\":%lu,\"lines\":%d,"
                     "\"level\":%d}",
                     phases[a->tetris.phase], slot, players(a), (unsigned long)a->tetris.score, a->tetris.lines,
                     a->tetris.level);
        break;
    case FW_ARCADE_SNAKE:
        n = snprintf(buf, cap,
                     "{\"game\":\"snake\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"score\":%lu,\"length\":%d}",
                     phases[a->snake.phase], slot, players(a), (unsigned long)a->snake.score, a->snake.length);
        break;
    case FW_ARCADE_MASMORRA:
        n = snprintf(buf, cap,
                     "{\"game\":\"masmorra\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"hp\":%d,"
                     "\"time\":%d,\"room\":%d,\"won\":%s}",
                     phases[a->masmorra.phase], slot, players(a), a->masmorra.hp,
                     (a->masmorra.time_left * FW_GAME_TICK_MS + 999) / 1000,
                     a->masmorra.room + 1, a->masmorra.won ? "true" : "false");
        break;
    case FW_ARCADE_MISSILE:
        n = snprintf(buf, cap,
                     "{\"game\":\"missile\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"score\":%lu,"
                     "\"wave\":%d,\"cities\":%d}",
                     phases[a->missile.phase], slot, players(a), (unsigned long)a->missile.score,
                     a->missile.wave, fw_missile_cities_left(&a->missile));
        break;
    case FW_ARCADE_GALAGA:
        n = snprintf(buf, cap,
                     "{\"game\":\"galaga\",\"phase\":\"%s\",\"you\":%d,\"players\":%d,\"score\":%lu,"
                     "\"lives\":%d,\"wave\":%d}",
                     phases[a->galaga.phase], slot, players(a), (unsigned long)a->galaga.score,
                     a->galaga.lives, a->galaga.wave);
        break;
    default:
        n = 0;
        break;
    }
    return n < 0 ? 0 : (size_t)n;
}
