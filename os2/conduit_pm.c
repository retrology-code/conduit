/* conduit.exe: Conduit in a plain PM window on OS/2 (test launcher for the DSSaver module).
 *
 *   conduit [-cfg FILE] [-classic] [-joints elbow|ball|mixed|cycle] [-speed N] [-metal]
 *           [-single] [-full] [-seconds N] [-log FILE] [-size WxH]
 *
 * Settings come from Conduit.cfg (same keys as the DSSaver module: rules, joints, multiple,
 * speed, metal): -cfg FILE, else Conduit.cfg next to conduit.exe. Options override the file.
 * -seconds N quits after N seconds; -log FILE appends a frame-rate line on exit.
 * MIT licence, see LICENSE. */
#include "cdview.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WC_CONDUIT "ConduitView"
#define TIMER_ID 1

static cdview view;
static int opened;
static ULONG quit_after_ms;
static const char *logpath;

static MRESULT EXPENTRY client_proc(HWND hwnd, ULONG msg, MPARAM mp1, MPARAM mp2)
{
    switch (msg) {
    case WM_SIZE:
        if (opened) cdview_resize(&view, SHORT1FROMMP(mp2), SHORT2FROMMP(mp2));
        break;
    case WM_TIMER:
        if (SHORT1FROMMP(mp1) == TIMER_ID) {
            if (opened) cdview_frame(&view);
            if (quit_after_ms && cdview_ms() - view.t_start >= quit_after_ms)
                WinPostMsg(hwnd, WM_QUIT, 0, 0);
            return 0;
        }
        break;
    case WM_PAINT: {
        RECTL r;
        HPS hps = WinBeginPaint(hwnd, NULLHANDLE, &r);
        if (!opened) WinFillRect(hps, &r, CLR_BLACK);
        WinEndPaint(hps);
        if (opened) cdview_frame(&view);
        return 0;
    }
    case WM_ERASEBACKGROUND:
        return (MRESULT)FALSE;
    case WM_CHAR:
        if (!(SHORT1FROMMP(mp1) & KC_KEYUP) && (SHORT1FROMMP(mp1) & KC_VIRTUALKEY)
            && SHORT2FROMMP(mp2) == VK_ESC) {
            WinPostMsg(hwnd, WM_QUIT, 0, 0);
            return (MRESULT)TRUE;
        }
        break;
    }
    return WinDefWindowProc(hwnd, msg, mp1, mp2);
}

int main(int argc, char **argv)
{
    HAB hab;
    HMQ hmq;
    QMSG qmsg;
    HWND frame, client;
    ULONG fcf = FCF_TITLEBAR | FCF_SYSMENU | FCF_SIZEBORDER | FCF_MINMAX | FCF_TASKLIST;
    cconfig cfg;
    int i, full = 0, w = 480, h = 360, rc = 0;

    conduit_default_config(&cfg);
    {
        char path[CCHMAXPATH];
        const char *cfgfile = NULL;
        for (i = 1; i + 1 < argc; i++)
            if (!strcmp(argv[i], "-cfg")) cfgfile = argv[i + 1];
        if (!cfgfile && strlen(argv[0]) + 12 < sizeof path) {   /* Conduit.cfg beside the exe */
            char *slash;
            strcpy(path, argv[0]);
            slash = strrchr(path, '\\');
            if (slash) { strcpy(slash + 1, "Conduit.cfg"); cfgfile = path; }
        }
        cdview_load_config(&cfg, cfgfile, NULL);
    }
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-cfg") && i + 1 < argc) i++;
        else if (!strcmp(a, "-full")) full = 1;
        else if (!strcmp(a, "-metal")) cfg.metal = 1;
        else if (!strcmp(a, "-classic")) cfg.rules = CR_CLASSIC;
        else if (!strcmp(a, "-single")) cfg.multiple = 0;
        else if (!strcmp(a, "-seconds") && i + 1 < argc) quit_after_ms = (ULONG)(atof(argv[++i]) * 1000);
        else if (!strcmp(a, "-log") && i + 1 < argc) logpath = argv[++i];
        else if (!strcmp(a, "-size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &w, &h);
        else if (i + 1 < argc && cdview_setting(&cfg, a, argv[i + 1])) i++;
    }

    hab = WinInitialize(0);
    hmq = WinCreateMsgQueue(hab, 0);
    WinRegisterClass(hab, WC_CONDUIT, client_proc, CS_SIZEREDRAW | CS_MOVENOTIFY, 0);
    frame = WinCreateStdWindow(HWND_DESKTOP, 0, &fcf, WC_CONDUIT, "Conduit", 0,
                               NULLHANDLE, 0, &client);
    if (full) {
        WinSetWindowPos(frame, HWND_TOP, 0, 0, WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN),
                        WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN),
                        SWP_SIZE | SWP_MOVE | SWP_SHOW | SWP_ACTIVATE | SWP_ZORDER);
        WinSetWindowPos(client, HWND_TOP, 0, 0, WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN),
                        WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN), SWP_SIZE | SWP_MOVE);
    } else {
        RECTL r;
        r.xLeft = 0; r.yBottom = 0; r.xRight = w; r.yTop = h;
        WinCalcFrameRect(frame, &r, FALSE);
        WinSetWindowPos(frame, HWND_TOP, 40, 40, r.xRight - r.xLeft, r.yTop - r.yBottom,
                        SWP_SIZE | SWP_MOVE | SWP_SHOW | SWP_ACTIVATE | SWP_ZORDER);
    }

    if (cdview_open(&view, hab, client, &cfg) == 0) {
        opened = 1;
        WinStartTimer(hab, client, TIMER_ID, 20);
        while (WinGetMsg(hab, &qmsg, NULLHANDLE, 0, 0))
            WinDispatchMsg(hab, &qmsg);
        WinStopTimer(hab, client, TIMER_ID);
    } else {
        WinMessageBox(HWND_DESKTOP, frame, view.err, "Conduit: OpenGL unavailable", 0,
                      MB_OK | MB_ERROR | MB_MOVEABLE);
        rc = 1;
    }
    if (logpath) {
        FILE *f = fopen(logpath, "a");
        if (f) {
            ULONG el = cdview_ms() - view.t_start;
            char desc[96];
            cdview_describe(&cfg, desc);
            fprintf(f, "conduit: %s\n", desc);
            if (rc) fprintf(f, "conduit: error: %s\n", view.err);
            else fprintf(f, "conduit: %dx%d %s-buffered, %lu frames in %lu ms = %.2f fps (last 5 s %.2f)\n",
                         view.w, view.h, view.dbl ? "double" : "single", view.frames_total, el,
                         el ? view.frames_total * 1000.0 / el : 0.0, view.fps);
            fclose(f);
        }
    }
    cdview_close(&view);
    WinDestroyWindow(frame);
    WinDestroyMsgQueue(hmq);
    WinTerminate(hab);
    return rc;
}
