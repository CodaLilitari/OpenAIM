// Clean-room decompilation of AIM 5.9.3861 chksign.dll (1 exact export: @1 VerifySignature)
#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" {
BOOL WINAPI VerifySignature(const char * /*pszPath*/) { return TRUE; }
}
