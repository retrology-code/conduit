/* Conduit on OS/2: one PGL (OpenGL) view on a PM window, shared by the DSSaver module
 * (ssconduit.c) and the standalone launcher (conduit_pm.c). MIT licence, see LICENSE. */
#ifndef CDVIEW_H
#define CDVIEW_H

#include <GL/pgl.h>     /* defines INCL_WIN/INCL_DOS/INCL_GPI itself, then includes os2.h */
#include "../core/conduit.h"
#include "../core/render_gl11.h"

typedef struct {
    HAB hab;
    HWND hwnd;
    HGC hgc;
    int dbl;              /* 1 = double buffered visual, 0 = single (glFlush only) */
    int w, h;
    cconfig cfg;
    cscene *scene;
    cgl *gl;
    ULONG last_ms;
    /* frame-rate bookkeeping */
    ULONG fps_t0, frames_total, t_start;
    unsigned long frames;
    double fps;           /* last 5 s average */
    char err[80];
} cdview;

/* Parse "key=value" lines (rules=nt4|classic, joints=elbow|ball|mixed|cycle, speed=N,
 * multiple=0|1, metal=0|1, log=0|1) from a text file into cfg. Missing file = defaults.
 * log=1 sets *log (may be NULL): the caller appends a frame-rate line to a log file. */
void cdview_load_config(cconfig *cfg, const char *path, int *log);
/* "rules=... joints=... multiple=. speed=N metal=." into buf (>= 80 bytes), for logs. */
void cdview_describe(const cconfig *cfg, char *buf);
/* Write rules/joints/multiple/speed/metal back to path, preserving other lines (log=). 0 = ok. */
int cdview_save_config(const cconfig *cfg, const char *path);
/* Apply one "key=value" (or command-line "-key value") setting; returns 1 if known. */
int cdview_setting(cconfig *cfg, const char *key, const char *val);

/* Create the GL context on hwnd and the scene. Call on the thread that owns hwnd.
 * Returns 0 on success; on failure v->err says why. */
int cdview_open(cdview *v, HAB hab, HWND hwnd, const cconfig *cfg);
void cdview_resize(cdview *v, int w, int h);
/* Advance the scene by the wall-clock time since the last frame and draw one frame. */
void cdview_frame(cdview *v);
/* Reset the frame clock (after a pause) so the scene does not jump. */
void cdview_restart_clock(cdview *v);
void cdview_close(cdview *v);

ULONG cdview_ms(void);

#endif
