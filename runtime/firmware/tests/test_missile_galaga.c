/* Desktop tests for Missile Command (fw_missile) and Galaga (fw_galaga)
 * and their arcade wiring. Run: py tests/run_host_tests.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fw_arcade.h"

static int checks;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } ++checks; } while (0)

static FwMissile M;
static FwGalaga G;

static FwGameInput input0(void){
    FwGameInput in;
    memset(&in, 0, sizeof in);
    in.p[0].target = in.p[1].target = FW_GAME_NO_TARGET;
    in.p[0].aim_x = in.p[0].aim_y = in.p[1].aim_x = in.p[1].aim_y = FW_GAME_NO_TARGET;
    return in;
}
static void mtick(FwGameInput *in){ fw_missile_tick(&M, in); }
static void gtick(FwGameInput *in){ fw_galaga_tick(&G, in); }

/* ------------------------------------------------------------ Missile */

static void missile_start(uint32_t seed){
    FwGameInput in = input0();
    fw_missile_init(&M, 128, 64, seed);
    in.p[0].action = true;
    mtick(&in);
    CHECK(M.phase == FW_GAME_PLAYING);
}

static void test_missile_basics(void){
    FwGameInput in = input0();
    fw_missile_init(&M, 128, 64, 7);
    CHECK(M.phase == FW_GAME_READY && M.wave == 1 && M.score == 0);
    CHECK(fw_missile_cities_left(&M) == FW_MISSILE_CITIES);
    for (int i = 0; i < FW_MISSILE_BASES; ++i) CHECK(M.ammo[i] == FW_MISSILE_AMMO);
    CHECK(fw_missile_city_x(0) == 24 && fw_missile_base_x(1) == 64);
    /* crosshair: touch aim, then D-pad, clamped to the sky */
    in.p[0].aim_x = 30;
    in.p[0].aim_y = 20;
    mtick(&in);
    CHECK(M.cx == 30 && M.cy == 20);
    in = input0();
    in.p[0].held = FW_HELD_LEFT | FW_HELD_UP;
    mtick(&in);
    CHECK(M.cx == 28 && M.cy == 18);
    in.p[0].aim_x = 500;
    in.p[0].aim_y = -50;
    in.p[0].held = 0;
    mtick(&in);
    CHECK(M.cx == 126 && M.cy == 10);
}

static void test_missile_fire_and_chain(void){
    FwGameInput in = input0();
    missile_start(11);
    M.to_spawn = 1;                              /* no random rain in this test */
    M.spawn_in = 100000;
    /* fire at the crosshair: the centre base is nearest to x=64 */
    in.p[0].aim_x = 64;
    in.p[0].aim_y = 30;
    in.p[0].action = true;
    mtick(&in);
    CHECK(M.ammo[1] == FW_MISSILE_AMMO - 1 && M.ammo[0] == FW_MISSILE_AMMO);
    CHECK(M.shot[0].alive);
    in.p[0].action = false;
    for (int i = 0; i < 30 && !M.boom[0].alive; ++i) mtick(&in);
    CHECK(M.boom[0].alive && M.boom[0].x == 64 * 256 && M.boom[0].y == 30 * 256);
    /* an enemy missile flying into the fireball bursts and chains */
    M.enemy[0].alive = 1;
    M.enemy[0].x = 66 * 256;
    M.enemy[0].y = 30 * 256;
    M.enemy[0].vx = 0;
    M.enemy[0].vy = 30;
    M.enemy[0].target = 0;
    mtick(&in);
    CHECK(!M.enemy[0].alive);
    CHECK(M.score == 25);                        /* wave 1 multiplier */
    CHECK(M.boom[1].alive);                      /* the chain fireball */
}

static void test_missile_ground_hit_and_wave(void){
    FwGameInput in = input0();
    missile_start(3);
    M.to_spawn = 1;
    M.spawn_in = 100000;
    /* a missile about to land on city 0 destroys it */
    M.enemy[0].alive = 1;
    M.enemy[0].x = fw_missile_city_x(0) * 256;
    M.enemy[0].y = 58 * 256;
    M.enemy[0].vy = 256;
    M.enemy[0].target = 0;
    mtick(&in);
    CHECK(M.city[0] == 0 && fw_missile_cities_left(&M) == 5);
    /* and one on the left base silences it for the wave */
    M.enemy[0].alive = 1;
    M.enemy[0].x = fw_missile_base_x(0) * 256;
    M.enemy[0].y = 58 * 256;
    M.enemy[0].target = FW_MISSILE_CITIES + 0;
    mtick(&in);
    CHECK(M.ammo[0] == -1);
    /* let the fireballs die: the wave ends with a bonus and refills */
    M.to_spawn = 0;
    for (int i = 0; i < 200 && M.wave == 1; ++i) mtick(&in);
    CHECK(M.wave == 2 && M.phase == FW_GAME_READY);
    CHECK(M.score == 5 * 100 + 2 * FW_MISSILE_AMMO * 5);
    CHECK(M.ammo[0] == FW_MISSILE_AMMO);         /* bases rebuilt */
    CHECK(M.city[0] == 0);                       /* cities are not */
}

static void test_missile_game_over(void){
    FwGameInput in = input0();
    missile_start(5);
    M.to_spawn = 0;
    for (int i = 0; i < FW_MISSILE_CITIES; ++i) M.city[i] = 0;
    mtick(&in);
    CHECK(M.phase == FW_GAME_OVER);
    in.p[0].action = true;                       /* restart */
    mtick(&in);
    CHECK(M.phase == FW_GAME_READY && fw_missile_cities_left(&M) == FW_MISSILE_CITIES);
}

/* An automatic defender: aim at the lowest missile, fire when able.
 * It must score, survive into later waves, and keep every invariant. */
static void test_missile_soak(void){
    FwGameInput in;
    missile_start(2026);
    for (int t = 0; t < 30000 && M.phase != FW_GAME_OVER; ++t) {
        int best = -1;
        in = input0();
        for (int i = 0; i < FW_MISSILE_ENEMIES; ++i)
            if (M.enemy[i].alive && (best < 0 || M.enemy[i].y > M.enemy[best].y)) best = i;
        if (best >= 0) {
            int covered = 0;
            in.p[0].aim_x = (int16_t)(M.enemy[best].x / 256);
            in.p[0].aim_y = (int16_t)(M.enemy[best].y / 256 + 5);
            for (int i = 0; i < FW_MISSILE_SHOTS; ++i)
                covered += M.shot[i].alive &&
                           abs(M.shot[i].tx / 256 - in.p[0].aim_x) < 14 &&
                           abs(M.shot[i].ty / 256 - in.p[0].aim_y) < 14;
            for (int i = 0; i < FW_MISSILE_BOOMS; ++i)
                covered += M.boom[i].alive &&
                           abs(M.boom[i].x / 256 - in.p[0].aim_x) < 14 &&
                           abs(M.boom[i].y / 256 - in.p[0].aim_y) < 14;
            in.p[0].action = M.fire_cd == 0 && !covered;
        }
        if (M.phase == FW_GAME_READY) in.p[0].action = true;
        mtick(&in);
        CHECK(M.cx >= 1 && M.cx <= 126 && M.cy >= 10 && M.cy <= 56);
        for (int i = 0; i < FW_MISSILE_BASES; ++i)
            CHECK(M.ammo[i] >= -1 && M.ammo[i] <= FW_MISSILE_AMMO);
        CHECK(fw_missile_cities_left(&M) <= FW_MISSILE_CITIES);
    }
    CHECK(M.score > 500);
    CHECK(M.wave >= 3);
    printf("missile soak: score=%lu wave=%d cities=%d phase=%d\n",
           (unsigned long)M.score, M.wave, fw_missile_cities_left(&M), (int)M.phase);
}

static void test_missile_determinism(void){
    static FwMissile other;
    FwGameInput in = input0();
    missile_start(99);
    other = M;
    for (int t = 0; t < 3000; ++t) {
        in.p[0].aim_x = (int16_t)((t * 37) % 128);
        in.p[0].aim_y = (int16_t)(12 + (t * 13) % 40);
        in.p[0].action = t % 11 == 0;
        fw_missile_tick(&M, &in);
        fw_missile_tick(&other, &in);
    }
    CHECK(memcmp(&M, &other, sizeof M) == 0);
}

/* ------------------------------------------------------------ Galaga */

static void galaga_start(uint32_t seed){
    FwGameInput in = input0();
    fw_galaga_init(&G, 128, 64, seed);
    in.p[0].action = true;
    gtick(&in);
    CHECK(G.phase == FW_GAME_PLAYING);
}

static void galaga_formation(uint32_t seed){
    FwGameInput in = input0();
    int t;
    galaga_start(seed);
    G.invuln = 100000;                           /* setups are not about dying */
    for (t = 0; t < 600; ++t) {
        int formed = 0;
        for (int i = 0; i < FW_GALAGA_ENEMIES; ++i)
            formed += G.enemy[i].state == FW_GALAGA_FORMATION;
        if (formed == FW_GALAGA_ENEMIES) break;
        gtick(&in);
    }
    CHECK(t < 600);                              /* everyone swooped in */
    CHECK(fw_galaga_left(&G) == FW_GALAGA_ENEMIES);
}

static void test_galaga_basics(void){
    FwGameInput in = input0();
    fw_galaga_init(&G, 128, 64, 7);
    CHECK(G.phase == FW_GAME_READY && G.lives == FW_GALAGA_LIVES && G.wave == 1);
    CHECK(fw_galaga_left(&G) == FW_GALAGA_ENEMIES);
    CHECK(G.enemy[0].hp == 2 && G.enemy[FW_GALAGA_COLS].hp == 1);   /* boss, butterfly */
    /* ship: drag target, held direction, clamped */
    in.p[0].target = 20;
    for (int i = 0; i < 30; ++i) gtick(&in);
    CHECK(G.ship_x == 20 * 256);
    in = input0();
    in.p[0].held = FW_HELD_RIGHT;
    gtick(&in);
    CHECK(G.ship_x == 22 * 256);
    in.p[0].target = 0;
    for (int i = 0; i < 60; ++i) gtick(&in);
    CHECK(G.ship_x == 5 * 256);                  /* clamped at the edge */
}

static void test_galaga_shooting(void){
    FwGameInput in = input0();
    int bee = 3 * FW_GALAGA_COLS + 3, boss = 3;
    galaga_formation(11);
    G.dive_in = 100000;                          /* nobody dives in this test */
    /* park under a bee and shoot it down */
    in.p[0].target = (int16_t)(G.enemy[bee].x / 256);
    for (int i = 0; i < 40; ++i) gtick(&in);
    in.p[0].action = true;
    gtick(&in);
    CHECK(G.shot[0].alive || G.shot[1].alive);
    in.p[0].action = false;
    for (int i = 0; i < 60 && G.enemy[bee].state != FW_GALAGA_DEAD; ++i) {
        in.p[0].target = (int16_t)(G.enemy[bee].x / 256);
        gtick(&in);
    }
    CHECK(G.enemy[bee].state == FW_GALAGA_DEAD);
    CHECK(G.score >= 50);
    /* a boss takes two hits */
    G.enemy[boss].x = G.ship_x;
    G.enemy[boss].y = 40 * 256;
    G.enemy[boss].state = FW_GALAGA_DIVE;
    G.enemy[boss].vy = 0;
    in = input0();
    in.p[0].held = FW_HELD_ATTACK;
    for (int i = 0; i < 120 && G.enemy[boss].state != FW_GALAGA_DEAD; ++i) {
        G.enemy[boss].x = G.ship_x;              /* keep it in the line of fire */
        G.enemy[boss].y = 40 * 256;
        gtick(&in);
    }
    CHECK(G.enemy[boss].state == FW_GALAGA_DEAD);
    CHECK(G.score >= 50 + 400);                  /* diving boss */
}

static void test_galaga_dive_and_death(void){
    FwGameInput in = input0();
    int diver = -1, t;
    galaga_formation(13);
    G.dive_in = 1;                               /* send a diver now */
    for (t = 0; t < 400 && diver < 0; ++t) {
        gtick(&in);
        for (int i = 0; i < FW_GALAGA_ENEMIES; ++i)
            if (G.enemy[i].state == FW_GALAGA_DIVE) diver = i;
    }
    CHECK(diver >= 0);
    /* it comes down past the ship line and rejoins (or is still out) */
    for (t = 0; t < 600 && G.enemy[diver].state == FW_GALAGA_DIVE; ++t) gtick(&in);
    CHECK(G.enemy[diver].state == FW_GALAGA_RETURN ||
          G.enemy[diver].state == FW_GALAGA_FORMATION ||
          G.enemy[diver].state == FW_GALAGA_DEAD);
    /* an enemy bullet on the ship costs a life; the ship comes back */
    G.lives = FW_GALAGA_LIVES;
    G.invuln = 0;
    G.ship_wait = 0;
    G.ebullet[0].alive = 1;
    G.ebullet[0].x = G.ship_x;
    G.ebullet[0].y = 58 * 256;
    G.ebullet[0].vx = G.ebullet[0].vy = 0;
    gtick(&in);
    CHECK(G.lives == FW_GALAGA_LIVES - 1 && G.ship_wait > 0);
    for (t = 0; t < 200 && G.ship_wait > 0; ++t) gtick(&in);
    CHECK(G.ship_wait == 0 && G.invuln > 0);
    /* last life lost: game over, then restart */
    G.lives = 1;
    G.invuln = 0;
    G.ebullet[0].alive = 1;
    G.ebullet[0].x = G.ship_x;
    G.ebullet[0].y = 58 * 256;
    G.ebullet[0].vx = G.ebullet[0].vy = 0;
    gtick(&in);
    CHECK(G.phase == FW_GAME_OVER && G.lives == 0);
    in.p[0].action = true;
    gtick(&in);
    CHECK(G.phase == FW_GAME_READY && G.lives == FW_GALAGA_LIVES && G.wave == 1);
}

static void test_galaga_wave_clear(void){
    FwGameInput in = input0();
    galaga_formation(17);
    for (int i = 0; i < FW_GALAGA_ENEMIES; ++i) G.enemy[i].state = FW_GALAGA_DEAD;
    gtick(&in);
    CHECK(G.wave == 2 && G.phase == FW_GAME_READY);
    CHECK(fw_galaga_left(&G) == FW_GALAGA_ENEMIES);
}

/* An automatic pilot: track the lowest enemy and hold fire. */
static void test_galaga_soak(void){
    FwGameInput in;
    galaga_start(2026);
    for (int t = 0; t < 30000 && G.phase != FW_GAME_OVER; ++t) {
        int best = -1;
        in = input0();
        for (int i = 0; i < FW_GALAGA_ENEMIES; ++i)
            if (G.enemy[i].state != FW_GALAGA_DEAD &&
                !(G.enemy[i].state == FW_GALAGA_ENTER && G.enemy[i].t < 0) &&
                (best < 0 || G.enemy[i].y > G.enemy[best].y))
                best = i;
        if (best >= 0) in.p[0].target = (int16_t)(G.enemy[best].x / 256);
        in.p[0].held = FW_HELD_ATTACK;
        if (G.phase == FW_GAME_READY) in.p[0].action = true;
        gtick(&in);
        CHECK(G.ship_x >= 5 * 256 && G.ship_x <= 123 * 256);
        CHECK(fw_galaga_left(&G) <= FW_GALAGA_ENEMIES);
        CHECK(G.lives >= 0 && G.lives <= FW_GALAGA_LIVES + 2);
    }
    CHECK(G.score > 1000);
    printf("galaga soak: score=%lu wave=%d lives=%d left=%d phase=%d\n",
           (unsigned long)G.score, G.wave, G.lives, fw_galaga_left(&G), (int)G.phase);
}

static void test_galaga_determinism(void){
    static FwGalaga other;
    FwGameInput in = input0();
    galaga_start(99);
    other = G;
    for (int t = 0; t < 3000; ++t) {
        in.p[0].target = (int16_t)((t * 29) % 128);
        in.p[0].held = t % 3 ? FW_HELD_ATTACK : 0;
        fw_galaga_tick(&G, &in);
        fw_galaga_tick(&other, &in);
    }
    CHECK(memcmp(&G, &other, sizeof G) == 0);
}

/* ------------------------------------------------------------ draw + arcade */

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
    FwGameInput in = input0();
    missile_start(5);
    for (int i = 0; i < 300; ++i) mtick(&in);    /* missiles in flight */
    memset(fb, 0, sizeof fb);
    fw_missile_draw(&M, &s);
    CHECK(fb_count(0, 200, 255) > 50);           /* cities */
    CHECK(fb_count(255, 60, 60) > 10);           /* enemy trails */
    CHECK(fb_count(120, 80, 0) > 300);           /* ground */
    galaga_formation(5);
    G.invuln = 0;                                /* else the ship blinks out */
    memset(fb, 0, sizeof fb);
    fw_galaga_draw(&G, &s);
    CHECK(fb_count(0, 220, 120) > 20);           /* bosses */
    CHECK(fb_count(60, 140, 255) > 20);          /* bees */
    CHECK(fb_count(255, 255, 255) > 10);         /* ship */
}

static void test_arcade_wiring(void){
    static FwArcade a;
    char st[192];
    fw_arcade_init(&a, 128, 64, 42);
    CHECK(fw_arcade_join(&a, 0) == 0);
    CHECK(fw_arcade_message(&a, 0, "G r", 3, 0));
    CHECK(a.game == FW_ARCADE_MISSILE && fw_arcade_active(&a));
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"missile\"") != NULL);
    CHECK(strstr(st, "\"cities\":6") != NULL && strstr(st, "\"wave\":1") != NULL);
    CHECK(fw_arcade_message(&a, 0, "P 40 25", 7, 10));
    CHECK(a.player[0].aim_x == 40 && a.player[0].aim_y == 25);
    CHECK(!fw_arcade_message(&a, 0, "P 40", 4, 10));
    CHECK(!fw_arcade_message(&a, 0, "P -1 5", 6, 10));
    CHECK(!fw_arcade_message(&a, 0, "P 5 x", 5, 10));
    CHECK(!fw_arcade_message(&a, 0, "P 5 5 5", 7, 10));
    CHECK(a.player[0].aim_x == 40);              /* rejects change nothing */
    CHECK(fw_arcade_message(&a, 0, "A", 1, 20)); /* start the wave */
    for (uint32_t now = 20; now <= 20 + 40 * FW_GAME_TICK_MS; now += FW_GAME_TICK_MS)
        fw_arcade_advance(&a, now);
    CHECK(a.missile.phase == FW_GAME_PLAYING);
    CHECK(a.missile.cx == 40 && a.missile.cy == 25);
    CHECK(fw_arcade_message(&a, 0, "G g", 3, 2000));
    CHECK(a.game == FW_ARCADE_GALAGA);
    fw_arcade_status(&a, 0, st, sizeof st);
    CHECK(strstr(st, "\"game\":\"galaga\"") != NULL);
    CHECK(strstr(st, "\"lives\":3") != NULL && strstr(st, "\"wave\":1") != NULL);
    CHECK(fw_arcade_message(&a, 0, "T 30", 4, 2010));
    CHECK(fw_arcade_message(&a, 0, "B 16", 4, 2020));    /* hold fire */
    for (uint32_t now = 2020; now <= 2020 + 80 * FW_GAME_TICK_MS; now += FW_GAME_TICK_MS)
        fw_arcade_advance(&a, now);
    CHECK(a.galaga.phase == FW_GAME_PLAYING);
    CHECK(a.galaga.ship_x < 64 * 256);           /* moved towards the drag */
    CHECK(fw_arcade_message(&a, 0, "X", 1, 5000));
    CHECK(!fw_arcade_active(&a));
    printf("sizeof(FwMissile)=%zu sizeof(FwGalaga)=%zu sizeof(FwArcade)=%zu\n",
           sizeof(FwMissile), sizeof(FwGalaga), sizeof(FwArcade));
}

int main(void){
    test_missile_basics();
    test_missile_fire_and_chain();
    test_missile_ground_hit_and_wave();
    test_missile_game_over();
    test_missile_soak();
    test_missile_determinism();
    test_galaga_basics();
    test_galaga_shooting();
    test_galaga_dive_and_death();
    test_galaga_wave_clear();
    test_galaga_soak();
    test_galaga_determinism();
    test_draw();
    test_arcade_wiring();
    printf("ok test_missile_galaga: %d checks\n", checks);
    return 0;
}
