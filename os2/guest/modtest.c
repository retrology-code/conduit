/* modtest DLLPATH [preview-seconds]: load a DSSaver module the way SSCore does
 * (DosLoadModule + DosQueryProcAddr by name), print its description, and optionally run
 * StartSaving/StopSaving full screen for N seconds. A debugging aid for CondSS.dll.
 * Build: wcl386 -bt=os2 -l=os2v2_pm modtest.c   MIT licence. */
#define INCL_DOS
#define INCL_WIN
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include "../vendor/SSModule.h"

static const char *names[] = { "SSModule_GetModuleDesc", "SSModule_Configure",
    "SSModule_StartSaving", "SSModule_StopSaving", "SSModule_AskUserForPassword",
    "SSModule_ShowWrongPasswordNotification", "SSModule_PauseSaving", "SSModule_ResumeSaving" };

int main(int argc, char **argv)
{
    char fail[260];
    HMODULE hmod;
    PFN pfn[8];
    APIRET rc;
    int i, secs = argc > 2 ? atoi(argv[2]) : 0;
    static SSModuleDesc_t d;
    FILE *out = stdout;
    if (argc > 3) out = fopen(argv[3], "w");
    if (argc < 2) { printf("usage: modtest DLL [seconds] [logfile]\n"); return 2; }
    rc = DosLoadModule(fail, sizeof fail, argv[1], &hmod);
    fprintf(out, "DosLoadModule rc=%lu (%s)\n", rc, rc ? fail : "ok");
    if (rc) return 1;
    for (i = 0; i < 8; i++) {
        rc = DosQueryProcAddr(hmod, 0, names[i], &pfn[i]);
        fprintf(out, "  %-40s rc=%lu\n", names[i], rc);
    }
    rc = ((pfn_SSModule_GetModuleDesc)pfn[0])(&d, "C:\\DSSAVER\\");
    fprintf(out, "GetModuleDesc rc=%lu name='%s' v%d.%02d\n%s\n", rc, d.achModuleName,
            d.iVersionMajor, d.iVersionMinor, d.achModuleDesc);
    if (secs > 0) {
        HAB hab = WinInitialize(0);
        HMQ hmq = WinCreateMsgQueue(hab, 0);
        rc = ((pfn_SSModule_StartSaving)pfn[2])(HWND_DESKTOP, "C:\\DSSAVER\\", 0);
        fprintf(out, "StartSaving rc=%lu\n", rc); fflush(out);
        DosSleep(secs * 1000UL);
        rc = ((pfn_SSModule_StopSaving)pfn[3])();
        fprintf(out, "StopSaving rc=%lu\n", rc);
        WinDestroyMsgQueue(hmq);
        WinTerminate(hab);
    }
    DosFreeModule(hmod);
    if (out != stdout) fclose(out);
    return 0;
}
