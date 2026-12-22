#define NOMINMAX
#include "preferences.h"
#include "connection.h"
#include <commctrl.h>
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <tuple>

namespace classic {
std::string PeerKey(std::string name) {
    name.erase(std::remove(name.begin(), name.end(), ' '), name.end());
    CharLowerBuffA(name.data(), static_cast<DWORD>(name.size()));
    return name;
}

bool Preferences::permits(const std::string &key, bool buddy) const {
    switch (rule) {
        case ContactRule::Everyone:
            return true;
        case ContactRule::Nobody:
            return false;
        case ContactRule::Buddies:
            return buddy;
        case ContactRule::Allow:
            return allowed.count(key) != 0;
        case ContactRule::Block:
            return blocked.count(key) == 0;
    }
    return false;
}

bool Preferences::operator==(const Preferences &other) const {
    return std::tie(rule, allowed, blocked, multiline, tab, timestamps, alphabetic, showIdle, showTyping, face,
                    points) == std::tie(other.rule, other.allowed, other.blocked, other.multiline, other.tab,
                                        other.timestamps, other.alphabetic, other.showIdle, other.showTyping,
                                        other.face, other.points);
}

HFONT RosterFont(HWND hwnd, const Preferences &prefs, bool bold, bool italic) {
    HDC dc = GetDC(hwnd);
    int height = MulDiv(prefs.points, GetDeviceCaps(dc, LOGPIXELSY), 72);
    ReleaseDC(hwnd, dc);
    return CreateFontA(-height - (bold ? 1 : 0), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, italic, FALSE,
                       FALSE, DEFAULT_CHARSET, 0, 0, DEFAULT_QUALITY, 0, prefs.face.c_str());
}

namespace {
constexpr struct Category {
    Page page;
    const char *label;
} pages[] = {
    {Page::Buddies, "Buddy List"}, {Page::Messages, "IM/Chat/Mobile"}, {Page::Privacy, "Privacy"},
    {Page::SignOn, "Sign On/Off"}};

struct Editor {
    Page page;
    const std::string &me;
    const bool online;
    const Preferences &live;
    void (*apply)(const Preferences &);
    Preferences draft;
    HWND pane = nullptr;
    HFONT preview = nullptr;
};

struct Entry {
    Names &names;
    const std::string &me;
    bool allowing;
    std::string key;
};

INT_PTR CALLBACK AddName(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(h, DWLP_USER, lp);
        SetWindowTextA(h, reinterpret_cast<Entry *>(lp)->allowing ? "Add to Allow List"
                                                                  : "Add to Block List");
        SendDlgItemMessageA(h, 382, EM_SETLIMITTEXT, 32, 0);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND || LOWORD(wp) != IDOK) return FALSE;
    auto &entry = *reinterpret_cast<Entry *>(GetWindowLongPtrA(h, DWLP_USER));
    char text[66]{};
    GetDlgItemTextA(h, 382, text, sizeof(text));
    std::string name(text);
    name.erase(0, name.find_first_not_of(' '));
    name.erase(name.find_last_not_of(' ') + 1);
    entry.key = PeerKey(name);
    const char *error = nullptr;
    if (name.empty() || name.size() > 32 ||
        std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; }))
        error = "Enter a name of 1 to 32 characters.";
    else if (name.find('@') != std::string::npos)
        error = "Use a screen name instead of e-mail.";
    else if (entry.key == PeerKey(entry.me))
        error = "Choose someone else's screen name.";
    else if (entry.names.count(entry.key))
        error = "That name is already on this list.";
    if (error) {
        SetDlgItemTextA(h, 384, error);
        SendDlgItemMessageA(h, 382, EM_SETSEL, 0, -1);
        SetFocus(GetDlgItem(h, 382));
    } else {
        entry.names.emplace(entry.key, name);
        EndDialog(h, IDOK);
    }
    return TRUE;
}

void UpdateLists(HWND h, ContactRule rule) {
    for (int id : {245, 247}) {
        bool active = id == 245 ? rule == ContactRule::Allow : rule == ContactRule::Block;
        EnableWindow(GetDlgItem(h, id), active);
        EnableWindow(GetDlgItem(h, id + 3), active);
        bool selected = SendDlgItemMessageA(h, id, LB_GETCURSEL, 0, 0) != LB_ERR;
        EnableWindow(GetDlgItem(h, id + 4), active && selected);
    }
}

void FillNames(HWND list, const Names &names, int selected = -1) {
    SendMessageA(list, LB_RESETCONTENT, 0, 0);
    for (auto &name : names)
        SendMessageA(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.second.c_str()));
    if (selected >= 0) SendMessageA(list, LB_SETCURSEL, selected, 0);
}

void EditNames(HWND h, Editor &editor, int command) {
    bool allow = command == 248 || command == 249;
    auto &names = allow ? editor.draft.allowed : editor.draft.blocked;
    auto list = GetDlgItem(h, allow ? 245 : 247);
    if (!IsWindowEnabled(list)) return;
    int index = static_cast<int>(SendMessageA(list, LB_GETCURSEL, 0, 0));
    if (command == 248 || command == 250) {
        Entry entry{names, editor.me, allow, {}};
        if (DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(211), GetParent(h), AddName,
                            reinterpret_cast<LPARAM>(&entry)) != IDOK)
            return;
        index = static_cast<int>(std::distance(names.begin(), names.find(entry.key)));
    } else {
        if (index < 0 || static_cast<size_t>(index) >= names.size()) return;
        names.erase(std::next(names.begin(), index));
        index = std::min(index, static_cast<int>(names.size()) - 1);
    }
    FillNames(list, names, index);
    UpdateLists(h, editor.draft.rule);
    SetFocus(list);
}

int CALLBACK ListFont(const LOGFONTA *font, const TEXTMETRICA *, DWORD, LPARAM data) {
    auto box = reinterpret_cast<HWND>(data);
    auto value = reinterpret_cast<LPARAM>(font->lfFaceName);
    if (font->lfFaceName[0] != '@' && SendMessageA(box, CB_FINDSTRINGEXACT, -1, value) == CB_ERR)
        SendMessageA(box, CB_ADDSTRING, 0, value);
    return 1;
}

void Preview(HWND h, Editor &editor) {
    auto font = RosterFont(h, editor.draft);
    if (!font) return;
    SendDlgItemMessageA(h, 231, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (editor.preview) DeleteObject(editor.preview);
    editor.preview = font;
}

void InitFonts(HWND h, Editor &editor) {
    HWND faces = GetDlgItem(h, 232);
    LOGFONTA query{};
    query.lfCharSet = DEFAULT_CHARSET;
    HDC dc = GetDC(h);
    EnumFontFamiliesExA(dc, &query, ListFont, reinterpret_cast<LPARAM>(faces), 0);
    ReleaseDC(h, dc);
    auto face = reinterpret_cast<LPARAM>(editor.draft.face.c_str());
    auto pos = SendMessageA(faces, CB_FINDSTRINGEXACT, -1, face);
    if (pos == CB_ERR) pos = SendMessageA(faces, CB_ADDSTRING, 0, face);
    SendMessageA(faces, CB_SETCURSEL, pos, 0);
    for (int size : {8, 9, 10, 11, 12, 14, 16, 18}) {
        auto row = SendDlgItemMessageA(h, 233, CB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(std::to_string(size).c_str()));
        if (size == editor.draft.points) SendDlgItemMessageA(h, 233, CB_SETCURSEL, row, 0);
    }
    auto tree = GetDlgItem(h, 231);
    TVINSERTSTRUCTA row{};
    row.item.mask = TVIF_TEXT | TVIF_STATE;
    row.item.state = row.item.stateMask = TVIS_BOLD;
    row.item.pszText = const_cast<char *>("Buddies");
    row.hParent = TreeView_InsertItem(tree, &row);
    row.item.state = 0;
    row.item.pszText = const_cast<char *>("Raven");
    TreeView_InsertItem(tree, &row);
    TreeView_Expand(tree, row.hParent, TVE_EXPAND);
    Preview(h, editor);
}

void DescribeServer(HWND h) {
    const auto &connection = CurrentConnection();
    SetDlgItemTextA(h, 1637, connection.live()
                                 ? ("Server: " + connection.text() + "\nChanges apply at the next sign-on.").c_str()
                                 : "No server is set. Sign On opens the offline preview.");
}

INT_PTR CALLBACK Pane(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(h, DWLP_USER, lp);
        auto &editor = *reinterpret_cast<Editor *>(lp);
        auto &p = editor.draft;
        SetWindowLongPtrA(h, GWLP_ID, static_cast<int>(editor.page));
        if (editor.page == Page::Privacy) {
            CheckRadioButton(h, 239, 243, static_cast<int>(p.rule));
            CheckRadioButton(h, 257, 259, 259);
            FillNames(GetDlgItem(h, 245), p.allowed);
            FillNames(GetDlgItem(h, 247), p.blocked);
            UpdateLists(h, p.rule);
            for (int id : {252, 1636}) {
                EnableWindow(GetDlgItem(h, id), editor.online);
                CheckDlgButton(h, id, editor.online && (id == 252 ? p.showIdle : p.showTyping));
            }
        } else if (editor.page == Page::SignOn) {
            DescribeServer(h);
        } else if (editor.page == Page::Messages) {
            CheckDlgButton(h, 353, p.multiline);
            CheckDlgButton(h, 354, p.tab);
            CheckDlgButton(h, 355, p.timestamps);
            CheckDlgButton(h, 356, BST_CHECKED);
            CheckDlgButton(h, 673, p.alphabetic);
        } else {
            InitFonts(h, editor);
        }
        return TRUE;
    }
    if (msg == WM_VKEYTOITEM && (LOWORD(wp) == VK_DELETE || LOWORD(wp) == VK_INSERT)) {
        int id = GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        if (id == 245 || id == 247) {
            SendMessageA(h, WM_COMMAND, id + (LOWORD(wp) == VK_DELETE ? 4 : 3), 0);
            SetWindowLongPtrA(h, DWLP_MSGRESULT, -2);
            return TRUE;
        }
    }
    if (msg != WM_COMMAND) return FALSE;
    auto *editor = reinterpret_cast<Editor *>(GetWindowLongPtrA(h, DWLP_USER));
    if (!editor) return FALSE;
    int id = LOWORD(wp);
    if (id == IDOK || id == IDCANCEL) {
        SendMessageA(GetParent(h), WM_COMMAND, id, 0);
        return TRUE;
    }
    auto &p = editor->draft;
    if (id >= 239 && id <= 243 && HIWORD(wp) == BN_CLICKED) {
        p.rule = static_cast<ContactRule>(id);
        UpdateLists(h, p.rule);
    } else if (id >= 248 && id <= 251 && HIWORD(wp) == BN_CLICKED) {
        EditNames(h, *editor, id);
    } else if ((id == 252 || id == 1636) && HIWORD(wp) == BN_CLICKED) {
        (id == 252 ? p.showIdle : p.showTyping) = IsDlgButtonChecked(h, id) == BST_CHECKED;
    } else if (id == 1123 && HIWORD(wp) == BN_CLICKED) {
        if (EditConnection(GetParent(h))) DescribeServer(h);
    } else if (id == 245 || id == 247) {
        UpdateLists(h, p.rule);
    } else if ((id == 232 || id == 233) && HIWORD(wp) == CBN_SELCHANGE) {
        char name[LF_FACESIZE]{};
        auto pos = SendDlgItemMessageA(h, id, CB_GETCURSEL, 0, 0);
        if (pos != CB_ERR &&
            SendDlgItemMessageA(h, id, CB_GETLBTEXT, pos, reinterpret_cast<LPARAM>(name)) != CB_ERR) {
            if (id == 232)
                p.face = name;
            else
                p.points = std::atoi(name);
            Preview(h, *editor);
        }
    } else if (editor->page == Page::Messages && HIWORD(wp) == BN_CLICKED) {
        p.multiline = IsDlgButtonChecked(h, 353) == BST_CHECKED;
        p.tab = IsDlgButtonChecked(h, 354) == BST_CHECKED;
        p.timestamps = IsDlgButtonChecked(h, 355) == BST_CHECKED;
        p.alphabetic = IsDlgButtonChecked(h, 673) == BST_CHECKED;
    } else {
        return FALSE;
    }
    EnableWindow(GetDlgItem(GetParent(h), 264), !(p == editor->live));
    return TRUE;
}

bool ShowPage(HWND h, Editor &editor, int index) {
    if (index < 0 || index >= static_cast<int>(std::size(pages))) return false;
    if (editor.pane) DestroyWindow(editor.pane);
    editor.page = pages[index].page;
    SetDlgItemTextA(h, 1132, pages[index].label);
    editor.pane =
        CreateDialogParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(static_cast<int>(editor.page)), h,
                           Pane, reinterpret_cast<LPARAM>(&editor));
    if (!editor.pane) return false;
    RECT bounds{73, 13, 373, 228};
    MapDialogRect(h, &bounds);
    SetWindowPos(editor.pane, GetDlgItem(h, 1131), bounds.left, bounds.top, 0, 0,
                 SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOACTIVATE);
    return true;
}

INT_PTR CALLBACK Shell(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_MEASUREITEM) {
        auto &item = *reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
        RECT r{0, 0, 0, 16};
        MapDialogRect(h, &r);
        item.itemHeight = r.bottom;
        return TRUE;
    }
    if (msg == WM_DRAWITEM) {
        auto &item = *reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        if (item.itemID >= std::size(pages)) return FALSE;
        bool selected = item.itemState & ODS_SELECTED;
        auto dc = item.hDC;
        int saved = SaveDC(dc);
        FillRect(dc, &item.rcItem, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
        SetTextColor(dc, GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
        SetBkMode(dc, TRANSPARENT);
        RECT text = item.rcItem;
        text.left += 4;
        DrawTextA(dc, pages[item.itemID].label, -1, &text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        if (item.itemState & ODS_FOCUS) DrawFocusRect(dc, &item.rcItem);
        RestoreDC(dc, saved);
        return TRUE;
    }
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(h, DWLP_USER, lp);
        auto &editor = *reinterpret_cast<Editor *>(lp);
        if (!editor.me.empty()) SetWindowTextA(h, (editor.me + "'s OpenAIM Preferences").c_str());
        int index = 0;
        for (auto &page : pages) {
            auto row =
                SendDlgItemMessageA(h, 1131, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(page.label));
            if (page.page == editor.page) index = static_cast<int>(row);
        }
        SendDlgItemMessageA(h, 1131, LB_SETCURSEL, index, 0);
        if (!ShowPage(h, editor, index)) EndDialog(h, -1);
        return TRUE;
    }
    if (msg != WM_COMMAND && msg != WM_CLOSE) return FALSE;
    auto *editor = reinterpret_cast<Editor *>(GetWindowLongPtrA(h, DWLP_USER));
    if (!editor) return FALSE;
    int id = msg == WM_CLOSE ? IDCANCEL : LOWORD(wp);
    if (id == 1131 && HIWORD(wp) == LBN_SELCHANGE) {
        auto index = SendDlgItemMessageA(h, 1131, LB_GETCURSEL, 0, 0);
        if (!ShowPage(h, *editor, static_cast<int>(index))) EndDialog(h, -1);
    } else if (id == 264 || id == IDOK) {
        if (!(editor->draft == editor->live)) editor->apply(editor->draft);
        EnableWindow(GetDlgItem(h, 264), FALSE);
        if (id == IDOK) EndDialog(h, IDOK);
    } else if (id == IDCANCEL) {
        if (editor->draft == editor->live ||
            MessageBoxA(h, "Discard changes made since you last clicked Apply?", "OpenAIM Preferences",
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES)
            EndDialog(h, IDCANCEL);
    } else {
        return FALSE;
    }
    return TRUE;
}
} // namespace

void EditOptions(HWND owner, Page start, const std::string &me, bool online, const Preferences &live,
                 void (*apply)(const Preferences &)) {
    Editor editor{start, me, online, live, apply, live};
    auto result = DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(291), owner, Shell,
                                  reinterpret_cast<LPARAM>(&editor));
    if (editor.preview) DeleteObject(editor.preview);
    if (result == -1)
        MessageBoxA(owner, "This preferences page could not be opened.", "OpenAIM", MB_ICONERROR);
}
} // namespace classic
