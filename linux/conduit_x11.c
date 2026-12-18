/* Conduit for Linux/X11: a window, the root window, or a window handed over by xscreensaver
 * (-window-id or $XSCREENSAVER_WINDOW). Xlib + GLX + the shared GL 1.x renderer. MIT licence.
 *
 *   conduit [-root | -window-id ID] [-classic] [-joints elbow|ball|mixed|cycle]
 *           [-single] [-speed N] [-metal] [-rare teapot|valve|both] [-odds N] [-fps]
 *           [-snapshot FILE.ppm -seconds S]   (render offscreen-ish: draws S seconds, saves, exits)
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <GL/gl.h>
#include <GL/glx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "../core/conduit.h"
#include "../core/render_gl11.h"

static double now_s(void)
{
    struct timeval tv;
    gettimeofday(&tv, 0);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

static void usage(void)
{
    fprintf(stderr, "usage: conduit [-root | -window-id ID] [-classic] [-joints elbow|ball|mixed|cycle]\n"
                    "               [-single] [-speed N] [-metal] [-rare teapot|valve|both] [-odds N] [-fps]\n"
                    "               [-snapshot FILE.ppm -seconds S]\n");
    exit(2);
}

static void save_ppm(const char *path, int w, int h)
{
    unsigned char *px = (unsigned char *)malloc((size_t)w * h * 3);
    FILE *f = fopen(path, "wb");
    int y;
    if (!px || !f) { perror(path); exit(1); }
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (y = h - 1; y >= 0; y--) fwrite(px + (size_t)y * w * 3, 1, (size_t)w * 3, f);
    fclose(f);
    free(px);
}

int main(int argc, char **argv)
{
    Display *dpy;
    Window win = 0;
    XVisualInfo *vi;
    GLXContext ctx;
    XWindowAttributes wa;
    cconfig cfg;
    cscene *scene;
    cgl *gl;
    int root = 0, fps = 0, i, own = 0, frames = 0;
    double last, fps_t;
    const char *snap = 0;
    double snap_secs = 20;
    int attrs[] = { GLX_RGBA, GLX_DOUBLEBUFFER, GLX_DEPTH_SIZE, 16, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, None };
    const char *env = getenv("XSCREENSAVER_WINDOW");

    conduit_default_config(&cfg);
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '-' && a[1] == '-') a++;
        if (!strcmp(a, "-root")) root = 1;
        else if (!strcmp(a, "-window-id") && i + 1 < argc) win = (Window)strtoul(argv[++i], 0, 0);
        else if (!strcmp(a, "-window")) ;
        else if (!strcmp(a, "-classic")) cfg.rules = CR_CLASSIC;
        else if (!strcmp(a, "-single")) cfg.multiple = 0;
        else if (!strcmp(a, "-metal")) cfg.metal = 1;
        else if (!strcmp(a, "-fps")) fps = 1;
        else if (!strcmp(a, "-speed") && i + 1 < argc) cfg.steps_per_second = (float)atof(argv[++i]);
        else if (!strcmp(a, "-odds") && i + 1 < argc) cfg.rarity_odds = atoi(argv[++i]);
        else if (!strcmp(a, "-snapshot") && i + 1 < argc) snap = argv[++i];
        else if (!strcmp(a, "-seconds") && i + 1 < argc) snap_secs = atof(argv[++i]);
        else if (!strcmp(a, "-joints") && i + 1 < argc) {
            const char *j = argv[++i];
            cfg.joints = !strcmp(j, "elbow") ? CM_ELBOW : !strcmp(j, "ball") ? CM_BALL : !strcmp(j, "cycle") ? CM_CYCLE : CM_MIXED;
        } else if (!strcmp(a, "-rare") && i + 1 < argc) {
            const char *r = argv[++i];
            cfg.rare = !strcmp(r, "valve") ? CRJ_VALVE : !strcmp(r, "both") ? CRJ_BOTH : CRJ_TEAPOT;
        } else usage();
    }
    if (!win && env && !snap) win = (Window)strtoul(env, 0, 0);

    dpy = XOpenDisplay(0);
    if (!dpy) { fprintf(stderr, "conduit: cannot open display\n"); return 1; }
    vi = glXChooseVisual(dpy, DefaultScreen(dpy), attrs);
    if (!vi) { fprintf(stderr, "conduit: no double-buffered RGB visual\n"); return 1; }

    if (root) win = RootWindow(dpy, DefaultScreen(dpy));
    if (!win) {
        XSetWindowAttributes swa;
        swa.colormap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual, AllocNone);
        swa.event_mask = KeyPressMask | StructureNotifyMask;
        win = XCreateWindow(dpy, RootWindow(dpy, vi->screen), 0, 0, 1280, 720, 0, vi->depth, InputOutput,
                            vi->visual, CWColormap | CWEventMask, &swa);
        XStoreName(dpy, win, "Conduit");
        if (!snap) XMapWindow(dpy, win);
        own = 1;
    } else {
        XSelectInput(dpy, win, StructureNotifyMask);
    }
    ctx = glXCreateContext(dpy, vi, 0, True);
    glXMakeCurrent(dpy, win, ctx);
    XGetWindowAttributes(dpy, win, &wa);

    scene = conduit_scene_new(&cfg, (double)wa.width / (wa.height ? wa.height : 1), (unsigned long)time(0) ^ (unsigned long)getpid());
    gl = conduit_gl_new();
    conduit_gl_resize(gl, wa.width, wa.height);

    if (snap) {
        double t;
        for (t = 0; t < snap_secs; t += 1.0 / 30) conduit_scene_tick(scene, 1.0 / 30);
        conduit_gl_draw(gl, scene, cfg.metal);
        glFinish();
        save_ppm(snap, wa.width, wa.height);
        return 0;
    }

    last = fps_t = now_s();
    for (;;) {
        double t, dt;
        while (XPending(dpy)) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == ConfigureNotify) {
                conduit_gl_resize(gl, ev.xconfigure.width, ev.xconfigure.height);
                conduit_scene_set_aspect(scene, (double)ev.xconfigure.width / (ev.xconfigure.height ? ev.xconfigure.height : 1));
            } else if (ev.type == KeyPress && own) {
                KeySym k = XLookupKeysym(&ev.xkey, 0);
                if (k == XK_Escape || k == XK_q) goto done;
            }
        }
        t = now_s(); dt = t - last; last = t;
        conduit_scene_tick(scene, dt);
        conduit_gl_draw(gl, scene, cfg.metal);
        glXSwapBuffers(dpy, win);
        frames++;
        if (fps && t - fps_t >= 2) {
            fprintf(stderr, "conduit: %.1f fps, %d pieces\n", frames / (t - fps_t), conduit_scene_item_count(scene));
            frames = 0; fps_t = t;
        }
        usleep(1000000 / 120);
    }
done:
    conduit_gl_free(gl);
    conduit_scene_free(scene);
    glXMakeCurrent(dpy, None, 0);
    glXDestroyContext(dpy, ctx);
    XCloseDisplay(dpy);
    return 0;
}
