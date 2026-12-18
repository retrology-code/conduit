/* Conduit scene: screen sequencing (grow → hold → staggered fade → turn 9.73° → new screen),
 * fade-in of new pieces, palette. Mirrors PipeRenderer.swift's timing. MIT licence. */
#include "conduit.h"
#include <stdlib.h>
#include <string.h>

const unsigned long conduit_palette[16] = {
    0xC8553DUL, 0xE0A458UL, 0x2E86ABUL, 0x5B8E7DUL, 0xF4D35EUL, 0x8E5572UL, 0x3D5A80UL, 0xB56B45UL,
    0x98C1D9UL, 0x6A994EUL, 0xD1495BUL, 0xEDAE49UL, 0x00798CUL, 0x9A8C98UL, 0xC9ADA7UL, 0x4F6D7AUL,
};
const float conduit_brass_rgb[3] = { 0.80f, 0.62f, 0.28f };
const float conduit_bg_top[3] = { 0.10f, 0.12f, 0.16f };
const float conduit_bg_bottom[3] = { 0.02f, 0.02f, 0.04f };

#define FADE_IN 0.12
#define HOLD_MIN 1.2
#define HOLD_JITTER 0.9
#define FADE_OUT 0.35
#define SCREEN_GAP 2.6
#define YAW_STEP 9.73f   /* spec §7: 9.7316° per screen */

typedef struct {
    cmesh body, brass;
    int material;
    double born, fade_at;   /* fade_at < 0: not fading */
} sitem;

struct cscene {
    cconfig cfg;
    double aspect, now, step_acc, end_at;
    int nx, ny, nz, cycle, ending;
    cscreen *screen;
    sitem *items;
    int nitems, cap;
    float yaw;
    unsigned long long rng;
    unsigned long gen;
};

static double frand(cscene *s)
{
    unsigned long long z;
    s->rng += 0x9E3779B97F4A7C15ULL;
    z = s->rng;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return (double)(z >> 11) / 9007199254740992.0;
}

static void clear_items(cscene *s)
{
    int i;
    for (i = 0; i < s->nitems; i++) { conduit_mesh_free(&s->items[i].body); conduit_mesh_free(&s->items[i].brass); }
    s->nitems = 0;
    s->gen++;
}

static void new_screen(cscene *s)
{
    unsigned long hi = (unsigned long)(frand(s) * 4294967295.0), lo = (unsigned long)(frand(s) * 4294967295.0);
    conduit_screen_free(s->screen);
    conduit_grid_for_aspect(s->aspect, &s->nx, &s->ny, &s->nz);
    s->screen = conduit_screen_new(s->nx, s->ny, s->nz, &s->cfg, s->cycle++, hi, lo);
    if (s->cfg.rules == CR_CLASSIC) s->nx = s->ny = s->nz = 15;
    s->ending = 0;
    s->step_acc = 0;
}

cscene *conduit_scene_new(const cconfig *cfg, double aspect, unsigned long seed)
{
    cscene *s = (cscene *)calloc(1, sizeof *s);
    if (!s) return 0;
    s->cfg = *cfg;
    s->aspect = aspect > 0 ? aspect : 1.6;
    s->rng = (unsigned long long)seed * 0x2545F4914F6CDD1DULL + 1;
    new_screen(s);
    return s;
}

void conduit_scene_free(cscene *s)
{
    if (!s) return;
    clear_items(s);
    free(s->items);
    conduit_screen_free(s->screen);
    free(s);
}

void conduit_scene_set_aspect(cscene *s, double aspect) { if (aspect > 0) s->aspect = aspect; }

static void add_event(cscene *s, const cevent *e)
{
    sitem *it;
    if (s->nitems == s->cap) {
        int nc = s->cap ? s->cap * 2 : 256;
        sitem *ni = (sitem *)realloc(s->items, (size_t)nc * sizeof(sitem));
        if (!ni) return;
        s->items = ni; s->cap = nc;
    }
    it = &s->items[s->nitems];
    conduit_mesh_init(&it->body);
    conduit_mesh_init(&it->brass);
    conduit_piece_geometry(e, s->nx, s->ny, s->nz, &it->body, &it->brass);
    it->material = e->material;
    it->born = s->now;
    it->fade_at = -1;
    s->nitems++;
    s->gen++;
}

void conduit_scene_tick(cscene *s, double dt)
{
    double sps = s->cfg.steps_per_second > 0 ? s->cfg.steps_per_second : 24;
    int guard = 0;
    if (dt < 0) dt = 0;
    if (dt > 0.5) dt = 0.5;          /* after a stall, don't burst */
    s->now += dt;
    if (s->ending) {
        if (s->now >= s->end_at) {
            clear_items(s);
            s->yaw += YAW_STEP;
            if (s->yaw >= 360.0f) s->yaw -= 360.0f;
            new_screen(s);
        }
        return;
    }
    s->step_acc += dt * sps;
    while (s->step_acc >= 1.0 && guard++ < 8) {
        cevent ev[64];
        int n, i;
        s->step_acc -= 1.0;
        n = conduit_screen_step(s->screen, ev, 64);
        for (i = 0; i < n; i++) add_event(s, &ev[i]);
        if (conduit_screen_finished(s->screen)) {
            s->ending = 1;
            s->end_at = s->now + SCREEN_GAP;
            for (i = 0; i < s->nitems; i++) s->items[i].fade_at = s->now + HOLD_MIN + frand(s) * HOLD_JITTER;
            break;
        }
    }
    if (s->step_acc > 1.0) s->step_acc = 1.0;
}

int conduit_scene_item_count(const cscene *s) { return s->nitems; }

void conduit_scene_item(const cscene *s, int i, citem *out)
{
    const sitem *it = &s->items[i];
    unsigned long c = conduit_palette[it->material & 15];
    double a = (s->now - it->born) / FADE_IN;
    if (a > 1) a = 1;
    if (it->fade_at >= 0 && s->now > it->fade_at) {
        double f = 1 - (s->now - it->fade_at) / FADE_OUT;
        if (f < a) a = f;
    }
    if (a < 0) a = 0;
    out->v = it->body.v; out->count = it->body.count;
    out->bv = it->brass.v; out->bcount = it->brass.count;
    out->r = ((c >> 16) & 255) / 255.0f;
    out->g = ((c >> 8) & 255) / 255.0f;
    out->b = (c & 255) / 255.0f;
    out->alpha = (float)a;
}

float conduit_scene_world_yaw(const cscene *s) { return s->yaw; }
float conduit_scene_eye_distance(void) { return 75.0f; }
float conduit_scene_fovy(void) { return 90.0f; }
unsigned long conduit_scene_generation(const cscene *s) { return s->gen; }
