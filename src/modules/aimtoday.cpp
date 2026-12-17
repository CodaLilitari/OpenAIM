// Clean-room ad-free replacement for AIM 5.9.3861 AIMToday.dll
// Retail ImageBase: 0x10000000 (PDB: c:\aoldev\clientdev\picasso\src\AIMToday\Release\AIMToday.pdb)
// 6 exact exports (@1..@6): AIMToday_createWindow..AIMToday_uninit.

#include <windows.h>

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" {

HWND WINAPI AIMToday_createWindow(HWND /*hParent*/) { return NULL; }
BOOL WINAPI AIMToday_destroyWindow(HWND /*hwnd*/) { return TRUE; }
BOOL WINAPI AIMToday_init(void) { return TRUE; }
BOOL WINAPI AIMToday_navigateWindowTo(HWND /*hwnd*/, const char * /*url*/) { return TRUE; }
BOOL WINAPI AIMToday_showWindow(HWND /*hwnd*/, int /*nCmdShow*/) { return TRUE; }
BOOL WINAPI AIMToday_uninit(void) { return TRUE; }

} // extern "C"
