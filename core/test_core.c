/* Core tests: the same properties EngineTests.swift checks, plus geometry and scene sanity.
 * Build: cc -std=c99 -O2 -Wall core/engine.c core/geometry.c core/scene.c core/test_core.c -lm */
#include "conduit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { int x, y, z; } node;

static int run_screen(const cconfig *cfg, unsigned long seed, int *joints, int *pieces, int *starts)
{
    cscreen *s = conduit_screen_new(15, 9, 15, cfg, 0, seed, seed * 7 + 1);
    cevent ev[64];
    static unsigned char seen[15 * 15 * 15];
    int steps = 0, i, n, ok = 1;
    memset(seen, 0, sizeof seen);
    while (!conduit_screen_finished(s) && steps < 20000) {
        n = conduit_screen_step(s, ev, 64);
        for (i = 0; i < n; i++) {
            pieces[ev[i].kind]++;
            if (ev[i].kind == CP_TURN) joints[ev[i].joint]++;
            if (ev[i].kind == CP_START) (*starts)++;
            /* each node is drawn as a non-end piece at most once */
            if (ev[i].kind != CP_END) {
                int k = (ev[i].z * 15 + ev[i].y) * 15 + ev[i].x;
                if (seen[k]) ok = 0;
                seen[k] = 1;
            }
            if (ev[i].kind == CP_TURN && ev[i].din / 2 == ev[i].dout / 2) ok = 0;   /* no U-turns */
        }
        steps++;
    }
    CHECK(conduit_screen_finished(s), "screen never finished (seed %lu)", seed);
    conduit_screen_free(s);
    return ok;
}

int main(void)
{
    cconfig cfg;
    int joints[4] = {0}, pieces[4] = {0}, starts = 0;
    unsigned long seed;
    int ok = 1;

    conduit_default_config(&cfg);
    for (seed = 1; seed <= 200; seed++) ok &= run_screen(&cfg, seed, joints, pieces, &starts);
    CHECK(ok, "a node was revisited or a pipe U-turned (NT4)");
    CHECK(starts >= 200 * 5, "too few pipes started: %d", starts);
    CHECK(joints[CJ_BALL] > 0 && joints[CJ_ELBOW] > joints[CJ_BALL], "NT4 mixed: elbow %d ball %d", joints[CJ_ELBOW], joints[CJ_BALL]);
    { double r = (double)joints[CJ_BALL] / (joints[CJ_BALL] + joints[CJ_ELBOW]);
      CHECK(fabs(r - 1.0 / 3) < 0.03, "NT4 ball share %.3f, want ~0.333", r); }

    /* Classic rules: 50/50 ball/elbow, 5 pipes, centre start. */
    memset(joints, 0, sizeof joints); starts = 0;
    cfg.rules = CR_CLASSIC;
    ok = 1;
    for (seed = 1; seed <= 200; seed++) ok &= run_screen(&cfg, seed, joints, pieces, &starts);
    CHECK(ok, "classic revisit/U-turn");
    { double r = (double)joints[CJ_BALL] / (joints[CJ_BALL] + joints[CJ_ELBOW]);
      CHECK(fabs(r - 0.5) < 0.03, "classic ball share %.3f, want ~0.5", r); }
    {
        cscreen *s = conduit_screen_new(1, 1, 1, &cfg, 0, 9, 9);
        cevent ev[8];
        int n = conduit_screen_step(s, ev, 8);
        CHECK(n == 1 && ev[0].kind == CP_START && ev[0].x == 7 && ev[0].y == 7 && ev[0].z == 7,
              "classic first pipe should start at the 15^3 centre");
        conduit_screen_free(s);
    }

    /* Rare joint at high odds shows up. */
    conduit_default_config(&cfg);
    cfg.rarity_odds = 5; cfg.rare = CRJ_BOTH;
    memset(joints, 0, sizeof joints); starts = 0;
    for (seed = 1; seed <= 50; seed++) run_screen(&cfg, seed, joints, pieces, &starts);
    CHECK(joints[CJ_TEAPOT] > 0 && joints[CJ_VALVE] > 0, "rare joints: teapot %d valve %d", joints[CJ_TEAPOT], joints[CJ_VALVE]);

    /* Same seed, same run. */
    {
        cscreen *a, *b;
        cevent ea[64], eb[64];
        int same = 1, na, nb, k;
        conduit_default_config(&cfg);
        a = conduit_screen_new(15, 9, 15, &cfg, 0, 42, 43);
        b = conduit_screen_new(15, 9, 15, &cfg, 0, 42, 43);
        while (!conduit_screen_finished(a)) {
            na = conduit_screen_step(a, ea, 64); nb = conduit_screen_step(b, eb, 64);
            if (na != nb) { same = 0; break; }
            for (k = 0; k < na; k++) if (memcmp(&ea[k], &eb[k], sizeof ea[k])) same = 0;
        }
        CHECK(same, "same seed diverged");
        conduit_screen_free(a); conduit_screen_free(b);
    }

    /* Geometry: every piece kind produces whole triangles with unit normals. */
    {
        cevent e;
        cmesh m, br;
        int k, j, bad = 0;
        memset(&e, 0, sizeof e);
        e.x = 7; e.y = 4; e.z = 7;
        for (k = 0; k < 7; k++) {
            conduit_mesh_init(&m); conduit_mesh_init(&br);
            e.kind = k < 4 ? (cpiece_kind)k : CP_TURN;
            e.din = CD_PX; e.dout = (k == 1) ? CD_PX : CD_PY;
            e.joint = k == 2 ? CJ_ELBOW : k == 4 ? CJ_BALL : k == 5 ? CJ_TEAPOT : CJ_VALVE;
            conduit_piece_geometry(&e, 15, 9, 15, &m, &br);
            CHECK(m.count > 0 && m.count % 3 == 0, "piece kind %d: %d verts", k, m.count);
            for (j = 0; j < m.count; j++) {
                const float *v = m.v + j * 6;
                float l = v[3] * v[3] + v[4] * v[4] + v[5] * v[5];
                if (fabs(l - 1) > 1e-3) bad++;
            }
            if (k == 6) CHECK(br.count > 0, "valve has no brass");
            conduit_mesh_free(&m); conduit_mesh_free(&br);
        }
        CHECK(bad == 0, "%d non-unit normals", bad);
    }

    /* Scene: runs several screens, yaw advances, items fade and clear. */
    {
        cscene *sc;
        int t, screens = 0;
        float last = 0;
        conduit_default_config(&cfg);
        cfg.steps_per_second = 200;
        sc = conduit_scene_new(&cfg, 16.0 / 9.0, 1);
        for (t = 0; t < 60 * 120; t++) {
            conduit_scene_tick(sc, 1.0 / 60);
            if (conduit_scene_world_yaw(sc) != last) { screens++; last = conduit_scene_world_yaw(sc); }
        }
        CHECK(screens >= 3, "only %d screens in 120 s", screens);
        printf("scene: %d screens in 120 s at 200 steps/s, %d items now\n", screens, conduit_scene_item_count(sc));
        conduit_scene_free(sc);
    }

    printf("NT4 pieces: start %d straight %d turn %d end %d\n", pieces[0], pieces[1], pieces[2], pieces[3]);
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
