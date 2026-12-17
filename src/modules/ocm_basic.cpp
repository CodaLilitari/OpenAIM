// Clean-room OCM (OSCAR Client Module) plugin scaffold matching retail AIM 5.9.3861
// 2-export OCMs: Admin.ocm (0x11800000), oscmain.ocm (0x11000000), stats.ocm (0x11E00000).
#include <windows.h>

namespace {
bool g_ocmOpen = false;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" {
int WINAPI OCMClose(void) { g_ocmOpen = false; return 0; }
int WINAPI OCMOpen(void * /*pContext*/) { g_ocmOpen = true; return 0; }
}
