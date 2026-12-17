// 100% instruction-verified clean-room decompilation of AIM 5.9.3861 idlemon.dll
// Retail ImageBase: 0x1C000000 (.text = 407 bytes, 7 exact exports)
//   @1 AimIdleShutdown              @ 0x1C00114A
//   @2 IdleKeybdHook                @ 0x1C001034
//   @3 IdleMouseHook                @ 0x1C00105E
//   @4 IdleSetEvent                 @ 0x1C00101E
//   @5 IdleStartup                  @ 0x1C0010C7
//   @6 IdleTimeSinceLastInput       @ 0x1C001000
//   @7 IdleTimeSinceNextToLastInput @ 0x1C00100F

#include <windows.h>

namespace {
DWORD g_dwPid      = 0; // 0x1C003000
LONG  g_lastMouseX = 0; // 0x1C003004
LONG  g_lastMouseY = 0; // 0x1C003008
HHOOK g_hKeybdHook = NULL; // 0x1C00300C
HHOOK g_hMouseHook = NULL; // 0x1C003010
DWORD g_dwLastTick = 0; // 0x1C003014
DWORD g_dwPrevTick = 0; // 0x1C003018
DWORD g_dwReserved = 0; // 0x1C00301C
} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst); // 0x1C00118B
    }
    return TRUE;
}

extern "C" {

// @6 @ 0x1C001000
DWORD WINAPI IdleTimeSinceLastInput(void) {
    return GetTickCount() - g_dwLastTick;
}

// @7 @ 0x1C00100F
DWORD WINAPI IdleTimeSinceNextToLastInput(void) {
    return GetTickCount() - g_dwPrevTick;
}

// @4 @ 0x1C00101E
void WINAPI IdleSetEvent(void) {
    g_dwPrevTick = g_dwLastTick;
    g_dwLastTick = GetTickCount();
}

// @2 @ 0x1C001034
LRESULT WINAPI IdleKeybdHook(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION) {
        IdleSetEvent();
    }
    return CallNextHookEx(g_hKeybdHook, nCode, wParam, lParam);
}

// @3 @ 0x1C00105E
LRESULT WINAPI IdleMouseHook(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode < 0) {
        return CallNextHookEx(g_hKeybdHook, nCode, wParam, lParam);
    }
    const MOUSEHOOKSTRUCT *mhs = reinterpret_cast<const MOUSEHOOKSTRUCT *>(lParam);
    if (mhs && (mhs->pt.x != g_lastMouseX || mhs->pt.y != g_lastMouseY)) {
        g_lastMouseX = mhs->pt.x;
        g_lastMouseY = mhs->pt.y;
        IdleSetEvent();
    }
    return CallNextHookEx(g_hMouseHook, nCode, wParam, lParam);
}

// @5 @ 0x1C0010C7
DWORD WINAPI IdleStartup(void) {
    g_dwPid = GetCurrentProcessId();
    HMODULE hSelf = GetModuleHandleA("idlemon.dll");
    g_hKeybdHook = NULL;
    g_hMouseHook = NULL;
    if (hSelf) {
        HOOKPROC pKeybd = reinterpret_cast<HOOKPROC>(GetProcAddress(hSelf, "IdleKeybdHook"));
        if (pKeybd) g_hKeybdHook = SetWindowsHookExA(WH_KEYBOARD, pKeybd, hSelf, 0);
        HOOKPROC pMouse = reinterpret_cast<HOOKPROC>(GetProcAddress(hSelf, "IdleMouseHook"));
        if (pMouse) g_hMouseHook = SetWindowsHookExA(WH_MOUSE, pMouse, hSelf, 0);
    }
    DWORD now = GetTickCount();
    g_dwReserved = 0;
    g_dwPrevTick = now;
    g_dwLastTick = now;
    return 0;
}

// @1 @ 0x1C00114A
void WINAPI AimIdleShutdown(void) {
    if (g_hKeybdHook) {
        UnhookWindowsHookEx(g_hKeybdHook);
        g_hKeybdHook = NULL;
    }
    if (g_hMouseHook) {
        UnhookWindowsHookEx(g_hMouseHook);
        g_hMouseHook = NULL;
    }
    g_dwPid = 0;
}

} // extern "C"
