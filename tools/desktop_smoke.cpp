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

HWND Find(const char *cls, const char *title = nullptr, HWND parent = nullptr) {
    for (int n = 0; n < 100; ++n) {
        HWND window = nullptr;
        while ((window = FindWindowExA(nullptr, window, cls, nullptr))) {
            DWORD owner = 0;
            GetWindowThreadProcessId(window, &owner);
            if (owner == child.dwProcessId && IsWindowVisible(window) &&
                (!parent || GetWindow(window, GW_OWNER) == parent) && (!title || Has(window, title)))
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

// EndDialog can return to the sender before the child finishes updating its owner.
template <typename Ready> bool Await(Ready ready) {
    for (int i = 0; i < 100; ++i) {
        if (ready()) return true;
        Sleep(15);
    }
    return false;
}

bool Rows(HWND tree, unsigned count) {
    return Await([&] { return TreeView_GetCount(tree) == count; });
}

void Click(HWND h, int id) {
    SendDlgItemMessageA(h, id, BM_CLICK, 0, 0);
}

HWND OpenPrivacy(HWND main) {
    PostMessageA(GetDlgItem(main, Roster), WM_KEYDOWN, VK_F3, 0);
    auto shell = Find("#32770", "LocalTest's OpenAIM Preferences");
    if (shell && Await([&] { return GetDlgItem(shell, 292) != nullptr; })) return shell;
    return nullptr;
}

bool SetContactRule(HWND main, int id) {
    auto shell = OpenPrivacy(main);
    if (!shell) return false;
    Click(GetDlgItem(shell, 292), id);
    SendMessageA(shell, WM_COMMAND, IDOK, 0);
    return Await([&] { return !IsWindow(shell) && IsWindowEnabled(main); });
}

bool MakeGroup(HWND main, const char *name) {
    PostMessageA(main, WM_COMMAND, AddGroup, 0);
    auto group = Find("#32770", "New Group");
    if (!group) return false;
    SendDlgItemMessageA(group, 370, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(name));
    SendMessageA(group, WM_COMMAND, IDOK, 0);
    return true;
}

bool AddTestMobile(HWND main) {
    PostMessageA(main, WM_COMMAND, Mobile, 0);
    auto phone = Find("#32770", "Specify Mobile Number");
    if (!phone) return false;
    SendDlgItemMessageA(phone, 1693, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("2025550142"));
    SendDlgItemMessageA(phone, 1702, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Home"));
    SendMessageA(phone, WM_COMMAND, IDOK, 0);
    return true;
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
    if (!Await([&] { return SendDlgItemMessageA(add, 227, CB_GETCOUNT, 0, 0) == 4; })) return false;
    SendMessageA(add, WM_COMMAND, IDCANCEL, 0);
    if (TreeView_GetCount(tree) != rows) return false;

    if (!MakeGroup(main, "Friends") || !Rows(tree, rows + 1)) return false;

    PostMessageA(main, WM_COMMAND, Add, 0);
    add = Find("#32770", "Add Buddies");
    if (!add || SendDlgItemMessageA(add, 227, CB_GETCURSEL, 0, 0) != 3) return false;
    SendDlgItemMessageA(add, 498, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Raven\r\nraven"));
    SendMessageA(add, WM_COMMAND, IDOK, 0);
    if (!Has(GetDlgItem(add, 721), "duplicate") || TreeView_GetCount(tree) != rows + 1) return false;
    SendDlgItemMessageA(add, 498, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Raven\r\nRain"));
    SendMessageA(add, WM_COMMAND, IDOK, 0);
    if (!Rows(tree, rows + 3)) return false;

    if (!AddTestMobile(main) || !Rows(tree, rows + 4)) return false;
    if (!Await([&] {
            auto parent = TreeView_GetParent(tree, TreeView_GetSelection(tree));
            return parent && !TreeView_GetNextSibling(tree, parent);
        }))
        return false;
    SendMessageA(main, WM_COMMAND, ReturnToList, 0);
    return !IsWindowVisible(GetDlgItem(main, Add)) && IsWindowVisible(GetDlgItem(main, Im));
}

bool Launch() {
    STARTUPINFOA info{};
    info.cb = sizeof(info);
    // Keep the child on the same desktop as the test runner.
    char desktop[256]{};
    DWORD bytes=0;
    if (!GetUserObjectInformationA(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,
                                   desktop,sizeof(desktop),&bytes)) return false;
    info.lpDesktop=desktop;
    char cmd[] = "aim.exe --built-in";
    return CreateProcessA(".\\aim.exe", cmd, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &child);
}

enum class LoadMode { Merge, Groups, Replace };

HWND LoadFileIntoList(HWND main, const std::wstring &file, LoadMode mode) {
    PostMessageA(main, WM_COMMAND, LoadList, 0);
    HWND dialog = Find("#32770", "Load Buddy List");
    if (!dialog || IsDlgButtonChecked(dialog, 359) != BST_UNCHECKED) return nullptr;
    if (mode != LoadMode::Merge) {
        SendDlgItemMessageA(dialog, 359, BM_CLICK, 0, 0);
        if (IsDlgButtonChecked(dialog, 359) != BST_CHECKED ||
            !Has(GetDlgItem(dialog, 735), "discard"))
            return nullptr;
    }
    if (mode == LoadMode::Groups) {
        // Turning off buddy names must cancel even a previously selected replacement.
        SendDlgItemMessageA(dialog, 732, BM_CLICK, 0, 0);
        if (IsWindowEnabled(GetDlgItem(dialog, 359)) || IsDlgButtonChecked(dialog, 359) != BST_UNCHECKED ||
            !Has(GetDlgItem(dialog, 735), "Only group names"))
            return nullptr;
    }
    SendDlgItemMessageW(dialog, 733, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(file.c_str()));
    SendMessageA(dialog, WM_COMMAND, IDOK, 0);
    return dialog;
}

bool SendLine(HWND conversation, const char *text) {
    SendDlgItemMessageA(conversation, Input, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(text));
    SendMessageA(conversation, WM_COMMAND, Send, 0);
    return Has(GetDlgItem(conversation, History), text);
}

bool CheckReplace(HWND main, HWND tree, const std::wstring &file) {
    // Neither new group exists in the file. Only the group with a mobile entry should survive.
    auto before = TreeView_GetCount(tree);
    SendMessageA(main, WM_COMMAND, Setup, 0);
    if (!MakeGroup(main, "Phones") || !AddTestMobile(main) || !MakeGroup(main, "Temporary"))
        return false;
    PostMessageA(main, WM_COMMAND, Add, 0);
    auto add = Find("#32770", "Add Buddies");
    if (!add) return false;
    SendDlgItemMessageA(add, 498, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("Frost"));
    SendMessageA(add, WM_COMMAND, IDOK, 0);
    SendMessageA(main, WM_COMMAND, ReturnToList, 0);
    if (TreeView_GetCount(tree) != before + 4) return false;
    // Walk top-level rows explicitly because a short window may scroll.
    auto temporary = TreeView_GetRoot(tree);
    for (int i = 0; i < 5 && temporary; ++i)
        temporary = TreeView_GetNextSibling(tree, temporary);
    if (!temporary || !TreeView_SelectItem(tree, TreeView_GetChild(tree, temporary))) return false;
    SendMessageA(main, WM_COMMAND, Im, 0);
    HWND im = Find("OpenAimImWindow", "Frost");
    SendMessageA(main, WM_COMMAND, Chat, 0);
    HWND room = Find("OpenAimChatRoom");
    if (!im || !room || !SendLine(im, "before IM") || !SendLine(room, "before room")) return false;
    if (!LoadFileIntoList(main, file, LoadMode::Replace) || !Rows(tree, before + 2))
        return false;
    if (!Has(im, "Frost") || !SendLine(im, "after IM") || !SendLine(room, "after room") ||
        !Has(GetDlgItem(im, History), "before IM") || !Has(GetDlgItem(room, History), "before room") ||
        Has(GetDlgItem(im, History), "after room") || Has(GetDlgItem(room, History), "after IM"))
        return false;
    // The same conversation becomes read-only for sends under a buddies-only rule.
    if (!SetContactRule(main, 240) || SendLine(im, "outside roster") ||
        !Has(GetDlgItem(im, Input), "outside roster") || !SetContactRule(main, 239))
        return false;
    SendMessageA(im, WM_COMMAND, Send, 0);
    if (!Has(GetDlgItem(im, History), "outside roster")) return false;
    SendMessageA(im, WM_CLOSE, 0, 0);
    SendMessageA(room, WM_CLOSE, 0, 0);

    // Confirm both the retained parent and its child, not just a matching total row count.
    SendMessageA(main, WM_COMMAND, Setup, 0);
    auto phones = TreeView_GetRoot(tree);
    for (int i = 0; i < 3 && phones; ++i)
        phones = TreeView_GetNextSibling(tree, phones);
    if (!phones || !TreeView_SelectItem(tree, TreeView_GetChild(tree, phones))) return false;
    PostMessageA(main, WM_COMMAND, Add, 0);
    add = Find("#32770", "Add Buddies");
    if (!add || !Has(GetDlgItem(add, 227), "Phones") ||
        SendDlgItemMessageA(add, 227, CB_GETCOUNT, 0, 0) != 5)
        return false;
    SendMessageA(add, WM_COMMAND, IDCANCEL, 0);
    SendMessageA(main, WM_COMMAND, Im, 0);
    HWND mobile = Find("OpenAimImWindow", "Home");
    if (!mobile) return false;
    SendMessageA(mobile, WM_CLOSE, 0, 0);
    SendMessageA(main, WM_COMMAND, ReturnToList, 0);
    return true;
}

bool CheckFiles(HWND main) {
    wchar_t temp[MAX_PATH]{};
    DWORD len = GetTempPathW(MAX_PATH, temp);
    if (!len || len >= MAX_PATH) return false;
    std::wstring file = std::wstring(temp) + L"openaim-smoke-" + std::to_wstring(GetCurrentProcessId()) +
                        L"-" + std::to_wstring(GetTickCount()) + L".txt";
    if (file.size() >= MAX_PATH || GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES)
        return false;
    auto save = [&](bool groupsOnly = false) {
        PostMessageA(main, WM_COMMAND, SaveList, 0);
        HWND dialog = Find("#32770", "Save Buddy List");
        if (dialog) {
            if (groupsOnly) SendDlgItemMessageA(dialog, 732, BM_CLICK, 0, 0);
            SendDlgItemMessageW(dialog, 733, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(file.c_str()));
            SendMessageA(dialog, WM_COMMAND, IDOK, 0);
        }
        return dialog;
    };
    std::string contents;
    auto readExport = [&] {
        HANDLE f = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        char bytes[2048]{};
        DWORD read = 0;
        bool ok = ReadFile(f, bytes, sizeof(bytes), &read, nullptr) && read < sizeof(bytes);
        CloseHandle(f);
        contents.assign(bytes, read);
        return ok && contents.find("Home") == std::string::npos &&
               contents.find("2025550142") == std::string::npos;
    };
    auto groups = "OpenAIM Buddy List 1\t" + std::to_string(GetACP()) +
                  "\r\nG\tBuddies\r\nG\tFamily\r\nG\tCo-Workers\r\nG\tFriends\r\nEnd\r\n";
    if (!save(true) || !readExport() || contents != groups || !DeleteFileW(file.c_str())) return false;
    if (!save() || !readExport() ||
        contents.find("G\tFriends\r\nB\tRaven\r\nB\tRain") == std::string::npos)
        return false;
    HWND conflict = save();
    if (!conflict || !Has(GetDlgItem(conflict, 735), "Existing files")) return false;
    SendMessageA(conflict, WM_COMMAND, IDCANCEL, 0);

    // Start a second client. Its default roster must not include the test user's edits.
    SendMessageA(main, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(child.hProcess, 5000) != WAIT_OBJECT_0) return false;
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    child = {};
    if (!Launch()) return false;
    HWND sign = Find("OpenAimSignOn");
    if (!sign) return false;
    SendDlgItemMessageA(sign, ScreenName, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("LocalTest"));
    SendMessageA(sign, WM_COMMAND, SignOn, 0);
    main = Find("OpenAimBuddyList");
    if (!main) return false;
    auto tree = GetDlgItem(main, Roster);
    auto initial = TreeView_GetCount(tree);
    auto load = [&](LoadMode mode) { return LoadFileIntoList(main, file, mode); };
    if (!load(LoadMode::Groups) || !Rows(tree, initial + 1)) return false;
    if (!load(LoadMode::Merge) || !Rows(tree, initial + 3)) return false;
    if (!load(LoadMode::Merge) || !Rows(tree, initial + 3)) return false;
    if (!CheckReplace(main, tree, file)) return false;
    // The one new exported record should be the retained mobile-only group.
    // This also rules out a stale Temporary group or Frost entry hidden by a matching row count.
    auto expected = contents;
    expected.insert(expected.find("G\tFriends\r\n"), "G\tPhones\r\n");
    if (!DeleteFileW(file.c_str()) || !save() || !readExport() || contents != expected) return false;
    HANDLE f = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    std::string broken = contents.substr(0, contents.size() - 5) + "G\tBadGroup\r\n";
    DWORD written = 0;
    bool ok = WriteFile(f, broken.data(), static_cast<DWORD>(broken.size()), &written, nullptr) &&
              written == broken.size();
    CloseHandle(f);
    if (!ok) return false;
    HWND rejected = load(LoadMode::Replace);
    if (!rejected || !Has(GetDlgItem(rejected, 735), "complete") || TreeView_GetCount(tree) != initial + 5)
        return false;
    SendMessageA(rejected, WM_COMMAND, IDCANCEL, 0);
    return DeleteFileW(file.c_str()) != FALSE;
}

#define CHECK(condition)                                                                                \
    do {                                                                                                \
        if (!(condition)) {                                                                             \
            std::printf("FAIL %s\n", #condition);                                                       \
            return false;                                                                               \
        }                                                                                               \
    } while (0)

bool ConfirmBlock(HWND window, bool blocking, int result) {
    PostMessageA(window, WM_COMMAND, Block, 0);
    HWND ask = Find("#32770", blocking ? "Block Buddy" : "Unblock Buddy");
    if (!ask) return false;
    SendMessageA(ask, WM_COMMAND, result, 0);
    return Await([&] { return !IsWindow(ask); });
}

bool CheckWarnings(HWND main, HWND im, HWND room) {
    auto history = GetDlgItem(im, History);
    auto input = GetDlgItem(im, Input);
    auto participants = GetDlgItem(room, People);
    auto select = [&](int index) {
        SendMessageA(participants, LB_SETCURSEL, index, 0);
        SendMessageA(room, WM_COMMAND, MAKEWPARAM(People, LBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(participants));
    };
    auto index = [&](const char *name) {
        return static_cast<int>(
            SendMessageA(participants, LB_FINDSTRINGEXACT, -1, reinterpret_cast<LPARAM>(name)));
    };
    int buddy = index("Darkahn"), second = index("Lilitari");
    CHECK(buddy > 0 && second > 0);
    // Never target yourself. A previous roster replacement may reorder the participants.
    select(0);
    CHECK(!IsWindowEnabled(GetDlgItem(room, Warn)) && !IsWindowEnabled(GetDlgItem(room, Direct)));
    int icq = index("12345678");
    CHECK(icq > 0);
    select(icq);
    CHECK(!IsWindowEnabled(GetDlgItem(room, Warn)) && IsWindowEnabled(GetDlgItem(room, Direct)));
    select(buddy);
    CHECK(IsWindowEnabled(GetDlgItem(room, Warn)) && IsWindowEnabled(GetDlgItem(room, Direct)));
    PostMessageA(im, WM_COMMAND, Warn, 0);
    auto prompt = Find("#32770", "Darkahn : Send Warning");
    CHECK(prompt && Has(GetDlgItem(prompt, 384), "0% to 10%"));
    CHECK(LOWORD(SendMessageA(prompt, DM_GETDEFID, 0, 0)) == IDCANCEL);
    SendMessageA(prompt, WM_COMMAND, IDCANCEL, 0);
    CHECK(!Has(history, "warning"));

    PostMessageA(room, WM_COMMAND, Warn, 0);
    prompt = Find("#32770", "Darkahn : Send Warning");
    CHECK(prompt && Has(GetDlgItem(prompt, 384), "0% to 10%"));
    SendDlgItemMessageA(prompt, 383, BM_CLICK, 0, 0);
    CHECK(Has(GetDlgItem(prompt, 384), "0% to 3%"));
    SendMessageA(prompt, WM_COMMAND, IDOK, 0);
    CHECK(Await(
        [&] { return Has(history, "Anonymous warning") && Has(GetDlgItem(room, History), "3%"); }));
    PostMessageA(im, WM_COMMAND, Warn, 0);
    prompt = Find("#32770", "Darkahn : Send Warning");
    CHECK(prompt && Has(GetDlgItem(prompt, 384), "3% to 13%"));
    SendMessageA(prompt, WM_COMMAND, IDOK, 0);
    CHECK(Await([&] { return Has(history, "Warning from LocalTest") && Has(history, "13%"); }));
    CHECK(!Has(GetDlgItem(room, History), "13%"));
    SendMessageA(input, WM_SETTEXT, 0, reinterpret_cast<LPARAM>("untouched draft"));
    CHECK(ConfirmBlock(im, true, IDNO) && IsWindowEnabled(GetDlgItem(im, Send)));
    CHECK(ConfirmBlock(main, true, IDYES));
    CHECK(Await([&] { return !IsWindowEnabled(GetDlgItem(room, Warn)); }));
    CHECK(!IsWindowEnabled(GetDlgItem(im, Send)) && !IsWindowEnabled(GetDlgItem(im, Warn)));
    CHECK(Has(GetDlgItem(im, Block), "Unbloc"));
    SendMessageA(im, WM_COMMAND, Send, 0);
    CHECK(Has(input, "untouched draft") && !Has(history, "untouched draft"));
    CHECK(SendLine(room, "still a room"));
    select(second);
    CHECK(IsWindowEnabled(GetDlgItem(room, Warn)));
    SendMessageA(room, WM_COMMAND, Direct, 0);
    auto other = Find("OpenAimImWindow", "Lilitari");
    CHECK(other && SendLine(other, "separate IM") && !Has(history, "separate IM"));
    SendMessageA(other, WM_CLOSE, 0, 0);
    select(buddy);
    CHECK(ConfirmBlock(im, false, IDYES));
    CHECK(Await([&] { return IsWindowEnabled(GetDlgItem(room, Warn)); }));
    CHECK(IsWindowEnabled(GetDlgItem(im, Send)));
    SendMessageA(im, WM_COMMAND, Send, 0);
    CHECK(!Has(input, "untouched draft") && Has(history, "untouched draft"));
    CHECK(ConfirmBlock(im, true, IDYES));
    CHECK(Await([&] { return !IsWindowEnabled(GetDlgItem(room, Warn)); }));
    SendMessageA(im, WM_CLOSE, 0, 0);
    SendMessageA(room, WM_COMMAND, Direct, 0);
    im = Find("OpenAimImWindow", "Darkahn");
    CHECK(im && Has(GetDlgItem(im, History), "blocked") && !IsWindowEnabled(GetDlgItem(im, Warn)));
    return true;
}

HWND Category(HWND shell, int index, int page) {
    auto list = GetDlgItem(shell, 1131);
    SendMessageA(list, LB_SETCURSEL, index, 0);
    SendMessageA(shell, WM_COMMAND, MAKEWPARAM(1131, LBN_SELCHANGE), reinterpret_cast<LPARAM>(list));
    return GetDlgItem(shell, page);
}

bool CheckPreferences(HWND main, HWND im, HWND room) {
    // The previous test blocked Darkahn from an IM. Check the same entry on Privacy.
    auto shell = OpenPrivacy(main);
    CHECK(shell && !IsWindowEnabled(GetDlgItem(shell, 264)));
    auto page = GetDlgItem(shell, 292);
    auto names = GetDlgItem(page, 247);
    CHECK(!IsWindowEnabled(GetDlgItem(page, 1122)) && !IsWindowEnabled(GetDlgItem(page, 1636)));
    CHECK(IsDlgButtonChecked(page, 242) == BST_CHECKED && !IsWindowEnabled(GetDlgItem(page, 245)));
    CHECK(SendMessageA(names, LB_GETCOUNT, 0, 0) == 1);
    CHECK(SendMessageA(names, LB_FINDSTRINGEXACT, -1, reinterpret_cast<LPARAM>("Darkahn")) == 0);
    SendMessageA(names, LB_SETCURSEL, 0, 0);
    SendMessageA(page, WM_COMMAND, MAKEWPARAM(247, LBN_SELCHANGE), reinterpret_cast<LPARAM>(names));
    Click(page, 251);
    CHECK(SendMessageA(names, LB_GETCOUNT, 0, 0) == 0 && IsWindowEnabled(GetDlgItem(shell, 264)));
    CHECK(!IsWindowEnabled(GetDlgItem(im, Warn)));
    Click(shell, 264);
    CHECK(IsWindowEnabled(GetDlgItem(im, Warn)) && !IsWindowEnabled(GetDlgItem(shell, 264)));

    Click(page, 243);
    CHECK(IsWindowEnabled(GetDlgItem(page, 245)) && !IsWindowEnabled(GetDlgItem(page, 247)));
    auto add = [&] {
        PostMessageA(page, WM_COMMAND, 248, 0);
        return Find("#32770", "Add to Allow List");
    };
    auto enter = [](HWND h, const char *name) {
        SendDlgItemMessageA(h, 382, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(name));
        SendMessageA(h, WM_COMMAND, IDOK, 0);
    };
    auto prompt = add();
    CHECK(prompt);
    enter(prompt, "buddy@example.invalid");
    CHECK(Has(GetDlgItem(prompt, 384), "e-mail"));
    enter(prompt, "local test");
    CHECK(Has(GetDlgItem(prompt, 384), "someone else"));
    enter(prompt, "Darkahn");
    CHECK(Await([&] { return SendDlgItemMessageA(page, 245, LB_GETCOUNT, 0, 0) == 1; }));
    prompt = add();
    CHECK(prompt);
    enter(prompt, " D a r K A H N ");
    CHECK(Has(GetDlgItem(prompt, 384), "already"));
    SendMessageA(prompt, WM_COMMAND, IDCANCEL, 0);
    CHECK(Await([&] { return !IsWindow(prompt); }));

    auto previousHeight = TreeView_GetItemHeight(GetDlgItem(main, Roster));
    auto fonts = Category(shell, 0, 277);
    CHECK(fonts && GetDlgItem(fonts, 231));
    auto sizes = GetDlgItem(fonts, 233);
    CHECK(SendMessageA(sizes, CB_SETCURSEL, 5, 0) != CB_ERR);
    SendMessageA(fonts, WM_COMMAND, MAKEWPARAM(233, CBN_SELCHANGE), reinterpret_cast<LPARAM>(sizes));
    auto messages = Category(shell, 1, 288);
    CHECK(messages && !IsWindowEnabled(GetDlgItem(messages, 1694)));
    for (int id : {353, 354, 355, 673})
        Click(messages, id);
    page = Category(shell, 2, 292);
    CHECK(page && IsDlgButtonChecked(page, 243) == BST_CHECKED);
    CHECK(SendDlgItemMessageA(page, 245, LB_GETCOUNT, 0, 0) == 1);
    Click(shell, IDOK);
    CHECK(Await([&] { return !IsWindow(shell) && IsWindowEnabled(im); }));
    CHECK(TreeView_GetItemHeight(GetDlgItem(main, Roster)) > previousHeight);
    CHECK(IsWindowEnabled(GetDlgItem(im, Warn)));
    CHECK(SendLine(im, "with timestamp") && Has(GetDlgItem(im, History), "LocalTest ("));
    auto list = GetDlgItem(room, People);
    auto index = [&](const char *name) {
        return SendMessageA(list, LB_FINDSTRINGEXACT, -1, reinterpret_cast<LPARAM>(name));
    };
    CHECK(index("Darkahn") >= 0 && index("Darkahn") < index("LocalTest"));
    CHECK(SendMessageA(list, LB_GETCURSEL, 0, 0) == index("Darkahn"));
    SendMessageA(list, LB_SETCURSEL, index("Lilitari"), 0);
    SendMessageA(room, WM_COMMAND, Direct, 0);
    auto other = Find("OpenAimImWindow", "Lilitari");
    CHECK(other && !SendLine(other, "held by allow list"));
    CHECK(ConfirmBlock(other, false, IDYES));
    CHECK(Await([&] { return IsWindowEnabled(GetDlgItem(other, Send)); }));
    SendMessageA(other, WM_COMMAND, Send, 0);
    CHECK(Has(GetDlgItem(other, History), "held by allow list"));
    CHECK(ConfirmBlock(other, true, IDYES));
    CHECK(Await([&] { return !IsWindowEnabled(GetDlgItem(other, Warn)); }));
    SendMessageA(other, WM_CLOSE, 0, 0);

    PostMessageA(im, WM_COMMAND, ImPreferences, 0);
    shell = Find("#32770", "LocalTest's OpenAIM Preferences");
    CHECK(shell && GetDlgItem(shell, 288));
    for (int id : {353, 354, 355, 673})
        CHECK(IsDlgButtonChecked(GetDlgItem(shell, 288), id) == BST_CHECKED);
    page = Category(shell, 2, 292);
    Click(page, 241);
    PostMessageA(shell, WM_COMMAND, IDCANCEL, 0);
    auto discard = Find("#32770", "OpenAIM Preferences", shell);
    CHECK(discard && GetDlgItem(discard, IDYES));
    SendMessageA(discard, WM_COMMAND, IDYES, 0);
    CHECK(Await([&] { return !IsWindow(shell) && IsWindowEnabled(im); }));
    CHECK(IsWindowEnabled(GetDlgItem(im, Warn)));
    CHECK(SetContactRule(main, 241) && !SendLine(im, "held by block all"));
    CHECK(SendLine(room, "rooms remain usable"));
    // The inactive Allow List still contains a name. Unblock must first
    // ask to open Privacy, never silently restore a previous list.
    PostMessageA(im, WM_COMMAND, Block, 0);
    auto change = Find("#32770", "Privacy Preferences");
    CHECK(change);
    SendMessageA(change, WM_COMMAND, IDYES, 0);
    shell = Find("#32770", "LocalTest's OpenAIM Preferences");
    CHECK(shell && IsDlgButtonChecked(GetDlgItem(shell, 292), 241) == BST_CHECKED);
    SendMessageA(shell, WM_COMMAND, IDCANCEL, 0);
    CHECK(Await([&] { return !IsWindow(shell) && IsWindowEnabled(main); }));
    CHECK(!IsWindowEnabled(GetDlgItem(im, Send)));
    CHECK(SetContactRule(main, 239) && IsWindowEnabled(GetDlgItem(im, Send)));
    CHECK(SetContactRule(main, 241)); // Sign Off must reset this rule as well.
    return true;
}

bool Verify() {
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
    CHECK(CheckFiles(main));
    main = Find("OpenAimBuddyList");
    tree = GetDlgItem(main, Roster);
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
    CHECK(CheckWarnings(main, im, room));
    im = Find("OpenAimImWindow", "Darkahn");
    CHECK(im);
    CHECK(CheckPreferences(main, im, room));
    SendMessageA(main, WM_COMMAND, Away, 0);
    CHECK(Has(GetDlgItem(main, Status), "Away"));
    SendMessageA(main, WM_COMMAND, SignOff, 0);
    sign = Find("OpenAimSignOn");
    CHECK(sign && !IsWindow(im) && !IsWindow(room) && !IsWindowVisible(main));
    SendMessageA(sign, WM_COMMAND, SignOn, 0);
    SendMessageA(main, WM_COMMAND, Im, 0);
    im = Find("OpenAimImWindow", "Darkahn");
    CHECK(im && SendLine(im, "new session"));
    CHECK(!Has(GetDlgItem(im, History), "LocalTest ("));
    PostMessageA(im, WM_COMMAND, Warn, 0);
    auto prompt = Find("#32770", "Darkahn : Send Warning");
    CHECK(prompt && Has(GetDlgItem(prompt, 384), "0% to 10%"));
    SendMessageA(prompt, WM_COMMAND, IDCANCEL, 0);
    SendMessageA(main, WM_COMMAND, SignOff, 0);
    sign = Find("OpenAimSignOn");
    CHECK(sign);
    SendMessageA(sign, WM_CLOSE, 0, 0);
    CHECK(WaitForSingleObject(child.hProcess, 5000) == WAIT_OBJECT_0);
    return true;
}
} // namespace

int main() {
    if (!Launch()) return 1;
    bool passed = Verify();
    if (!passed && child.hProcess) TerminateProcess(child.hProcess, 1);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    if (passed)
        std::puts("PASS Save, restart, groups only, merge, replace and reject / retained mobile group / "
                  "open IM and chat during replacement / Sign On / group, batch, cancel and mobile / "
                  "Buddy List / IM / resize / room / Warn / Block / Unblock / F3 / Privacy / fonts / "
                  "timestamps / room order / Away / Sign Off / reset");
    return passed ? 0 : 1;
}
