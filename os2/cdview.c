/* Conduit on OS/2: PGL context + scene driving, shared by the DSSaver module and the
 * standalone launcher. Uses IBM's OpenGL 1.1 for OS/2 (OPENGL.DLL, software renderer) through
 * the PGL window-system binding. MIT licence, see LICENSE. */
#include "cdview.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <float.h>

/* Optional trace: SET CONDUIT_TRACE=C:\path\file.log */
static void trace(const char *fmt, long a, long b)
{
    const char *p = getenv("CONDUIT_TRACE");
    FILE *f;
    if (!p || !*p || !(f = fopen(p, "a"))) return;
    fprintf(f, fmt, a, b);
    fputc('\n', f);
    fclose(f);
}

/* Called instead of glColor4f by render_gl11.c (makefile GLFIX). IBM's SoftRaster blends as if
 * GL_ONE, GL_ONE (an opaque pipe adds the colour behind it; probe with CONDUIT_DIAG=1), so
 * blending stays off and fades are drawn as a screen door: a polygon stipple whose density
 * follows alpha (4x4 ordered dither, 17 levels). */
static int stipple_level = -1;

static void set_stipple(int level)          /* 0..16 pixels of each 4x4 cell drawn */
{
    static const int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    GLubyte mask[128];
    int y, x;
    for (y = 0; y < 32; y++)
        for (x = 0; x < 4; x++) {
            int bit, byte = 0;
            for (bit = 0; bit < 8; bit++)
                if (bayer[y & 3][(x * 8 + bit) & 3] < level) byte |= 0x80 >> bit;
            mask[y * 4 + x] = (GLubyte)byte;
        }
    glPolygonStipple(mask);
}

void APIENTRY cd_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    int level = a >= 0.999f ? 16 : (int)(a * 16.0f + 0.5f);
    glDisable(GL_BLEND);
    if (level >= 16) glDisable(GL_POLYGON_STIPPLE);
    else {
        if (level != stipple_level) { set_stipple(level); stipple_level = level; }
        glEnable(GL_POLYGON_STIPPLE);
    }
    glColor4f(r, g, b, 1.0f);
}

ULONG cdview_ms(void)
{
    ULONG ms = 0;
    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &ms, sizeof ms);
    return ms;
}

static int ieq(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

int cdview_setting(cconfig *c, const char *key, const char *val)
{
    if (*key == '-') key++;
    if (ieq(key, "rules")) { c->rules = ieq(val, "classic") ? CR_CLASSIC : CR_NT4; return 1; }
    if (ieq(key, "classic")) { c->rules = CR_CLASSIC; return 1; }
    if (ieq(key, "joints")) {
        c->joints = ieq(val, "elbow") ? CM_ELBOW : ieq(val, "ball") ? CM_BALL
                  : ieq(val, "cycle") ? CM_CYCLE : CM_MIXED;
        return 1;
    }
    if (ieq(key, "speed")) {
        float s = (float)atof(val);
        if (s > 0.5f && s < 500.0f) c->steps_per_second = s;
        return 1;
    }
    if (ieq(key, "multiple")) { c->multiple = atoi(val) != 0; return 1; }
    if (ieq(key, "metal")) { c->metal = atoi(val) != 0; return 1; }
    if (ieq(key, "odds")) { int n = atoi(val); if (n > 0) c->rarity_odds = n; return 1; }
    return 0;
}

void cdview_load_config(cconfig *cfg, const char *path, int *log)
{
    FILE *f;
    char line[160];
    if (!path || !(f = fopen(path, "r"))) return;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *k = line, *v, *e;
        if (!eq || *line == '#' || *line == ';') continue;
        *eq = 0; v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        for (e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--) *e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (e = v + strlen(v) - 1; e >= v && isspace((unsigned char)*e); e--) *e = 0;
        if (ieq(k, "log")) { if (log) *log = atoi(v) != 0; }
        else cdview_setting(cfg, k, v);
    }
    fclose(f);
}

void cdview_describe(const cconfig *c, char *buf)
{
    static const char *jn[] = { "elbow", "ball", "mixed", "cycle" };
    sprintf(buf, "rules=%s joints=%s multiple=%d speed=%d metal=%d",
            c->rules == CR_CLASSIC ? "classic" : "nt4",
            jn[c->joints >= CM_ELBOW && c->joints <= CM_CYCLE ? c->joints : CM_MIXED],
            c->multiple ? 1 : 0, (int)(c->steps_per_second + 0.5f), c->metal ? 1 : 0);
}

/* Write the user-facing settings back to path, keeping every other line (log=, odds=,
 * comments) in place and in order; keys not yet in the file are appended. 0 = ok. */
int cdview_save_config(const cconfig *c, const char *path)
{
    static const char *keys[] = { "rules", "joints", "multiple", "speed", "metal" };
    static char lines[64][160];        /* static: Configure may run on a small caller stack */
    char val[5][16], tmp[CCHMAXPATH + 8];
    int done[5] = { 0, 0, 0, 0, 0 }, n = 0, i, k;
    FILE *f;
    const char *jn[] = { "elbow", "ball", "mixed", "cycle" };

    strcpy(val[0], c->rules == CR_CLASSIC ? "classic" : "nt4");
    strcpy(val[1], jn[c->joints >= CM_ELBOW && c->joints <= CM_CYCLE ? c->joints : CM_MIXED]);
    strcpy(val[2], c->multiple ? "1" : "0");
    sprintf(val[3], "%d", (int)(c->steps_per_second + 0.5f));
    strcpy(val[4], c->metal ? "1" : "0");

    if ((f = fopen(path, "r")) != NULL) {
        while (n < 64 && fgets(lines[n], sizeof lines[n], f)) {
            char key[32], *p = lines[n], *e;
            size_t len = strlen(p);
            while (len && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = 0;
            while (*p == ' ' || *p == '\t') p++;
            e = strchr(p, '=');
            if (e && *p != '#' && *p != ';' && (size_t)(e - p) < sizeof key) {
                memcpy(key, p, e - p); key[e - p] = 0;
                for (i = (int)strlen(key) - 1; i >= 0 && (key[i] == ' ' || key[i] == '\t'); i--) key[i] = 0;
                for (k = 0; k < 5; k++)
                    if (ieq(key, keys[k])) { sprintf(lines[n], "%s=%s", keys[k], val[k]); done[k] = 1; }
            }
            n++;
        }
        fclose(f);
    }
    for (k = 0; k < 5 && n < 64; k++)
        if (!done[k]) sprintf(lines[n++], "%s=%s", keys[k], val[k]);
    /* write a temporary file, then replace: a failed write leaves the old settings */
    if (strlen(path) + 5 > sizeof tmp) return -1;
    strcpy(tmp, path); strcat(tmp, ".new");
    if (!(f = fopen(tmp, "w"))) return -1;
    for (i = 0; i < n; i++) fprintf(f, "%s\n", lines[i]);
    if (fclose(f) != 0) { remove(tmp); return -1; }
    remove(path);
    return rename(tmp, path) == 0 ? 0 : -1;
}

static PVISUALCONFIG choose(HAB hab, int dbl, int depth)
{
    int a[16], n = 0;
    a[n++] = PGL_RGBA;
    a[n++] = PGL_RED_SIZE; a[n++] = 1;
    a[n++] = PGL_GREEN_SIZE; a[n++] = 1;
    a[n++] = PGL_BLUE_SIZE; a[n++] = 1;
    if (depth) { a[n++] = PGL_DEPTH_SIZE; a[n++] = 1; }
    a[n++] = dbl ? PGL_DOUBLEBUFFER : PGL_SINGLEBUFFER;
    a[n++] = PGL_None;
    return pglChooseConfig(hab, a);
}


/* SET CONDUIT_DIAG=1 (with CONDUIT_TRACE): probe the context's depth and blend behaviour once
 * after open. Two overlapping quads, near (red) and far (green), drawn in both orders. */
static void quad(float z, float r, float g, float b, float a)
{
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex3f(-0.5f, -0.5f, z); glVertex3f(0.5f, -0.5f, z);
    glVertex3f(0.5f, 0.5f, z); glVertex3f(-0.5f, 0.5f, z);
    glEnd();
}

static void probe(cdview *v, int blend, int far_first)
{
    GLubyte px[4];
    glViewport(0, 0, v->w, v->h);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    glDisable(GL_LIGHTING);
    glClearColor(0, 0, 0, 1);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    if (blend) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
    else glDisable(GL_BLEND);
    if (far_first) { quad(0.5f, 0, 1, 0, 1); quad(-0.5f, 1, 0, 0, 1); }
    else { quad(-0.5f, 1, 0, 0, 1); quad(0.5f, 0, 1, 0, 1); }
    glFinish();
    glReadPixels(v->w / 2, v->h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    trace("probe blend=%ld far_first=%ld", blend, far_first);
    trace("  centre rgb=%06lx (want ff0000) a=%ld", ((long)px[0] << 16) | (px[1] << 8) | px[2], px[3]);
    glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
}

static void diagnose(cdview *v)
{
    GLint r = 0, g = 0, b = 0, a = 0, d = 0;
    glGetIntegerv(GL_RED_BITS, &r); glGetIntegerv(GL_GREEN_BITS, &g);
    glGetIntegerv(GL_BLUE_BITS, &b); glGetIntegerv(GL_ALPHA_BITS, &a);
    glGetIntegerv(GL_DEPTH_BITS, &d);
    trace("bits r%ld g%ld", r, g); trace("bits b%ld a%ld", b, a); trace("depth bits %ld", d, 0);
    trace("vendor/renderer: %s / %s", (long)glGetString(GL_VENDOR), (long)glGetString(GL_RENDERER));
    probe(v, 0, 0); probe(v, 0, 1); probe(v, 1, 0); probe(v, 1, 1);
    {   /* half-transparent red over opaque green: want about 7f7f00 */
        GLubyte px[4];
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        quad(0.5f, 0, 1, 0, 1); quad(-0.5f, 1, 0, 0, 0.5f);
        glFinish();
        glReadPixels(v->w / 2, v->h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        trace("  half red over green rgb=%06lx (blend; correct would be ~7f7f00)", ((long)px[0] << 16) | (px[1] << 8) | px[2], 0);
        glDisable(GL_BLEND);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        quad(0.5f, 0, 1, 0, 1);
        cd_glColor4f(1, 0, 0, 0.5f);
        glBegin(GL_QUADS);
        glVertex3f(-0.5f, -0.5f, -0.5f); glVertex3f(0.5f, -0.5f, -0.5f);
        glVertex3f(0.5f, 0.5f, -0.5f); glVertex3f(-0.5f, 0.5f, -0.5f);
        glEnd();
        glDisable(GL_POLYGON_STIPPLE);
        glFinish();
        {
            GLubyte row[8 * 4];
            int i, red = 0;
            glReadPixels(v->w / 2, v->h / 2, 8, 1, GL_RGBA, GL_UNSIGNED_BYTE, row);
            for (i = 0; i < 8; i++) if (row[i * 4] > 128) red++;
            trace("  stipple 50%%: %ld of 8 pixels red (want 4)", red, 0);
        }
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    }
}

int cdview_open(cdview *v, HAB hab, HWND hwnd, const cconfig *cfg)
{
    PVISUALCONFIG vc;
    SWP swp;

    memset(v, 0, sizeof *v);
    v->hab = hab; v->hwnd = hwnd; v->cfg = *cfg;
    /* OS/2 starts threads with FP exceptions unmasked; GL code expects them masked. */
    _control87(MCW_EM, MCW_EM);

    trace("open hwnd=%lx", (long)hwnd, 0);
    {
        int maj = 0, min = 0;
        pglQueryVersion(hab, &maj, &min);
        trace("pgl version %ld.%ld", maj, min);
        trace("pgl capability %lx", (long)pglQueryCapability(hab), 0);
    }
    /* SET CONDUIT_SINGLEBUF=1 forces a single-buffered visual (debugging aid). */
    if (getenv("CONDUIT_SINGLEBUF") || !(vc = choose(hab, 1, 1))) {
        if (!(vc = choose(hab, 0, 1))) {
            strcpy(v->err, "no RGBA visual with a depth buffer (display colour depth?)");
            return -1;
        }
    } else v->dbl = 1;
    trace("visual vid=%lx dbl=%ld", (long)vc->vid, (long)vc->doubleBuffer);
    trace("visual buffersize=%ld depth=%ld", (long)vc->bufferSize, (long)vc->depthSize);
    /* SET CONDUIT_INDIRECT=1 asks for an indirect (non-direct-to-screen) context. */
    v->hgc = pglCreateContext(hab, vc, (HGC)0, getenv("CONDUIT_INDIRECT") ? FALSE : TRUE);
    if (!v->hgc) v->hgc = pglCreateContext(hab, vc, (HGC)0, FALSE);
    if (!v->hgc) { strcpy(v->err, "pglCreateContext failed"); return -1; }
    trace("context %lx direct=%ld", (long)v->hgc, (long)!pglIsIndirect(hab, v->hgc));
    if (!pglMakeCurrent(hab, v->hgc, hwnd)) {
        strcpy(v->err, "pglMakeCurrent failed");
        pglDestroyContext(hab, v->hgc); v->hgc = 0;
        return -1;
    }
    WinQueryWindowPos(hwnd, &swp);
    v->w = swp.cx > 0 ? swp.cx : 1; v->h = swp.cy > 0 ? swp.cy : 1;
    v->scene = conduit_scene_new(&v->cfg, (double)v->w / v->h, (unsigned long)cdview_ms() ^ (unsigned long)hwnd);
    v->gl = conduit_gl_new();
    if (!v->scene || !v->gl) { strcpy(v->err, "out of memory"); cdview_close(v); return -1; }
    conduit_gl_resize(v->gl, v->w, v->h);
    v->last_ms = v->fps_t0 = v->t_start = cdview_ms();
    trace("open ok %ldx%ld", v->w, v->h);
    if (getenv("CONDUIT_DIAG")) diagnose(v);
    return 0;
}

void cdview_resize(cdview *v, int w, int h)
{
    if (!v->gl) return;
    v->w = w > 0 ? w : 1; v->h = h > 0 ? h : 1;
    conduit_gl_resize(v->gl, v->w, v->h);
    conduit_scene_set_aspect(v->scene, (double)v->w / v->h);
}

void cdview_restart_clock(cdview *v) { v->last_ms = cdview_ms(); }

void cdview_frame(cdview *v)
{
    ULONG now = cdview_ms();
    double dt = (now - v->last_ms) / 1000.0;
    if (!v->gl) return;
    v->last_ms = now;
    if (dt > 0.25) dt = 0.25;      /* a slow software frame shouldn't skip whole screens */
    conduit_scene_tick(v->scene, dt);
    if (v->frames_total < 2) trace("frame %ld: draw, %ld items", (long)v->frames_total, conduit_scene_item_count(v->scene));
    glDisable(GL_POLYGON_STIPPLE);       /* the background quad must not inherit a fade stipple */
    if (getenv("CONDUIT_CLEARONLY")) {     /* debugging aid: GL clear only */
        glViewport(0, 0, v->w, v->h);
        glClearColor(0.2f, 0.4f, 0.6f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else
        conduit_gl_draw(v->gl, v->scene, v->cfg.metal);
    if (v->frames_total < 2) trace("frame %ld: swap", (long)v->frames_total, 0);
    if (v->dbl) pglSwapBuffers(v->hab, v->hwnd);
    else glFlush();
    v->frames++; v->frames_total++;
    if (now - v->fps_t0 >= 5000) {
        v->fps = v->frames * 1000.0 / (now - v->fps_t0);
        v->frames = 0; v->fps_t0 = now;
    }
}

void cdview_close(cdview *v)
{
    if (v->gl) { conduit_gl_free(v->gl); v->gl = 0; }
    if (v->scene) { conduit_scene_free(v->scene); v->scene = 0; }
    if (v->hgc) {
        pglMakeCurrent(v->hab, (HGC)0, NULLHANDLE);
        pglDestroyContext(v->hab, v->hgc);
        v->hgc = 0;
    }
}
