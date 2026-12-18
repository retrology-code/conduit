/* replcls OLD NEW [undo]: WinReplaceObjectClass for guests whose RexxUtil lacks
 * SysReplaceObjectClass (Warp 4.52 GA). Used by SETUP2.CMD for DSSaver's WPSSDesktop.
 * Build: wcl386 -bt=os2 -l=os2v2 replcls.c   MIT licence. */
#define INCL_WIN
#include <os2.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    HAB hab;
    BOOL ok;
    if (argc < 3) { printf("usage: replcls OLD NEW [undo]\n"); return 2; }
    hab = WinInitialize(0);
    ok = WinReplaceObjectClass(argv[1], argv[2], argc < 4);
    printf("WinReplaceObjectClass(%s, %s, %s) = %d\n", argv[1], argv[2], argc < 4 ? "TRUE" : "FALSE", ok);
    WinTerminate(hab);
    return ok ? 0 : 1;
}
