/* Conduit growth engine, ported from mac/Conduit/Sources/ConduitCore/PipeEngine.swift.
 * Rules: docs/SPEC.md §4–§7 (NT 4.0) and §13 (NT 3.51). MIT licence. */
#include "conduit.h"
#include <stdlib.h>
#include <string.h>

#define MAX_PIPES 32

typedef struct {
    int id, hx, hy, hz, dir, weight, material, alive;
} cpipe;

struct cscreen {
    int nx, ny, nz;
    unsigned char *taken;
    cpipe pipes[MAX_PIPES];
    int npipes, total, drawn, chase, lead, next_id;
    cjoint_mode joint;
    cconfig cfg;
    unsigned long long rng;
};

static const int DV[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };

/* SplitMix64: small, seedable, the same everywhere (OpenWatcom supports long long). */
static unsigned long long next64(cscreen *s)
{
    unsigned long long z;
    s->rng += 0x9E3779B97F4A7C15ULL;
    z = s->rng;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/* Uniform integer in [0, n), unbiased by rejection. */
static int rnd(cscreen *s, int n)
{
    unsigned long long lim, r;
    if (n <= 1) return 0;
    lim = (0xFFFFFFFFFFFFFFFFULL / (unsigned long long)n) * (unsigned long long)n;
    do { r = next64(s); } while (r >= lim);
    return (int)(r % (unsigned long long)n);
}

static int in_grid(const cscreen *s, int x, int y, int z)
{
    return x >= 0 && y >= 0 && z >= 0 && x < s->nx && y < s->ny && z < s->nz;
}

static int idx(const cscreen *s, int x, int y, int z) { return (z * s->ny + y) * s->nx + x; }

static int is_free(const cscreen *s, int x, int y, int z)
{
    return in_grid(s, x, y, z) && !s->taken[idx(s, x, y, z)];
}

static int free_dir(const cscreen *s, const cpipe *p, int d)
{
    return is_free(s, p->hx + DV[d][0], p->hy + DV[d][1], p->hz + DV[d][2]);
}

static void occupy(cscreen *s, int x, int y, int z)
{
    if (in_grid(s, x, y, z)) s->taken[idx(s, x, y, z)] = 1;
}

void conduit_grid_for_aspect(double aspect, int *nx, int *ny, int *nz)
{
    const int n = 15;   /* grid base 16, spec §4 */
    if (aspect >= 1.0) { *nx = n; *ny = (int)(n / aspect); *nz = n; }
    else { *nx = (int)(n * aspect); *ny = n; *nz = n; }
    if (*nx < 1) *nx = 1;
    if (*ny < 1) *ny = 1;
}

static int random_free(cscreen *s, int *x, int *y, int *z)
{
    int k, n = s->nx * s->ny * s->nz, off;
    for (k = 0; k < 64; k++) {
        int a = rnd(s, s->nx), b = rnd(s, s->ny), c = rnd(s, s->nz);
        if (is_free(s, a, b, c)) { *x = a; *y = b; *z = c; return 1; }
    }
    off = rnd(s, n);
    for (k = 0; k < n; k++) {
        int i = (k + off) % n;
        if (!s->taken[i]) { *x = i % s->nx; *y = (i / s->nx) % s->ny; *z = i / (s->nx * s->ny); return 1; }
    }
    return 0;
}

static int spawn(cscreen *s, int fixed, int fx, int fy, int fz)
{
    cpipe *p;
    int x, y, z;
    if (s->npipes >= MAX_PIPES) return 0;
    if (fixed && is_free(s, fx, fy, fz)) { x = fx; y = fy; z = fz; }
    else if (!random_free(s, &x, &y, &z)) { s->total = s->drawn; return 0; }
    occupy(s, x, y, z);
    p = &s->pipes[s->npipes++];
    p->id = s->next_id++;
    p->hx = x; p->hy = y; p->hz = z;
    p->dir = CD_NONE;
    /* Straightness weight, spec §5: 95% get 0–3, 5% get 25–100. */
    p->weight = rnd(s, 20) == 0 ? 25 + rnd(s, 76) : rnd(s, 4);
    p->material = rnd(s, 16);
    p->alive = 1;
    s->drawn++;
    return 1;
}

void conduit_default_config(cconfig *c)
{
    memset(c, 0, sizeof *c);
    c->multiple = 1;
    c->max_at_once = 5;
    c->joints = CM_MIXED;
    c->rules = CR_NT4;
    c->rarity_odds = 1000;
    c->rare = CRJ_TEAPOT;
    c->steps_per_second = 24.0f;
}

cscreen *conduit_screen_new(int nx, int ny, int nz, const cconfig *cfg, int cycle_index,
                            unsigned long seed_hi, unsigned long seed_lo)
{
    cscreen *s = (cscreen *)calloc(1, sizeof *s);
    int i, at_once;
    if (!s) return 0;
    s->cfg = *cfg;
    if (cfg->rules == CR_CLASSIC) { nx = ny = nz = 15; }   /* spec §13: fixed 15³ */
    s->nx = nx < 1 ? 1 : nx; s->ny = ny < 1 ? 1 : ny; s->nz = nz < 1 ? 1 : nz;
    s->taken = (unsigned char *)calloc((size_t)(s->nx * s->ny * s->nz), 1);
    if (!s->taken) { free(s); return 0; }
    s->rng = ((unsigned long long)seed_hi << 32) ^ (unsigned long long)seed_lo;
    s->lead = -1;
    if (cfg->joints == CM_CYCLE) {
        static const cjoint_mode cyc[3] = { CM_ELBOW, CM_BALL, CM_MIXED };
        s->joint = cyc[(cycle_index % 3 + 3) % 3];
    } else s->joint = cfg->joints;

    if (cfg->rules == CR_CLASSIC) {
        /* One pipe at a time, 5 a screen, the first from the grid centre. */
        s->total = 5;
        spawn(s, 1, s->nx / 2, s->ny / 2, s->nz / 2);
        return s;
    }
    /* Spec §7: 5 pipes a screen, ×1.5 with multiple pipes; 2…max grow at once. */
    s->total = cfg->multiple ? 7 : 5;
    if (cfg->multiple) {
        int hi = cfg->max_at_once < 2 ? 2 : cfg->max_at_once;
        at_once = 2 + rnd(s, hi - 1);
        if (at_once > s->total) at_once = s->total;
    } else at_once = 1;
    s->chase = at_once > 1 && rnd(s, 5) == 0;
    for (i = 0; i < at_once; i++) if (!spawn(s, 0, 0, 0, 0)) break;
    if (s->chase && s->npipes > 0) s->lead = s->pipes[0].id;
    return s;
}

void conduit_screen_free(cscreen *s)
{
    if (!s) return;
    free(s->taken);
    free(s);
}

int conduit_screen_finished(const cscreen *s)
{
    int i;
    for (i = 0; i < s->npipes; i++) if (s->pipes[i].alive) return 0;
    return 1;
}

int conduit_screen_free_nodes(const cscreen *s)
{
    int i, n = s->nx * s->ny * s->nz, f = 0;
    for (i = 0; i < n; i++) f += !s->taken[i];
    return f;
}

int conduit_screen_pipes_drawn(const cscreen *s) { return s->drawn; }
int conduit_screen_is_chase(const cscreen *s) { return s->chase; }

static void move(cscreen *s, cpipe *p, int d)
{
    p->hx += DV[d][0]; p->hy += DV[d][1]; p->hz += DV[d][2];
    occupy(s, p->hx, p->hy, p->hz);
    p->dir = d;
}

static int run_len(const cscreen *s, const cpipe *p, int d, int depth)
{
    int n = 0, x = p->hx, y = p->hy, z = p->hz;
    while (n < depth) {
        x += DV[d][0]; y += DV[d][1]; z += DV[d][2];
        if (!is_free(s, x, y, z)) break;
        n++;
    }
    return n;
}

static const cpipe *find_pipe(const cscreen *s, int id)
{
    int i;
    for (i = 0; i < s->npipes; i++) if (s->pipes[i].id == id) return &s->pipes[i];
    return 0;
}

static int dist_after(const cpipe *p, int d, const cpipe *t)
{
    int x = p->hx + DV[d][0] - t->hx, y = p->hy + DV[d][1] - t->hy, z = p->hz + DV[d][2] - t->hz;
    return (x < 0 ? -x : x) + (y < 0 ? -y : y) + (z < 0 ? -z : z);
}

/* Spec §5: roll over (free turns + weight); a roll below the weight goes straight. */
static int choose_next(cscreen *s, const cpipe *p)
{
    int d = p->dir, cands[8], n = 0, turns[6], nt = 0, k, w, total, r;
    int straight_free = free_dir(s, p, d);
    if (s->cfg.rules == CR_CLASSIC) {
        /* Spec §13: every free neighbour, with straight ahead listed twice. */
        for (k = 0; k < 6; k++) if (free_dir(s, p, k)) cands[n++] = k;
        if (straight_free) cands[n++] = d;
        return n ? cands[rnd(s, n)] : CD_NONE;
    }
    for (k = 0; k < 6; k++) if (k / 2 != d / 2 && free_dir(s, p, k)) turns[nt++] = k;
    if (s->chase && s->lead >= 0 && s->lead != p->id) {
        const cpipe *t = find_pipe(s, s->lead);
        if (t && rnd(s, 3) > 0) {
            /* A follower steers toward the lead's head (spec §7, approximate). */
            int best = CD_NONE, bd = 0x7FFFFFFF;
            if (straight_free) { best = d; bd = dist_after(p, d, t); }
            for (k = 0; k < nt; k++) {
                int dd = dist_after(p, turns[k], t);
                if (dd < bd) { bd = dd; best = turns[k]; }
            }
            if (best != CD_NONE) return best;
        }
    }
    if (straight_free && p->weight >= 100) return d;
    w = straight_free ? p->weight : 0;
    total = nt + w;
    if (total <= 0) return CD_NONE;
    r = rnd(s, total);
    return r < w ? d : turns[r - w];
}

static cjoint pick_joint(cscreen *s)
{
    if (s->joint == CM_ELBOW) return CJ_ELBOW;
    if (s->joint == CM_BALL) return CJ_BALL;
    if (rnd(s, s->cfg.rarity_odds < 1 ? 1 : s->cfg.rarity_odds) == 0) {
        if (s->cfg.rare == CRJ_VALVE) return CJ_VALVE;
        if (s->cfg.rare == CRJ_BOTH) return rnd(s, 2) ? CJ_TEAPOT : CJ_VALVE;
        return CJ_TEAPOT;
    }
    /* Mixed: 50/50 in NT 3.51, one ball in three in NT 4.0. */
    return rnd(s, s->cfg.rules == CR_CLASSIC ? 2 : 3) == 0 ? CJ_BALL : CJ_ELBOW;
}

/* Returns 1 and fills *e when there is something to draw. */
static int advance(cscreen *s, cpipe *p, cevent *e)
{
    int k, nd;
    e->pipe = p->id; e->material = p->material;
    e->x = p->hx; e->y = p->hy; e->z = p->hz;
    e->din = CD_NONE; e->dout = CD_NONE; e->joint = CJ_ELBOW;
    if (p->dir == CD_NONE) {
        int opts[6], n = 0, best = 0;
        if (s->cfg.rules == CR_CLASSIC) {
            for (k = 0; k < 6; k++) if (free_dir(s, p, k)) opts[n++] = k;
        } else {
            /* New pipe: the opening direction with the longest free run, 3 deep. */
            int sc[6];
            for (k = 0; k < 6; k++) { sc[k] = run_len(s, p, k, 3); if (sc[k] > best) best = sc[k]; }
            if (best > 0) for (k = 0; k < 6; k++) if (sc[k] == best) opts[n++] = k;
        }
        if (!n) { p->alive = 0; return 0; }
        nd = opts[rnd(s, n)];
        move(s, p, nd);
        e->kind = CP_START; e->dout = nd;
        return 1;
    }
    nd = choose_next(s, p);
    if (nd == CD_NONE) {
        p->alive = 0;
        e->kind = CP_END; e->din = p->dir;
        return 1;
    }
    e->din = p->dir; e->dout = nd;
    if (nd == p->dir) e->kind = CP_STRAIGHT;
    else { e->kind = CP_TURN; e->joint = pick_joint(s); }
    move(s, p, nd);
    return 1;
}

int conduit_screen_step(cscreen *s, cevent *out, int max)
{
    int i, n = 0, count = s->npipes;
    for (i = 0; i < count; i++) {
        cpipe *p = &s->pipes[i];
        cevent e;
        if (!p->alive) continue;
        if (advance(s, p, &e) && n < max) out[n++] = e;
        if (!p->alive) {
            if (s->chase && s->lead == p->id) {
                int j;
                s->lead = -1;
                for (j = 0; j < s->npipes; j++)
                    if (s->pipes[j].alive && s->pipes[j].id != p->id) { s->lead = s->pipes[j].id; break; }
            }
            if (s->drawn < s->total) spawn(s, 0, 0, 0, 0);
        }
    }
    return n;
}
