#define NOMINMAX
#include "session_dialogs.h"
#include "art.h"
#include "rich_text.h"
#include <richedit.h>
#include <algorithm>
#include <cstdlib>

namespace classic {
using openaim::oscar::TextRun;

namespace {
HINSTANCE App() { return GetModuleHandleA(nullptr); }

std::string Field(HWND h, int id) {
    char text[128]{};
    GetDlgItemTextA(h, id, text, sizeof(text));
    std::string value(text);
    value.erase(0, value.find_first_not_of(" \t"));
    value.erase(value.find_last_not_of(" \t") + 1);
    return value;
}

// --- 148 ---
constexpr char kDefaultAway[] = "I'm away from my computer.";

INT_PTR CALLBACK EditAway(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(h, DWLP_USER, lp);
        SendDlgItemMessageA(h, 417, CB_LIMITTEXT, 40, 0);
        SendDlgItemMessageA(h, 417, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>("Default Away Message"));
        SendDlgItemMessageA(h, 417, CB_SETCURSEL, 0, 0);
        auto edit = GetDlgItem(h, 418);
        SendMessageA(edit, EM_EXLIMITTEXT, 0, 1024);
        MakePlain(edit);
        AppendRuns(edit, {{kDefaultAway}});
        CHARRANGE all{0, -1};
        SendMessageA(edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&all));
        SetFocus(edit);
        return FALSE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND || (LOWORD(wp) != 421 && LOWORD(wp) != IDOK)) return FALSE;
    auto runs = ReadRuns(GetDlgItem(h, 418));
    if (std::all_of(runs.begin(), runs.end(), [](const TextRun &r) { return r.text.find_first_not_of(" \t\n") == std::string::npos; })) {
        MessageBeep(MB_ICONEXCLAMATION);
        SetFocus(GetDlgItem(h, 418));
        return TRUE;
    }
    *reinterpret_cast<std::string *>(GetWindowLongPtrA(h, DWLP_USER)) = openaim::oscar::to_aim_html(runs);
    EndDialog(h, IDOK);
    return TRUE;
}

// --- 147 ---
struct Current {
    std::function<void()> back;
    std::function<void(const std::string &)> open;
    std::vector<std::pair<std::string, int>> received;
} away;

INT_PTR CALLBACK CurrentAway(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        AppendRuns(GetDlgItem(h, 425), openaim::oscar::parse_aim_html(*reinterpret_cast<const std::string *>(lp)));
        SetFocus(GetDlgItem(h, IDCANCEL));
        return FALSE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == 417 && HIWORD(wp) == LBN_DBLCLK) {
        auto row = SendDlgItemMessageA(h, 417, LB_GETCURSEL, 0, 0);
        if (row >= 0 && row < static_cast<LRESULT>(away.received.size())) away.open(away.received[row].first);
        return TRUE;
    }
    // Closing the window means the same as I'm Back, so nobody stays away by accident.
    if (msg == WM_CLOSE || (msg == WM_COMMAND && (LOWORD(wp) == IDCANCEL || LOWORD(wp) == IDOK))) {
        auto back = away.back;
        back();
        return TRUE;
    }
    return FALSE;
}

// --- 173 ---
INT_PTR CALLBACK JoinRoom(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(h, DWLP_USER, lp);
        auto &choice = *reinterpret_cast<RoomChoice *>(lp);
        SendDlgItemMessageA(h, 483, EM_SETLIMITTEXT, 80, 0);
        SendDlgItemMessageA(h, 485, EM_SETLIMITTEXT, 2, 0);
        SetDlgItemTextA(h, 483, choice.name.c_str());
        SetDlgItemTextA(h, 485, std::to_string(choice.exchange).c_str());
        SetDlgItemTextA(h, 484, "0");
        SetDlgItemTextA(h, 486, "4 is for rooms people make. 5 is for rooms the server lists.");
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND || LOWORD(wp) != IDOK) return FALSE;
    auto &choice = *reinterpret_cast<RoomChoice *>(GetWindowLongPtrA(h, DWLP_USER));
    auto name = Field(h, 483);
    int exchange = std::atoi(Field(h, 485).c_str());
    if (name.empty() || exchange < 1) {
        MessageBeep(MB_ICONEXCLAMATION);
        SetFocus(GetDlgItem(h, name.empty() ? 483 : 485));
        return TRUE;
    }
    choice = {name, exchange};
    EndDialog(h, IDOK);
    return TRUE;
}

// --- 202 ---
struct Person {
    const std::string &name;
    const std::vector<TextRun> &text;
};

INT_PTR CALLBACK UserInfo(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        auto &info = *reinterpret_cast<const Person *>(lp);
        SetWindowTextA(h, ("User Info: " + info.name).c_str());
        AppendRuns(GetDlgItem(h, 649), info.text);
        SendDlgItemMessageA(h, 649, EM_SETSEL, 0, 0);
        SendDlgItemMessageA(h, 649, EM_SCROLLCARET, 0, 0);
        SetFocus(GetDlgItem(h, IDCANCEL));
        return FALSE;
    }
    if (msg == WM_DRAWITEM) {
        auto &item = *reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        Banner(item.hDC, item.rcItem, false);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && (LOWORD(wp) == IDCANCEL || LOWORD(wp) == IDOK))) {
        DestroyWindow(h);
        return TRUE;
    }
    return FALSE;
}

// --- 157 ---
INT_PTR CALLBACK Alert(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        auto &words = *reinterpret_cast<const std::pair<std::string, std::string> *>(lp);
        SetWindowTextA(h, words.first.c_str());
        SetDlgItemTextA(h, 461, words.second.c_str());
        SendDlgItemMessageA(h, 458, STM_SETICON, reinterpret_cast<WPARAM>(LoadIcon(nullptr, IDI_INFORMATION)), 0);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && (LOWORD(wp) == IDCANCEL || LOWORD(wp) == IDOK))) {
        DestroyWindow(h);
        return TRUE;
    }
    return FALSE;
}
} // namespace

bool EditAwayMessage(HWND owner, std::string &html) {
    return DialogBoxParamA(App(), MAKEINTRESOURCEA(148), owner, EditAway, reinterpret_cast<LPARAM>(&html)) == IDOK;
}

HWND ShowAwayMessage(const std::string &html, HICON icon, std::function<void()> back,
                     std::function<void(const std::string &)> open) {
    away = {std::move(back), std::move(open), {}};
    auto window = CreateDialogParamA(App(), MAKEINTRESOURCEA(147), nullptr, CurrentAway, reinterpret_cast<LPARAM>(&html));
    if (window) SendMessageA(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    return window;
}

void AwayMessageReceived(HWND window, const std::string &name) {
    auto at = std::find_if(away.received.begin(), away.received.end(), [&](const auto &entry) { return entry.first == name; });
    size_t row = static_cast<size_t>(at - away.received.begin());
    if (at == away.received.end()) away.received.push_back({name, 1});
    else {
        ++at->second;
        SendDlgItemMessageA(window, 417, LB_DELETESTRING, row, 0);
    }
    const int count = away.received[row].second;
    auto label = name + " (" + std::to_string(count) + (count == 1 ? " message)" : " messages)");
    SendDlgItemMessageA(window, 417, LB_INSERTSTRING, row, reinterpret_cast<LPARAM>(label.c_str()));
}

bool AskForRoom(HWND owner, RoomChoice &choice) {
    return DialogBoxParamA(App(), MAKEINTRESOURCEA(173), owner, JoinRoom, reinterpret_cast<LPARAM>(&choice)) == IDOK;
}

void ShowUserInfo(const std::string &name, const std::vector<TextRun> &text, HICON icon) {
    Person info{name, text};
    auto window = CreateDialogParamA(App(), MAKEINTRESOURCEA(202), nullptr, UserInfo, reinterpret_cast<LPARAM>(&info));
    if (!window) return;
    SendMessageA(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    ShowWindow(window, SW_SHOW);
}

void ShowAlert(const std::string &title, const std::string &text) {
    std::pair<std::string, std::string> words{title, text};
    if (auto window = CreateDialogParamA(App(), MAKEINTRESOURCEA(157), nullptr, Alert, reinterpret_cast<LPARAM>(&words)))
        ShowWindow(window, SW_SHOW);
}
} // namespace classic
