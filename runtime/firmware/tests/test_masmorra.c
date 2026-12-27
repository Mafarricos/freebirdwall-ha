/* Desktop tests for Prince of Persia (fw_masmorra) and its arcade
 * wiring. Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwMasmorra G;

static void tick_held(uint8_t held){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].held = held;
    fw_masmorra_tick(&G, &in);
}
static void ticks_held(uint8_t held, int n){ while (n-- > 0) tick_held(held); }

/* fresh game, past the READY second, settled on the floor */
static void start(uint32_t seed){
    fw_masmorra_init(&G, 128, 64, seed);
    tick_held(FW_HELD_RIGHT);            /* any button starts at once */
    ticks_held(0, 25);
    CHECK(G.phase == FW_GAME_PLAYING && G.grounded);
}

static void test_rooms(void){
    CHECK(fw_masmorra_tile(0, 0, 6) == '#');
    CHECK(fw_masmorra_tile(0, 6, 5) == '^');
    CHECK(fw_masmorra_tile(3, 14, 5) == 'D');
    CHECK(fw_masmorra_tile(0, 1, 4) == '.');        /* P is not a tile */
    CHECK(fw_masmorra_tile(1, 12, 4) == '.');       /* G is not a tile */
    CHECK(fw_masmorra_tile(9, 0, 0) == '.' && fw_masmorra_tile(0, -1, 0) == '.' &&
          fw_masmorra_tile(0, 0, 99) == '.');
    /* every room has a floor to enter on, except over the pit */
    for (int r = 0; r < FW_MASMORRA_ROOMS; ++r)
        CHECK(fw_masmorra_tile(r, 0, 6) == '#' && fw_masmorra_tile(r, 15, 6) == '#');
}

static void test_run_and_wall(void){
    int x0;
    start(7);
    x0 = G.x;
    ticks_held(FW_HELD_RIGHT, 20);
    CHECK(G.x > x0 + 15 * 256);                     /* ~1.125 px/tick */
    CHECK(G.facing == 1 && G.grounded);
    ticks_held(FW_HELD_LEFT, 200);                  /* back to the outer wall */
    CHECK(G.room == 0 && G.x >= 0 && G.x < 2 * 256);
    CHECK(G.hp == FW_MASMORRA_HP);                  /* jumping the spikes was not needed */
}

static void test_jump_and_land(void){
    int y0, peak;
    start(7);
    y0 = G.y;
    tick_held(FW_HELD_UP);
    peak = G.y;
    for (int i = 0; i < 60 && !G.grounded; ++i) {
        tick_held(0);
        if (G.y < peak) peak = G.y;
    }
    CHECK(G.grounded && G.y == y0);
    CHECK(y0 - peak > 15 * 256 && y0 - peak < 24 * 256);   /* ~19 px jump */
    CHECK(G.hp == FW_MASMORRA_HP);                          /* landing is soft */
}

static void test_spikes(void){
    start(7);
    /* walk right without jumping: the spikes at cols 6-7 bite */
    for (int i = 0; i < 200 && G.hp == FW_MASMORRA_HP; ++i) tick_held(FW_HELD_RIGHT);
    CHECK(G.hp == FW_MASMORRA_HP - 1);
    CHECK(G.iframes > 0);
}

static void test_ledge_grab_and_climb(void){
    start(7);
    /* falling against the room-1 ledge face (cols 9-13, row 3), holding
     * towards it: hands catch the top edge */
    G.x = (9 * 8 - 5) * 256;
    G.y = 27 * 256;
    G.vy = 256;
    G.facing = 1;
    G.grounded = false;
    tick_held(FW_HELD_RIGHT);
    CHECK(G.hanging);
    tick_held(0);
    tick_held(FW_HELD_UP);                /* climb */
    ticks_held(0, 15);
    CHECK(!G.hanging && G.grounded);
    CHECK(G.y / 256 + 12 == 8 + 3 * 8);   /* feet on the ledge top */
    /* in play: the room-1 ledge is 3 tiles above the floor -- too high to
     * land on, so a running jump at its face ends in a grab, then a climb */
    start(7);
    G.x = 7 * 8 * 256;
    ticks_held(0, 25);
    CHECK(G.grounded);
    tick_held(FW_HELD_UP | FW_HELD_RIGHT);
    for (int i = 0; i < 60 && !G.hanging && !G.grounded; ++i)
        tick_held(FW_HELD_RIGHT);
    CHECK(G.hanging);
    tick_held(0);
    tick_held(FW_HELD_UP);
    ticks_held(0, 15);
    CHECK(G.grounded && G.y / 256 + 12 == 8 + 3 * 8);   /* on the ledge */
}

static void test_hang_drop(void){
    start(7);
    G.x = (9 * 8 - 5) * 256;              /* hands on the ledge edge */
    G.y = (8 + 3 * 8 - 3) * 256;
    G.hanging = true;
    G.facing = 1;
    tick_held(FW_HELD_DOWN);
    CHECK(!G.hanging);
    ticks_held(0, 40);
    CHECK(G.grounded && G.hp == FW_MASMORRA_HP);
}

static void test_fall_damage(void){
    start(7);
    G.y = 8 * 256;                        /* dropped from the ceiling */
    G.vy = 0;
    G.grounded = false;
    ticks_held(0, 60);
    CHECK(G.grounded);
    CHECK(G.hp == FW_MASMORRA_HP - 1);
}

static void test_room_transition(void){
    start(7);
    /* run right, jumping the spikes, until room 2 */
    for (int i = 0; i < 400 && G.room == 0; ++i) {
        int col = G.x / 256 / 8;
        tick_held((uint8_t)(FW_HELD_RIGHT | (col == 4 && G.grounded ? FW_HELD_UP : 0)));
    }
    CHECK(G.room == 1);
    CHECK(G.x < 16 * 256);
    /* and back left into room 1 */
    for (int i = 0; i < 200 && G.room == 1; ++i) tick_held(FW_HELD_LEFT);
    CHECK(G.room == 0);
    CHECK(G.x > 100 * 256);
}

static void test_pit(void){
    int hp;
    start(7);
    G.room = 1;
    G.x = 4 * 8 * 256 + 2 * 256;          /* over the pit, clear of the ledge */
    G.y = 36 * 256;
    G.vy = 0;
    hp = G.hp;
    ticks_held(0, 80);
    CHECK(G.hp == hp - 1);                /* the fall hurts... */
    CHECK(G.room == 1 && G.x < 16 * 256); /* ...and he is back at the entry */
}

static void put_by_guard(void){
    /* room 2, standing 10 px left of the guard, facing it */
    G.room = 1;
    G.x = G.guard[1].x - 10 * 256;
    G.y = G.guard[1].y + 256;             /* feet level (guard is 1 px taller) */
    G.facing = 1;
    G.vx = G.vy = 0;
    ticks_held(0, 3);
}

static void test_guard_hits_unblocked(void){
    int hp;
    start(11);
    put_by_guard();
    hp = G.hp;
    for (int i = 0; i < 200 && G.hp == hp; ++i) tick_held(0);
    CHECK(G.hp == hp - 1);
}

static void test_guard_blocked(void){
    int hp;
    start(11);
    put_by_guard();
    hp = G.hp;
    ticks_held(FW_HELD_BLOCK, 200);       /* blade up: no damage gets through */
    CHECK(G.hp == hp);
}

static void test_player_kills_guard(void){
    int swings = 0;
    start(11);
    put_by_guard();
    while (G.guard[1].alive && swings < 40 && G.phase == FW_GAME_PLAYING) {
        /* stay in range, attack whenever the cooldown is done */
        if (G.guard[1].x - G.x > 12 * 256) tick_held(FW_HELD_RIGHT);
        else if (G.guard[1].x - G.x < 6 * 256) tick_held(FW_HELD_LEFT);
        else {
            tick_held(FW_HELD_ATTACK);
            ++swings;
            ticks_held(FW_HELD_BLOCK, 22);   /* guard the reply while cooling down */
        }
    }
    CHECK(!G.guard[1].alive);
    CHECK(G.phase == FW_GAME_PLAYING);
}

static void test_door_locked_then_open(void){
    start(3);
    G.room = 3;
    G.x = 14 * 8 * 256;                   /* at the door, guard still alive */
    ticks_held(0, 10);
    CHECK(G.phase == FW_GAME_PLAYING);
    G.guard[3].alive = false;
    G.guard[3].hp = 0;
    ticks_held(0, 25);
    CHECK(G.phase == FW_GAME_OVER && G.won);
    /* restart with the action button */
    {
        FwGameInput in;
        memset(&in, 0, sizeof in);
        in.p[0].action = true;
        fw_masmorra_tick(&G, &in);
    }
    CHECK(G.phase == FW_GAME_PLAYING && G.room == 0 && G.hp == FW_MASMORRA_HP);
}

static void test_timeout_and_death(void){
    start(3);
    G.time_left = 5;
    ticks_held(0, 10);
    CHECK(G.phase == FW_GAME_OVER && !G.won);
    start(3);
    G.hp = 1;
    G.x = 6 * 8 * 256;                    /* onto the spikes */
    G.y = 44 * 256;                       /* feet on the spike row */
    ticks_held(0, 30);
    CHECK(G.phase == FW_GAME_OVER && !G.won && G.hp == 0);
}

static void test_determinism_and_soak(void){
    static FwMasmorra other;
    uint32_t rng = 12345;
    start(99);
    other = G;
    for (int i = 0; i < 20000; ++i) {
        FwGameInput in;
        uint8_t held;
        rng = rng * 1664525u + 1013904223u;
        held = (uint8_t)((rng >> 24) & FW_HELD_ALL);
        memset(&in, 0, sizeof in);
        in.p[0].held = held;
        in.p[0].action = (i % 5000 == 4999);
        fw_masmorra_tick(&G, &in);
        fw_masmorra_tick(&other, &in);
        CHECK(G.x >= -8 * 256 && G.x <= 136 * 256);
        CHECK(G.hp >= 0 && G.hp <= FW_MASMORRA_HP);
        CHECK(G.room >= 0 && G.room < FW_MASMORRA_ROOMS);
        if (G.phase == FW_GAME_PLAYING && G.grounded)
            CHECK(G.y / 256 + 12 <= 64);
    }
    CHECK(memcmp(&G, &other, sizeof G) == 0);
}

/* framebuffer draw: something is drawn, nothing out of bounds (the surface
 * callback only fires in bounds; count lit pixels per room/phase), and
 * the classic look is really there -- white turban/trousers and red sash
 * on the prince, torch flames, stone, blue guard, lattice gate */
static FwRgb fb[64][128];
static void fb_pixel(void *ctx, int x, int y, FwRgb c){
    (void)ctx;
    fb[y][x] = c;
}
static int fb_count(int r, int g, int b){
    int n = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 128; ++x)
            n += fb[y][x].r == r && fb[y][x].g == g && fb[y][x].b == b;
    return n;
}
static void test_draw(void){
    FwSurface s = {NULL, 128, 64, fb_pixel, NULL};
    int lit;
    for (int room = 0; room < FW_MASMORRA_ROOMS; ++room) {
        start(5);
        G.room = room;
        memset(fb, 0, sizeof fb);
        fw_masmorra_draw(&G, &s);
        lit = 0;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 128; ++x)
                lit += (fb[y][x].r | fb[y][x].g | fb[y][x].b) != 0;
        CHECK(lit > 800);
        CHECK(fb_count(246, 242, 230) > 12);      /* white turban + trousers */
        CHECK(fb_count(204, 32, 40) >= 5);        /* red sash */
        CHECK(fb_count(255, 128, 24) > 4);        /* torch flames */
        CHECK(fb_count(104, 96, 84) > 100);       /* grey stone blocks */
        CHECK(fb_count(232, 40, 44) > 20);        /* life triangles */
        if (room > 0) CHECK(fb_count(44, 76, 168) > 12);   /* blue guard */
    }
    /* the gate: bars down while its guard lives, warm light once he falls */
    start(5);
    G.room = 3;
    memset(fb, 0, sizeof fb);
    fw_masmorra_draw(&G, &s);
    CHECK(fb_count(255, 224, 150) == 0);
    G.guard[3].alive = false;
    memset(fb, 0, sizeof fb);
    fw_masmorra_draw(&G, &s);
    CHECK(fb_count(255, 224, 150) > 20);          /* open gate glow */
    /* blocking draws the blade up in front of the prince */
    start(5);
    G.prev_held = FW_HELD_BLOCK;
    memset(fb, 0, sizeof fb);
    fw_masmorra_draw(&G, &s);
    CHECK(fb_count(228, 236, 244) > 4);           /* steel blade */
    fw_masmorra_init(&G, 128, 64, 5);     /* READY banner */
    memset(fb, 0, sizeof fb);
    fw_masmorra_draw(&G, &s);
    CHECK(fb_count(255, 204, 64) > 40);           /* gold PRINCE OF PERSIA */
    G.phase = FW_GAME_OVER;
    G.won = true;
    memset(fb, 0, sizeof fb);
    fw_masmorra_draw(&G, &s);
}

static void test_arcade_wiring(void){
    static FwArcade a;
    char st[192];
    fw_arcade_init(&a, 128, 64, 42);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(fw_arcade_message(&a, 0, "G m", 3, 0));
    CHECK(a.game == FW_ARCADE_MASMORRA && fw_arcade_active(&a));
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"masmorra\"") != NULL);
    CHECK(strstr(st, "\"hp\":5") != NULL && strstr(st, "\"room\":1") != NULL);
    CHECK(fw_arcade_message(&a, 0, "B 18", 4, 10));        /* right + attack */
    CHECK(a.player[0].held == 18);
    CHECK(!fw_arcade_message(&a, 0, "B 64", 4, 10));       /* out of range */
    CHECK(!fw_arcade_message(&a, 0, "B -1", 4, 10));
    CHECK(!fw_arcade_message(&a, 0, "B x", 3, 10));
    CHECK(a.player[0].held == 18);                          /* rejects change nothing */
    CHECK(fw_arcade_message(&a, 0, "B 2", 3, 20));         /* hold right */
    for (uint32_t now = 20; now <= 20 + 40 * FW_GAME_TICK_MS; now += FW_GAME_TICK_MS)
        fw_arcade_advance(&a, now);
    CHECK(a.masmorra.phase == FW_GAME_PLAYING);
    CHECK(a.masmorra.x > 20 * 256);                         /* he ran */
    CHECK(fw_arcade_message(&a, 0, "X", 1, 1000));
    CHECK(!fw_arcade_active(&a));
    printf("sizeof(FwMasmorra)=%zu sizeof(FwArcade)=%zu\n", sizeof(FwMasmorra), sizeof(FwArcade));
}


/* A simple scripted player must be able to finish the dungeon: run right,
 * jump the spikes and the pit ledge, climb when hanging, block the
 * guard's windup and strike in the openings. */
static void test_playthrough(void){
    fw_masmorra_init(&G, 128, 64, 2026);
    tick_held(FW_HELD_RIGHT);
    for (int i = 0; i < 9000 && G.phase == FW_GAME_PLAYING; ++i) {
        struct FwMasmorraGuard *gd = &G.guard[G.room];
        int col = G.x / 256 / 8;
        uint8_t held;
        if (G.hanging) {
            tick_held(FW_HELD_UP);
            tick_held(0);
            continue;
        }
        if (gd->alive && abs(gd->x - G.x) < 22 * 256 && abs(gd->y - G.y) < 12 * 256) {
            uint8_t dir = gd->x > G.x ? FW_HELD_RIGHT : FW_HELD_LEFT;
            if (gd->state == 2) held = FW_HELD_BLOCK;
            else if (abs(gd->x - G.x) <= 12 * 256 && !G.attack_cd) held = (uint8_t)(dir | FW_HELD_ATTACK);
            else if (abs(gd->x - G.x) > 11 * 256) held = dir;
            else held = FW_HELD_BLOCK;
            tick_held(held);
            if (held & FW_HELD_ATTACK) tick_held(FW_HELD_BLOCK);
            continue;
        }
        held = FW_HELD_RIGHT;
        if (G.grounded && ((G.room == 0 && col == 4) || (G.room == 1 && (col == 3 || col == 13)) ||
                           (G.room == 2 && col == 8) || (G.room == 3 && col == 3)))
            held = (uint8_t)(held | FW_HELD_UP);
        tick_held(held);
    }
    CHECK(G.phase == FW_GAME_OVER && G.won);
    CHECK(G.hp > 0);
}

int main(void){
    test_rooms();
    test_run_and_wall();
    test_jump_and_land();
    test_spikes();
    test_ledge_grab_and_climb();
    test_hang_drop();
    test_fall_damage();
    test_room_transition();
    test_pit();
    test_guard_hits_unblocked();
    test_guard_blocked();
    test_player_kills_guard();
    test_door_locked_then_open();
    test_timeout_and_death();
    test_determinism_and_soak();
    test_playthrough();
    test_draw();
    test_arcade_wiring();
    printf("test_masmorra: %d checks OK\n", checks);
    return 0;
}
