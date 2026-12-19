// Run next to the newly built aim.exe, preferably on a private test desktop.
// This test uses no server, clipboard, desktop capture or global input.
#include "../src/aim/art.h"
#include <commctrl.h>
#include <cstdio>
#include <cstring>

namespace {
using namespace classic;
PROCESS_INFORMATION child{};

HWND Find(const char *cls) {
    for (int n = 0; n < 100; ++n) {
        HWND window = nullptr;
        while ((window = FindWindowExA(nullptr, window, cls, nullptr))) {
            DWORD owner = 0;
            GetWindowThreadProcessId(window, &owner);
            if (owner == child.dwProcessId && IsWindowVisible(window)) return window;
        }
        Sleep(30);
    }
    return nullptr;
}

bool Has(HWND window, const char *part) {
    char text[512]{};
    SendMessageA(window, WM_GETTEXT, sizeof(text), reinterpret_cast<LPARAM>(text));
    return std::strstr(text, part) != nullptr;
}

bool Verify() {
#define CHECK(condition)                                                                                   \
    do {                                                                                                   \
        if (!(condition)) {                                                                                \
            std::printf("FAIL %s\n", #condition);                                                          \
            return false;                                                                                  \
        }                                                                                                  \
    } while (0)
    auto sign = Find("OpenAimSignOn");
    CHECK(sign);
    CHECK(!IsWindowEnabled(GetDlgItem(sign, Password)));
    CHECK(!IsWindowEnabled(GetDlgItem(sign, SavePass)));
    SendDlgItemMessageA(sign, ScreenName, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("LocalTest"));
    SendMessageA(sign, WM_COMMAND, SignOn, 0);
    auto main = Find("OpenAimBuddyList");
    CHECK(main && Has(main, "LocalTest"));
    PostMessageA(main, WM_COMMAND, Artwork, 0);
    auto artwork = Find("#32770");
    CHECK(artwork && Has(artwork, "Artwork"));
    SendMessageA(artwork, WM_COMMAND, IDCANCEL, 0);
    auto tree = GetDlgItem(main, Roster);
    CHECK(TreeView_GetCount(tree) >= 6);
    auto group = TreeView_GetRoot(tree);
    auto first = TreeView_GetChild(tree, group);
    CHECK(first && TreeView_SelectItem(tree, first));
    SendMessageA(main, WM_COMMAND, Im, 0);
    auto im = Find("OpenAimImWindow");
    CHECK(im && Has(im, "Darkahn") && Has(im, "LocalTest"));
    CHECK(!IsWindowEnabled(GetDlgItem(im, Send)));
    auto edit = GetDlgItem(im, Input);
    SendMessageA(edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("a local message"));
    CHECK(IsWindowEnabled(GetDlgItem(im, Send)));
    SendMessageA(im, WM_COMMAND, Send, 0);
    CHECK(Has(GetDlgItem(im, History), "a local message"));
    CHECK(!IsWindowEnabled(GetDlgItem(im, Send)));
    RECT before{}, after{};
    GetWindowRect(edit, &before);
    SetWindowPos(im, nullptr, 0, 0, 650, 390, SWP_NOMOVE | SWP_NOZORDER);
    GetWindowRect(edit, &after);
    CHECK(after.right - after.left > before.right - before.left);
    SendMessageA(main, WM_COMMAND, Chat, 0);
    auto room = Find("OpenAimChatRoom");
    CHECK(room && GetDlgItem(room, People));
    SendDlgItemMessageA(room, Input, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("room test"));
    SendMessageA(room, WM_COMMAND, Send, 0);
    CHECK(Has(GetDlgItem(room, History), "room test"));
    CHECK(!Has(GetDlgItem(im, History), "room test"));
    SendMessageA(main, WM_COMMAND, Away, 0);
    CHECK(Has(GetDlgItem(main, Status), "Away"));
    SendMessageA(main, WM_COMMAND, SignOff, 0);
    sign = Find("OpenAimSignOn");
    CHECK(sign && !IsWindow(im) && !IsWindow(room) && !IsWindowVisible(main));
    SendMessageA(sign, WM_CLOSE, 0, 0);
    CHECK(WaitForSingleObject(child.hProcess, 5000) == WAIT_OBJECT_0);
    return true;
}
} // namespace

int main() {
    STARTUPINFOA info{};
    info.cb = sizeof(info);
    char cmd[] = "aim.exe --built-in";
    if (!CreateProcessA(".\\aim.exe", cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child))
        return 1;
    bool passed = Verify();
    if (!passed) TerminateProcess(child.hProcess, 1);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    if (passed) std::puts("PASS Sign On / Buddy List / IM / resize / room / Away / Sign Off");
    return passed ? 0 : 1;
}
