/* Conduit as a module for Doodle's Screen Saver (DSSaver) on OS/2.
 *
 * The module contract (SSModule.h, EDM/2 "Creating modules for Doodle's Screen Saver"):
 * StartSaving starts a saver thread, waits until that thread reports whether its window was
 * created, and returns. The thread owns a message queue, the window, the PGL context and an
 * animation timer. StopSaving posts WM_QUIT to the thread's queue and waits for it to tear
 * everything down. Full screen: a WS_TOPMOST, system-modal window over the whole desktop,
 * pointer hidden. Preview: a child window filling the settings page's preview rectangle.
 *
 * Settings: <home>\Conduit.cfg, key=value lines, edited by the Configure dialog (ssconduit.rc)
 *   rules=nt4|classic   joints=elbow|ball|mixed|cycle   speed=N   multiple=0|1   metal=0|1
 *   log=1 appends a frame-rate line per session to <home>\Conduit.log
 *
 * MIT licence, see LICENSE. SSModule.h is Doodle's LGPL-2.1 public header, unmodified, in vendor/. */
#include "cdview.h"
#include <process.h>
#include <stdio.h>
#include <string.h>
#include "vendor/SSModule.h"
#include "cdconfig.h"

#define SAVERWINDOW_CLASS  "ConduitSaverWindow"
#define TIMER_ID           1
#ifndef WS_TOPMOST
#define WS_TOPMOST         0x00200000L   /* Warp 4 PM; not in every toolkit header */
#endif
#define WM_CD_PAUSE        (WM_USER + 0x100)
#define WM_CD_RESUME       (WM_USER + 0x101)

enum { ST_IDLE, ST_STARTING, ST_RUNNING, ST_FAILED };

static volatile int state = ST_IDLE;
static TID tid;
static HMQ hmq_saver;
static HWND hwnd_saver, hwnd_parent;
static int preview;
static char home[CCHMAXPATH];
static cdview view;
static int view_ok;
static int paused;
static int log_fps;
static HMODULE hmod_self;

static void cfg_path(char *path, size_t size, const char *home_dir)
{
    path[0] = 0;
    if (home_dir && strlen(home_dir) + 12 < size) {
        strcpy(path, home_dir);
        if (*path && path[strlen(path) - 1] != '\\') strcat(path, "\\");
        strcat(path, "Conduit.cfg");
    }
}

static void load_settings(cconfig *cfg)
{
    char path[CCHMAXPATH + 32];
    conduit_default_config(cfg);
    cfg_path(path, sizeof path, home);
    if (path[0]) cdview_load_config(cfg, path, &log_fps);
}

/* log=1 in Conduit.cfg: append one frame-rate line per saving session to <home>\Conduit.log */
static void write_log(void)
{
    char path[CCHMAXPATH + 32], desc[96];
    FILE *f;
    ULONG el = cdview_ms() - view.t_start;
    if (strlen(home) + 16 >= sizeof path) return;
    strcpy(path, home);
    strcat(path, "Conduit.log");
    if (!(f = fopen(path, "a"))) return;
    cdview_describe(&view.cfg, desc);
    fprintf(f, "Conduit module (%s): %dx%d %s-buffered, %lu frames in %lu ms = %.2f fps; %s\n",
            preview ? "preview" : "full screen", view.w, view.h, view.dbl ? "double" : "single",
            view.frames_total, el, el ? view.frames_total * 1000.0 / el : 0.0, desc);
    fclose(f);
}

static MRESULT EXPENTRY saver_proc(HWND hwnd, ULONG msg, MPARAM mp1, MPARAM mp2)
{
    switch (msg) {
    case WM_ADJUSTWINDOWPOS:
        if (!preview) {   /* stay on top of everything (as DSSaver's own modules do) */
            PSWP p = (PSWP)PVOIDFROMMP(mp1);
            WinSetWindowBits(hwnd, QWL_STYLE, WS_TOPMOST, WS_TOPMOST);
            p->hwndInsertBehind = HWND_TOP;
        }
        break;
    case WM_SIZE:
        if (view_ok) cdview_resize(&view, SHORT1FROMMP(mp2), SHORT2FROMMP(mp2));
        break;
    case WM_TIMER:
        if (SHORT1FROMMP(mp1) == TIMER_ID) {
            if (view_ok && !paused) cdview_frame(&view);
            return 0;
        }
        break;
    case WM_ERASEBACKGROUND:
        return (MRESULT)FALSE;
    case WM_PAINT: {
        RECTL r;
        HPS hps = WinBeginPaint(hwnd, NULLHANDLE, &r);
        if (!view_ok) {
            WinQueryWindowRect(hwnd, &r);
            WinFillRect(hps, &r, CLR_BLACK);
            if (preview)
                WinDrawText(hps, -1, (PCH)(view.err[0] ? view.err : "OpenGL unavailable"), &r,
                            CLR_WHITE, CLR_BLACK, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        }
        WinEndPaint(hps);
        if (view_ok && !paused) cdview_frame(&view);
        return 0;
    }
    case WM_CD_PAUSE:
        paused = 1;
        return (MRESULT)SSMODULE_NOERROR;
    case WM_CD_RESUME:
        paused = 0;
        if (view_ok) cdview_restart_clock(&view);
        return (MRESULT)SSMODULE_NOERROR;
    }
    return WinDefWindowProc(hwnd, msg, mp1, mp2);
}

static void saver_thread(void *arg)
{
    HAB hab;
    QMSG qmsg;
    cconfig cfg;
    HWND hwnd_old_focus = NULLHANDLE, hwnd_old_sysmodal = NULLHANDLE;
    (void)arg;

    DosSetPriority(PRTYS_THREAD, PRTYC_REGULAR, +5, 0);
    hab = WinInitialize(0);
    hmq_saver = WinCreateMsgQueue(hab, 0);
    if (!hmq_saver) { WinTerminate(hab); state = ST_FAILED; _endthread(); return; }
    WinCancelShutdown(hmq_saver, TRUE);
    WinRegisterClass(hab, SAVERWINDOW_CLASS, saver_proc,
                     CS_SIZEREDRAW | CS_CLIPCHILDREN | CS_CLIPSIBLINGS, 0);

    if (preview) {
        RECTL r;
        WinQueryWindowRect(hwnd_parent, &r);
        hwnd_saver = WinCreateWindow(hwnd_parent, SAVERWINDOW_CLASS, "Conduit preview",
                                     WS_VISIBLE, 0, 0, r.xRight - r.xLeft, r.yTop - r.yBottom,
                                     hwnd_parent, HWND_TOP, 0x9ffe, NULL, NULL);
    } else {
        hwnd_old_focus = WinQueryFocus(HWND_DESKTOP);
        hwnd_old_sysmodal = WinQuerySysModalWindow(HWND_DESKTOP);
        hwnd_saver = WinCreateWindow(HWND_DESKTOP, SAVERWINDOW_CLASS, "Conduit",
                                     WS_VISIBLE | WS_TOPMOST, 0, 0,
                                     (LONG)WinQuerySysValue(HWND_DESKTOP, SV_CXSCREEN),
                                     (LONG)WinQuerySysValue(HWND_DESKTOP, SV_CYSCREEN),
                                     HWND_DESKTOP, HWND_TOP, 0x9fff, NULL, NULL);
        if (hwnd_saver) {
            WinSetSysModalWindow(HWND_DESKTOP, hwnd_saver);
            WinSetFocus(HWND_DESKTOP, hwnd_saver);
            WinShowPointer(HWND_DESKTOP, FALSE);
        }
    }
    if (!hwnd_saver) {
        WinDestroyMsgQueue(hmq_saver); hmq_saver = NULLHANDLE;
        WinTerminate(hab);
        state = ST_FAILED;
        _endthread();
        return;
    }

    load_settings(&cfg);
    view_ok = cdview_open(&view, hab, hwnd_saver, &cfg) == 0;
    /* Without OpenGL the saver still blanks the screen (black window) rather than failing. */
    paused = 0;
    state = ST_RUNNING;
    WinInvalidateRect(hwnd_saver, NULL, FALSE);
    WinStartTimer(hab, hwnd_saver, TIMER_ID, 20);

    while (WinGetMsg(hab, &qmsg, NULLHANDLE, 0, 0))
        WinDispatchMsg(hab, &qmsg);

    WinStopTimer(hab, hwnd_saver, TIMER_ID);
    if (view_ok && log_fps) write_log();
    if (view_ok) { cdview_close(&view); view_ok = 0; }
    if (!preview) {
        WinShowPointer(HWND_DESKTOP, TRUE);
        WinSetSysModalWindow(HWND_DESKTOP, hwnd_old_sysmodal);
    }
    WinDestroyWindow(hwnd_saver);
    hwnd_saver = NULLHANDLE;
    if (!preview && hwnd_old_focus) WinSetFocus(HWND_DESKTOP, hwnd_old_focus);
    WinDestroyMsgQueue(hmq_saver);
    hmq_saver = NULLHANDLE;
    WinTerminate(hab);
    _endthread();
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_GetModuleDesc(SSModuleDesc_p d, char *pchHomeDirectory)
{
    (void)pchHomeDirectory;
    if (!d) return SSMODULE_ERROR_INVALIDPARAMETER;
    d->iVersionMajor = 1;
    d->iVersionMinor = 0;
    strcpy(d->achModuleName, "Conduit");
    strcpy(d->achModuleDesc,
           "Pipes grow through a 3D grid, turn, branch and fill the screen, then fade and start again.\n"
           "OpenGL (IBM OpenGL 1.1 for OS/2). Configure sets rules, joints, pipes, speed and finish.\n"
           "Conduit is an original by Retrology (MIT licence).");
    d->bConfigurable = 1;
    d->bSupportsPasswordProtection = 0;
    return SSMODULE_NOERROR;
}

/* ---- Settings dialog (resource DLG_CONFIG in ssconduit.rc) ---------------------------- */

static void enable_pipes(HWND dlg, int classic)
{
    /* Classic (NT 3.51) rules grow one pipe at a time (spec section 13) */
    WinEnableControl(dlg, GB_PIPES, !classic);
    WinEnableControl(dlg, RB_SINGLE, !classic);
    WinEnableControl(dlg, RB_MULTIPLE, !classic);
}

static MRESULT EXPENTRY config_proc(HWND dlg, ULONG msg, MPARAM mp1, MPARAM mp2)
{
    static const USHORT joint_ids[] = { RB_ELBOW, RB_BALL, RB_MIXED, RB_CYCLE };
    cconfig *c = (cconfig *)WinQueryWindowPtr(dlg, QWL_USER);
    switch (msg) {
    case WM_INITDLG: {
        SWP sd, so;
        int sp;
        c = (cconfig *)PVOIDFROMMP(mp2);
        WinSetWindowPtr(dlg, QWL_USER, c);
        WinCheckButton(dlg, c->rules == CR_CLASSIC ? RB_CLASSIC : RB_NT4, TRUE);
        WinCheckButton(dlg, joint_ids[c->joints >= CM_ELBOW && c->joints <= CM_CYCLE ? c->joints : CM_MIXED], TRUE);
        WinCheckButton(dlg, c->multiple ? RB_MULTIPLE : RB_SINGLE, TRUE);
        WinCheckButton(dlg, c->metal ? RB_METAL : RB_ENAMEL, TRUE);
        sp = (int)(c->steps_per_second + 0.5f);
        if (sp < SPEED_MIN) sp = SPEED_MIN;
        if (sp > SPEED_MAX) sp = SPEED_MAX;
        WinSendDlgItemMsg(dlg, SPB_SPEED, SPBM_SETLIMITS, MPFROMLONG(SPEED_MAX), MPFROMLONG(SPEED_MIN));
        WinSendDlgItemMsg(dlg, SPB_SPEED, SPBM_SETCURRENTVALUE, MPFROMLONG(sp), 0);
        WinSendDlgItemMsg(dlg, SPB_SPEED, SPBM_SETTEXTLIMIT, MPFROMSHORT(2), 0);
        enable_pipes(dlg, c->rules == CR_CLASSIC);
        /* centre over the owner (the DSSaver settings page) */
        WinQueryWindowPos(dlg, &sd);
        WinQueryWindowPos(HWND_DESKTOP, &so);
        WinSetWindowPos(dlg, HWND_TOP, (so.cx - sd.cx) / 2, (so.cy - sd.cy) / 2, 0, 0, SWP_MOVE);
        /* Focus the checked Rules button ourselves and return TRUE: left to the dialog
         * manager, focus lands on the first tab stop (NT 4.0), and an auto radio button that
         * gets the focus also gets checked, silently resetting Classic to NT 4.0. */
        WinSetFocus(HWND_DESKTOP, WinWindowFromID(dlg, c->rules == CR_CLASSIC ? RB_CLASSIC : RB_NT4));
        return (MRESULT)TRUE;
    }
    case WM_CONTROL:
        if ((SHORT1FROMMP(mp1) == RB_NT4 || SHORT1FROMMP(mp1) == RB_CLASSIC)
            && (SHORT2FROMMP(mp1) == BN_CLICKED || SHORT2FROMMP(mp1) == BN_DBLCLICKED))
            enable_pipes(dlg, SHORT1FROMMP(mp1) == RB_CLASSIC);
        return 0;
    case WM_COMMAND:
        if (SHORT1FROMMP(mp1) == DID_OK && c) {
            LONG sp = 0;
            int j;
            c->rules = WinQueryButtonCheckstate(dlg, RB_CLASSIC) ? CR_CLASSIC : CR_NT4;
            for (j = 0; j < 4; j++)
                if (WinQueryButtonCheckstate(dlg, joint_ids[j])) c->joints = (cjoint_mode)j;
            c->multiple = WinQueryButtonCheckstate(dlg, RB_MULTIPLE) ? 1 : 0;
            c->metal = WinQueryButtonCheckstate(dlg, RB_METAL) ? 1 : 0;
            WinSendDlgItemMsg(dlg, SPB_SPEED, SPBM_QUERYVALUE, MPFROMP(&sp),
                              MPFROM2SHORT(0, SPBQ_ALWAYSUPDATE));
            if (sp < SPEED_MIN) sp = SPEED_MIN;
            if (sp > SPEED_MAX) sp = SPEED_MAX;
            c->steps_per_second = (float)sp;
            WinDismissDlg(dlg, DID_OK);
            return 0;
        }
        if (SHORT1FROMMP(mp1) == DID_CANCEL) { WinDismissDlg(dlg, DID_CANCEL); return 0; }
        break;
    }
    return WinDefDlgProc(dlg, msg, mp1, mp2);
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_Configure(HWND hwndOwner, char *pchHomeDirectory)
{
    char path[CCHMAXPATH + 32];
    cconfig cfg;
    ULONG rc;
    int log = 0;
    cfg_path(path, sizeof path, pchHomeDirectory);
    if (!path[0]) return SSMODULE_ERROR_INVALIDPARAMETER;
    conduit_default_config(&cfg);
    cdview_load_config(&cfg, path, &log);
    rc = WinDlgBox(HWND_DESKTOP, hwndOwner, config_proc, hmod_self, DLG_CONFIG, &cfg);
    if (rc == DID_ERROR) return SSMODULE_ERROR_INTERNALERROR;
    if (rc != DID_OK) return SSMODULE_ERROR_USERPRESSEDCANCEL;
    return cdview_save_config(&cfg, path) == 0 ? SSMODULE_NOERROR : SSMODULE_ERROR_INTERNALERROR;
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_StartSaving(HWND hwndParent, char *pchHomeDirectory, int bPreviewMode)
{
    int t;
    if (state == ST_RUNNING || state == ST_STARTING) return SSMODULE_ERROR_ALREADYRUNNING;
    hwnd_parent = hwndParent;
    preview = bPreviewMode;
    home[0] = 0;
    if (pchHomeDirectory && strlen(pchHomeDirectory) < sizeof home) strcpy(home, pchHomeDirectory);

    state = ST_STARTING;
    t = _beginthread(saver_thread, NULL, 1024 * 1024, NULL);
    if (t == -1) { state = ST_IDLE; return SSMODULE_ERROR_INTERNALERROR; }
    tid = (TID)t;
    while (state == ST_STARTING) DosSleep(32);
    if (state != ST_RUNNING) {
        DosWaitThread(&tid, DCWW_WAIT);
        state = ST_IDLE;
        return SSMODULE_ERROR_INTERNALERROR;
    }
    return SSMODULE_NOERROR;
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_StopSaving(void)
{
    if (state != ST_RUNNING) return SSMODULE_ERROR_NOTRUNNING;
    WinPostQueueMsg(hmq_saver, WM_QUIT, 0, 0);
    DosWaitThread(&tid, DCWW_WAIT);
    state = ST_IDLE;
    return SSMODULE_NOERROR;
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_AskUserForPassword(int iPwdBuffSize, char *pchPwdBuff)
{
    (void)iPwdBuffSize; (void)pchPwdBuff;
    return SSMODULE_ERROR_NOTSUPPORTED;
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_ShowWrongPasswordNotification(void)
{
    return SSMODULE_ERROR_NOTSUPPORTED;
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_PauseSaving(void)
{
    if (state != ST_RUNNING) return SSMODULE_ERROR_NOTRUNNING;
    return (int)WinSendMsg(hwnd_saver, WM_CD_PAUSE, 0, 0);
}

SSMODULEDECLSPEC int SSMODULECALL SSModule_ResumeSaving(void)
{
    if (state != ST_RUNNING) return SSMODULE_ERROR_NOTRUNNING;
    return (int)WinSendMsg(hwnd_saver, WM_CD_RESUME, 0, 0);
}

/* DLL init/term (INITINSTANCE TERMINSTANCE): make sure the saver thread is gone at unload. */
unsigned APIENTRY LibMain(unsigned hmod, unsigned termination)
{
    if (!termination) hmod_self = (HMODULE)hmod;
    if (termination && state == ST_RUNNING) SSModule_StopSaving();
    return 1;
}
