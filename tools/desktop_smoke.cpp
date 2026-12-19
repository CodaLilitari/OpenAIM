// Run next to the newly built aim.exe, preferably on a private test desktop.
// This test uses no server, clipboard, desktop capture or global input.
#include "../src/aim/art.h"
#include <commctrl.h>
#include <cstdio>
#include <cstring>

namespace {
using namespace classic;
PROCESS_INFORMATION child{};

bool Has(HWND window, const char *part);

HWND Find(const char *cls, const char *title = nullptr) {
    for (int n = 0; n < 100; ++n) {
        HWND window = nullptr;
        while ((window = FindWindowExA(nullptr, window, cls, nullptr))) {
            DWORD owner = 0;
            GetWindowThreadProcessId(window, &owner);
            if (owner == child.dwProcessId && IsWindowVisible(window) && (!title || Has(window, title)))
                return window;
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

bool CheckRoster(HWND main, HWND tree) {
    SendMessageA(main, WM_COMMAND, Setup, 0);
    auto rows = TreeView_GetCount(tree);
    PostMessageA(main, WM_COMMAND, Add, 0);
    auto add = Find("#32770", "Add Buddies");
    if (!add) return false;
    PostMessageA(add, WM_COMMAND, 551, 0);
    auto group = Find("#32770", "New Group");
    if (!group) return false;
    SendDlgItemMessageA(group, 370, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Friends"));
    SendMessageA(group, WM_COMMAND, IDOK, 0);
    if (SendDlgItemMessageA(add, 227, CB_GETCOUNT, 0, 0) != 4) return false;
    SendMessageA(add, WM_COMMAND, IDCANCEL, 0);
    if (TreeView_GetCount(tree) != rows) return false;

    PostMessageA(main, WM_COMMAND, AddGroup, 0);
    group = Find("#32770", "New Group");
    if (!group) return false;
    SendDlgItemMessageA(group, 370, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Friends"));
    SendMessageA(group, WM_COMMAND, IDOK, 0);
    if (TreeView_GetCount(tree) != rows + 1) return false;

    PostMessageA(main, WM_COMMAND, Add, 0);
    add = Find("#32770", "Add Buddies");
    if (!add || SendDlgItemMessageA(add, 227, CB_GETCURSEL, 0, 0) != 3) return false;
    SendDlgItemMessageA(add, 498, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Raven\r\nraven"));
    SendMessageA(add, WM_COMMAND, IDOK, 0);
    if (!Has(GetDlgItem(add, 721), "duplicate") || TreeView_GetCount(tree) != rows + 1) return false;
    SendDlgItemMessageA(add, 498, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Raven\r\nRain"));
    SendMessageA(add, WM_COMMAND, IDOK, 0);
    if (TreeView_GetCount(tree) != rows + 3) return false;

    PostMessageA(main, WM_COMMAND, Mobile, 0);
    auto phone = Find("#32770", "Specify Mobile Number");
    if (!phone) return false;
    SendDlgItemMessageA(phone, 1693, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("2025550142"));
    SendDlgItemMessageA(phone, 1702, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Home"));
    SendMessageA(phone, WM_COMMAND, IDOK, 0);
    if (TreeView_GetCount(tree) != rows + 4) return false;
    auto selected = TreeView_GetSelection(tree);
    auto parent = TreeView_GetParent(tree, selected);
    if (!parent || TreeView_GetNextSibling(tree, parent)) return false;
    SendMessageA(main, WM_COMMAND, ReturnToList, 0);
    return !IsWindowVisible(GetDlgItem(main, Add)) && IsWindowVisible(GetDlgItem(main, Im));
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
    CHECK(CheckRoster(main, tree));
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
    if (passed)
        std::puts("PASS Sign On / group, batch, cancel and mobile / Buddy List / IM / resize / room / Away "
                  "/ Sign Off");
    return passed ? 0 : 1;
}
