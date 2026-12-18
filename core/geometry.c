/* Conduit geometry: unit shapes built once, then placed per piece. Mirrors the shapes in
 * mac/Conduit/Sources/Conduit/PipeRenderer.swift and TeapotModel.swift (Conduit's own lathe-and-
 * sweep teapot, not the Utah data set). Output is non-indexed triangles, CCW from outside.
 * MIT licence. */
#include "conduit.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CELL 7.0f
#define HALF (CELL / 2)
#define RAD (CELL * 0.19f)
#define PI_F 3.14159265f

/* Tessellation. Override at build time for slow renderers (e.g. -DCONDUIT_SEG=12 on OS/2). */
#ifndef CONDUIT_SEG
#define CONDUIT_SEG 16
#endif
#define SEG CONDUIT_SEG
#define ARC (SEG * 3 / 4)
#define POT (SEG + SEG / 2)

typedef struct { float x, y, z; } v3;

static v3 V(float x, float y, float z) { v3 r; r.x = x; r.y = y; r.z = z; return r; }
static v3 add(v3 a, v3 b) { return V(a.x + b.x, a.y + b.y, a.z + b.z); }
static v3 sub(v3 a, v3 b) { return V(a.x - b.x, a.y - b.y, a.z - b.z); }
static v3 mul(v3 a, float k) { return V(a.x * k, a.y * k, a.z * k); }
static v3 cross(v3 a, v3 b) { return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static v3 norm(v3 a) { float l = (float)sqrt(dot(a, a)); return l > 1e-12f ? mul(a, 1.0f / l) : a; }

void conduit_mesh_init(cmesh *m) { m->v = 0; m->count = 0; m->cap = 0; }
void conduit_mesh_free(cmesh *m) { free(m->v); conduit_mesh_init(m); }

static void put(cmesh *m, v3 p, v3 n)
{
    float *d;
    if (m->count == m->cap) {
        int nc = m->cap ? m->cap * 2 : 64;
        float *nv = (float *)realloc(m->v, (size_t)nc * 6 * sizeof(float));
        if (!nv) return;
        m->v = nv; m->cap = nc;
    }
    d = m->v + m->count * 6;
    d[0] = p.x; d[1] = p.y; d[2] = p.z; d[3] = n.x; d[4] = n.y; d[5] = n.z;
    m->count++;
}

/* Rows of `w` (position, normal) pairs, stitched into quads; closes each ring. */
static void stitch(cmesh *m, const v3 *pos, const v3 *nrm, int rows, int w)
{
    int r, j;
    for (r = 0; r + 1 < rows; r++)
        for (j = 0; j < w; j++) {
            int a = r * w + j, b = r * w + (j + 1) % w, c = a + w, d = b + w;
            put(m, pos[a], nrm[a]); put(m, pos[c], nrm[c]); put(m, pos[b], nrm[b]);
            put(m, pos[b], nrm[b]); put(m, pos[c], nrm[c]); put(m, pos[d], nrm[d]);
        }
}

/* Surface of revolution about Y from a (radius, height) profile. */
static void lathe(cmesh *m, const float (*prof)[2], int n, int ring)
{
    v3 *pos = (v3 *)malloc(sizeof(v3) * (size_t)(n * ring));
    v3 *nrm = (v3 *)malloc(sizeof(v3) * (size_t)(n * ring));
    int i, j;
    if (!pos || !nrm) { free(pos); free(nrm); return; }
    for (i = 0; i < n; i++) {
        int i0 = i > 0 ? i - 1 : 0, i1 = i + 1 < n ? i + 1 : n - 1;
        float dx = prof[i1][0] - prof[i0][0], dy = prof[i1][1] - prof[i0][1];
        float nx = dy + 1e-6f, ny = -dx, l = (float)sqrt(nx * nx + ny * ny);
        nx /= l; ny /= l;
        for (j = 0; j < ring; j++) {
            float a = (float)j / ring * 2 * PI_F, c = (float)cos(a), s = (float)sin(a);
            pos[i * ring + j] = V(prof[i][0] * c, prof[i][1], prof[i][0] * s);
            nrm[i * ring + j] = V(nx * c, ny, nx * s);
        }
    }
    /* Profiles run bottom to top; reverse ring order so the winding faces out. */
    for (i = 0; i < n; i++)
        for (j = 0; j < ring / 2; j++) {
            v3 t = pos[i * ring + j]; pos[i * ring + j] = pos[i * ring + ring - 1 - j]; pos[i * ring + ring - 1 - j] = t;
            t = nrm[i * ring + j]; nrm[i * ring + j] = nrm[i * ring + ring - 1 - j]; nrm[i * ring + ring - 1 - j] = t;
        }
    stitch(m, pos, nrm, n, ring);
    free(pos); free(nrm);
}

/* A tube along a path in the XY plane; radius varies with path fraction. */
static void sweep(cmesh *m, const v3 *path, int n, float r0, float r1, int ring)
{
    v3 *pos = (v3 *)malloc(sizeof(v3) * (size_t)(n * ring));
    v3 *nrm = (v3 *)malloc(sizeof(v3) * (size_t)(n * ring));
    int i, j;
    if (!pos || !nrm) { free(pos); free(nrm); return; }
    for (i = 0; i < n; i++) {
        v3 t = norm(sub(path[i + 1 < n ? i + 1 : n - 1], path[i > 0 ? i - 1 : 0]));
        v3 n1 = norm(cross(t, V(0, 0, 1))), n2 = cross(n1, t);
        float r = r0 + (r1 - r0) * (float)i / (float)(n - 1);
        for (j = 0; j < ring; j++) {
            float a = (float)j / ring * 2 * PI_F;
            v3 d = add(mul(n1, (float)cos(a)), mul(n2, (float)sin(a)));
            pos[i * ring + j] = add(path[i], mul(d, r));
            nrm[i * ring + j] = d;
        }
    }
    stitch(m, pos, nrm, n, ring);
    free(pos); free(nrm);
}

/* Cylinder about +Y, y from y0 to y1, optional caps. */
static void cylinder(cmesh *m, float r, float y0, float y1, int seg, int caps)
{
    int j;
    for (j = 0; j < seg; j++) {
        float a0 = (float)j / seg * 2 * PI_F, a1 = (float)(j + 1) / seg * 2 * PI_F;
        v3 n0 = V((float)cos(a0), 0, -(float)sin(a0)), n1 = V((float)cos(a1), 0, -(float)sin(a1));
        v3 p00 = V(n0.x * r, y0, n0.z * r), p01 = V(n0.x * r, y1, n0.z * r);
        v3 p10 = V(n1.x * r, y0, n1.z * r), p11 = V(n1.x * r, y1, n1.z * r);
        put(m, p00, n0); put(m, p10, n1); put(m, p01, n0);
        put(m, p01, n0); put(m, p10, n1); put(m, p11, n1);
        if (caps) {
            put(m, V(0, y1, 0), V(0, 1, 0)); put(m, p01, V(0, 1, 0)); put(m, p11, V(0, 1, 0));
            put(m, V(0, y0, 0), V(0, -1, 0)); put(m, p10, V(0, -1, 0)); put(m, p00, V(0, -1, 0));
        }
    }
}

static void sphere(cmesh *m, float r, int lat, int lon)
{
    int i, j;
    for (i = 0; i < lat; i++) {
        float t0 = PI_F * i / lat, t1 = PI_F * (i + 1) / lat;
        for (j = 0; j < lon; j++) {
            float p0 = 2 * PI_F * j / lon, p1 = 2 * PI_F * (j + 1) / lon;
            v3 a = V((float)(sin(t0) * cos(p0)), (float)cos(t0), -(float)(sin(t0) * sin(p0)));
            v3 b = V((float)(sin(t1) * cos(p0)), (float)cos(t1), -(float)(sin(t1) * sin(p0)));
            v3 c = V((float)(sin(t1) * cos(p1)), (float)cos(t1), -(float)(sin(t1) * sin(p1)));
            v3 d = V((float)(sin(t0) * cos(p1)), (float)cos(t0), -(float)(sin(t0) * sin(p1)));
            put(m, mul(a, r), a); put(m, mul(b, r), b); put(m, mul(c, r), c);
            put(m, mul(a, r), a); put(m, mul(c, r), c); put(m, mul(d, r), d);
        }
    }
}

/* Torus in the XZ plane (axis +Y). arc = fraction of the full turn (1 = closed). */
static void torus_y(cmesh *m, float R, float r, int seg, int tseg)
{
    int i, j;
    for (i = 0; i < seg; i++)
        for (j = 0; j < tseg; j++) {
            int k;
            v3 p[4], n[4];
            for (k = 0; k < 4; k++) {
                int ii = i + (k == 1 || k == 2), jj = j + (k >= 2);
                float u = 2 * PI_F * ii / seg, w = 2 * PI_F * jj / tseg;
                v3 radial = V((float)cos(u), 0, -(float)sin(u));
                n[k] = add(mul(radial, (float)cos(w)), V(0, (float)sin(w), 0));
                p[k] = add(mul(radial, R), mul(n[k], r));
            }
            put(m, p[0], n[0]); put(m, p[1], n[1]); put(m, p[2], n[2]);
            put(m, p[0], n[0]); put(m, p[2], n[2]); put(m, p[3], n[3]);
        }
}

/* Quarter torus: enters along +X at (-bend,0,0), leaves along +Y at (0,bend,0). */
static void quarter_torus(cmesh *m, float bend, float tube, int arc, int tseg)
{
    v3 *pos = (v3 *)malloc(sizeof(v3) * (size_t)((arc + 1) * tseg));
    v3 *nrm = (v3 *)malloc(sizeof(v3) * (size_t)((arc + 1) * tseg));
    v3 center = V(-bend, bend, 0);
    int i, j;
    if (!pos || !nrm) { free(pos); free(nrm); return; }
    for (i = 0; i <= arc; i++) {
        float t = -PI_F / 2 + (float)i / arc * (PI_F / 2);
        v3 radial = V((float)cos(t), (float)sin(t), 0), c = add(center, mul(radial, bend));
        for (j = 0; j < tseg; j++) {
            float p = (float)j / tseg * 2 * PI_F;
            v3 n = add(mul(radial, (float)cos(p)), V(0, 0, (float)sin(p)));
            pos[i * tseg + j] = add(c, mul(n, tube));
            nrm[i * tseg + j] = n;
        }
    }
    stitch(m, pos, nrm, arc + 1, tseg);
    free(pos); free(nrm);
}

static void bezier(v3 *out, v3 a, v3 c, v3 b, int steps)
{
    int i;
    for (i = 0; i <= steps; i++) {
        float t = (float)i / steps, u = 1 - t;
        out[i] = add(add(mul(a, u * u), mul(c, 2 * u * t)), mul(b, t * t));
    }
}

static void teapot(cmesh *m)
{
    float body[27][2], lid[14][2], knob[11][2];
    v3 path[25];
    int i;
    body[0][0] = 0; body[0][1] = 0; body[1][0] = 0.55f; body[1][1] = 0;
    for (i = 0; i <= 24; i++) {
        float t = (float)i / 24;
        body[i + 2][1] = 0.02f + t * 0.93f;
        body[i + 2][0] = 0.58f + 0.42f * (float)sin(PI_F * (0.12f + 0.82f * t)) - 0.06f * t;
    }
    lathe(m, (const float (*)[2])body, 27, POT);
    lid[0][0] = 0.72f; lid[0][1] = 0.93f;
    for (i = 0; i <= 12; i++) {
        float a = (float)i / 12 * (PI_F / 2);
        lid[i + 1][0] = 0.66f * (float)cos(a); lid[i + 1][1] = 0.95f + 0.22f * (float)sin(a);
    }
    lathe(m, (const float (*)[2])lid, 14, POT);
    for (i = 0; i <= 10; i++) {
        float a = -PI_F / 2 + (float)i / 10 * PI_F;
        knob[i][0] = 0.11f * (float)cos(a); knob[i][1] = 1.26f + 0.11f * (float)sin(a);
    }
    lathe(m, (const float (*)[2])knob, 11, POT);
    bezier(path, V(0.78f, 0.32f, 0), V(1.45f, 0.30f, 0), V(1.50f, 0.98f, 0), 24);
    sweep(m, path, 25, 0.17f, 0.09f, 20);
    bezier(path, V(-0.86f, 0.78f, 0), V(-1.75f, 0.62f, 0), V(-0.92f, 0.22f, 0), 24);
    sweep(m, path, 25, 0.075f, 0.075f, 20);
}

/* ---- templates ---- */

enum { T_TUBE_FULL, T_TUBE_HALF, T_FLANGE, T_BALL, T_ELBOW, T_TEAPOT, T_RING, T_SPOKE, T_STEM, T_COUNT };
static cmesh tpl[T_COUNT];
static int tpl_ready;

static void build_templates(void)
{
    int i;
    for (i = 0; i < T_COUNT; i++) conduit_mesh_init(&tpl[i]);
    cylinder(&tpl[T_TUBE_FULL], RAD, 0, CELL, SEG, 0);
    cylinder(&tpl[T_TUBE_HALF], RAD, 0, HALF, SEG, 0);
    cylinder(&tpl[T_FLANGE], RAD * 1.35f, -RAD * 0.225f, RAD * 0.225f, SEG + 8, 1);
    sphere(&tpl[T_BALL], RAD * 1.45f, SEG / 2 + 2, SEG);
    quarter_torus(&tpl[T_ELBOW], HALF, RAD, ARC, SEG);
    teapot(&tpl[T_TEAPOT]);
    torus_y(&tpl[T_RING], RAD * 2.4f, RAD * 0.28f, 40, 10);
    cylinder(&tpl[T_SPOKE], RAD * 0.18f, -RAD * 2.4f, RAD * 2.4f, 10, 0);
    cylinder(&tpl[T_STEM], RAD * 0.22f, 0, RAD * 2.2f, 12, 0);
    tpl_ready = 1;
}

/* Place a template: world = c0*x + c1*y + c2*z + t. Normals renormalised (uniform scale). */
static void place(cmesh *m, const cmesh *t, v3 c0, v3 c1, v3 c2, v3 tr)
{
    int i;
    for (i = 0; i < t->count; i++) {
        const float *s = t->v + i * 6;
        v3 p = add(add(add(mul(c0, s[0]), mul(c1, s[1])), mul(c2, s[2])), tr);
        v3 n = norm(add(add(mul(c0, s[3]), mul(c1, s[4])), mul(c2, s[5])));
        put(m, p, n);
    }
}

/* Basis with +Y mapped to d (right-handed). */
static void basis_y(v3 d, v3 *x, v3 *y, v3 *z)
{
    v3 a = fabs(d.z) < 0.9f ? V(0, 0, 1) : V(1, 0, 0);
    *y = d;
    *x = norm(cross(d, a));
    *z = cross(*x, *y);
}

static void place_y(cmesh *m, const cmesh *t, v3 d, v3 at)
{
    v3 x, y, z;
    basis_y(d, &x, &y, &z);
    place(m, t, x, y, z, at);
}

static const int DV[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
static v3 dv(int d) { return V((float)DV[d][0], (float)DV[d][1], (float)DV[d][2]); }

void conduit_piece_geometry(const cevent *e, int nx, int ny, int nz, cmesh *body, cmesh *brass)
{
    v3 c = mul(V(e->x - (nx - 1) / 2.0f, e->y - (ny - 1) / 2.0f, e->z - (nz - 1) / 2.0f), CELL);
    if (!tpl_ready) build_templates();
    switch (e->kind) {
    case CP_START:
        place_y(body, &tpl[T_TUBE_HALF], dv(e->dout), c);
        place_y(body, &tpl[T_FLANGE], dv(e->dout), c);
        break;
    case CP_STRAIGHT:
        place_y(body, &tpl[T_TUBE_FULL], dv(e->dout), sub(c, mul(dv(e->dout), HALF)));
        break;
    case CP_END:
        place_y(body, &tpl[T_TUBE_HALF], dv(e->din), sub(c, mul(dv(e->din), HALF)));
        place_y(body, &tpl[T_FLANGE], dv(e->din), c);
        break;
    case CP_TURN: {
        v3 din = dv(e->din), dout = dv(e->dout), up = cross(din, dout);
        if (e->joint == CJ_ELBOW) { place(body, &tpl[T_ELBOW], din, dout, up, c); break; }
        place_y(body, &tpl[T_TUBE_HALF], din, sub(c, mul(din, HALF)));
        place_y(body, &tpl[T_TUBE_HALF], dout, c);
        if (e->joint == CJ_TEAPOT) {
            float k = RAD * 2.4f;
            v3 z = cross(dout, up);
            place(body, &tpl[T_TEAPOT], mul(dout, k), mul(up, k), mul(z, k), sub(c, mul(up, 0.62f * k)));
            break;
        }
        place(body, &tpl[T_BALL], V(1,0,0), V(0,1,0), V(0,0,1), c);
        if (e->joint == CJ_VALVE && brass) {
            v3 x, y, z, wc = add(c, mul(up, RAD * 2.2f));
            int k;
            place_y(brass, &tpl[T_STEM], up, c);
            basis_y(up, &x, &y, &z);
            place(brass, &tpl[T_RING], x, y, z, wc);
            for (k = 0; k < 3; k++) {
                float a = k * PI_F / 3;
                v3 sd = add(mul(x, (float)cos(a)), mul(z, (float)sin(a)));
                place_y(brass, &tpl[T_SPOKE], sd, wc);
            }
        }
        break;
    }
    }
}
