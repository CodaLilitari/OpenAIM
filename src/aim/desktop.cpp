// AIM 5.9 presentation and local interaction. See docs/SCREENSHOTS.md.
#define NOMINMAX
#include "art.h"
#include "desktop.h"
#include "buddy_files.h"
#include "preferences.h"
#include "art_setup.h"
#include <commctrl.h>
#include <richedit.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <sstream>
#include <utility>

namespace {
using namespace classic;

struct PeerState {
    int warning = 0;
    bool blocked = false;
};

struct Ui {
    Desktop *data = nullptr;
    std::vector<std::string> groups{"Buddies", "Family", "Co-Workers"};
    HWND buddy = nullptr, signOn = nullptr, room = nullptr;
    std::map<std::string, HWND> ims;
    std::map<std::string, int> warnings;
    std::set<std::string> members;
    std::vector<std::string> roomMembers;
    Preferences prefs;
    std::vector<Contact> contacts;
    HFONT font = nullptr, rosterFont = nullptr, awayFont = nullptr, groupFont = nullptr;
    bool away = false;
} ui;

bool Other(const std::string &name) {
    return !name.empty() && PeerKey(name) != PeerKey(ui.data->myScreenName);
}

bool Blocked(const Preferences &prefs, const std::string &name) {
    auto key = PeerKey(name);
    return Other(name) && !prefs.permits(key, ui.members.count(key) != 0);
}

PeerState State(const std::string &name) {
    auto found = ui.warnings.find(PeerKey(name));
    return {found == ui.warnings.end() ? 0 : found->second, Blocked(ui.prefs, name)};
}

void BlockBuddy(HWND owner, const std::string &name);
void RefreshActions(HWND hwnd);
void Populate(HWND hwnd);
void ApplyPreferences(const Preferences &prefs);
void ShowPreferences(HWND owner, Page start);

HWND Control(HWND window, int id, const char *type, const char *caption, DWORD style, int x = 0, int y = 0,
             int w = 0, int h = 0, DWORD ex = 0) {
    auto ctrl = CreateWindowExA(ex, type, caption, WS_CHILD | WS_VISIBLE | style, x, y, w, h, window,
                                reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                GetModuleHandleA(nullptr), nullptr);
    SendMessageA(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(ui.font), FALSE);
    return ctrl;
}

void Action(HWND window, int id, const char *caption, int x = 0, int y = 0, int w = 0, int h = 0) {
    Control(window, id, "BUTTON", caption, WS_TABSTOP | BS_OWNERDRAW, x, y, w, h);
}

void Move(HWND window, int id, int x, int y, int w, int h) {
    MoveWindow(GetDlgItem(window, id), x, y, w, h, TRUE);
}

HWND Window(const char *cls, const std::string &title, int x, int y, int w, int h, HMENU menu = nullptr,
            DWORD style = WS_OVERLAPPEDWINDOW) {
    RECT r{0, 0, w, h};
    AdjustWindowRectEx(&r, style, menu != nullptr, 0);
    return CreateWindowExA(0, cls, title.c_str(), style | WS_CLIPCHILDREN, x, y, r.right - r.left,
                           r.bottom - r.top, nullptr, menu, GetModuleHandleA(nullptr), nullptr);
}

HMENU Submenu(HMENU bar, const char *label) {
    HMENU m = CreatePopupMenu();
    AppendMenuA(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m), label);
    return m;
}

void Display(HWND hwnd, int focus) {
    ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(hwnd);
    SetFocus(GetDlgItem(hwnd, focus));
}

std::string Name(HWND control) {
    char text[64]{};
    GetWindowTextA(control, text, sizeof(text));
    std::string value(text);
    auto start = value.find_first_not_of(" \t");
    return start == std::string::npos ? "" : value.substr(start, value.find_last_not_of(" \t") - start + 1);
}

std::wstring ChooseArtwork(HWND owner = nullptr) {
    auto selected = art_setup::choose(
        owner, L"OpenAIM-5.9.3861", L"AIM 5.9.3861",
        L"Use AIMRES.DLL from English AIM 5.9.3861 for its Sign On banner, icons and toolbar buttons.",
        {{L"AIMRES.DLL", L"*.dll", ValidateLocalArt}}, owner != nullptr);
    return selected.front();
}

void ShowContacts() {
    SetWindowTextA(ui.buddy, (ui.data->myScreenName + "'s Buddy List").c_str());
    Display(ui.buddy, Roster);
    if (ui.signOn) DestroyWindow(ui.signOn);
}

void ShowSignOn() {
    if (!ui.signOn)
        ui.signOn = Window("OpenAimSignOn", "Sign On - OpenAIM", 22, 20, 222, 404, nullptr,
                           WS_OVERLAPPED | WS_SYSMENU | WS_CAPTION | WS_MINIMIZEBOX);
    if (!ui.signOn) return;
    while (!ui.ims.empty())
        DestroyWindow(ui.ims.begin()->second);
    if (ui.room) DestroyWindow(ui.room);
    ui.warnings.clear();
    ApplyPreferences(Preferences{});
    Populate(ui.buddy);
    ShowWindow(ui.buddy, SW_HIDE);
    Display(ui.signOn, ScreenName);
}

LRESULT CALLBACK SignOnProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            auto user = Control(hwnd, ScreenName, "COMBOBOX", "",
                                CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_TABSTOP, 15, 193, 198, 110);
            SendMessageA(user, CB_LIMITTEXT, 32, 0);
            SendMessageA(user, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ui.data->myScreenName.c_str()));
            SendMessageA(user, CB_SETCURSEL, 0, 0);
            Action(hwnd, GetName, "Get a Screen Name", 14, 215, 106, 17);
            Control(hwnd, Password, "EDIT", "Offline preview", WS_DISABLED, 15, 256, 198, 21,
                    WS_EX_CLIENTEDGE);
            Action(hwnd, Forgot, "Forgot Password?", 14, 278, 99, 17);
            Control(hwnd, SavePass, "BUTTON", "Save password", BS_AUTOCHECKBOX | WS_DISABLED, 15, 301, 107,
                    19);
            Control(hwnd, AutoLogin, "BUTTON", "Auto-login", BS_AUTOCHECKBOX | WS_DISABLED, 138, 301, 81,
                    19);
            Action(hwnd, Help, "&Help", 3, 327, 38, 43);
            Action(hwnd, Setup, "Se&tup", 45, 327, 42, 43);
            Action(hwnd, SignOn, "&Sign On", 150, 327, 60, 43);
            return 0;
        }
        case WM_DRAWITEM:
            Button(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
            return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            SignOnLabels(BeginPaint(hwnd, &paint));
            EndPaint(hwnd, &paint);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case GetName:
                    SetDlgItemTextA(hwnd, ScreenName, "");
                    SetFocus(GetDlgItem(hwnd, ScreenName));
                    return 0;
                case Help: {
                    RECT button{};
                    GetWindowRect(GetDlgItem(hwnd, Help), &button);
                    HMENU menu = CreatePopupMenu();
                    AppendMenuA(menu, MF_STRING, Forgot, "Sign On &Help");
                    AppendMenuA(menu, MF_STRING, Artwork, "Art&work...");
                    TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_BOTTOMALIGN, button.left, button.top, 0, hwnd,
                                   nullptr);
                    DestroyMenu(menu);
                    return 0;
                }
                case Artwork:
                    ChooseArtwork(hwnd);
                    return 0;
                case Forgot:
                    MessageBoxA(hwnd,
                                "Enter a screen name or ICQ number to preview your Buddy List.\n"
                                "This local session has no account or password. Messages stay here.",
                                "OpenAIM Help", MB_ICONINFORMATION);
                    return 0;
                case Setup:
                    MessageBoxA(
                        hwnd,
                        "Offline preview\n\nSign On opens a local Buddy List. Password saving and "
                        "Auto-login are unavailable.\n\nUse openaim_cli for a configured OSCAR server."
                        "\n\nTo change artwork, open Help > Artwork on the Buddy List.",
                        "OpenAIM Setup", MB_ICONINFORMATION);
                    return 0;
                case SignOn:
                case IDOK: {
                    auto name = Name(GetDlgItem(hwnd, ScreenName));
                    if (name.empty()) {
                        SetFocus(GetDlgItem(hwnd, ScreenName));
                        MessageBeep(MB_ICONEXCLAMATION);
                        return 0;
                    }
                    ui.data->myScreenName = name;
                    ShowContacts();
                    return 0;
                }
                case IDCANCEL:
                    SendMessageA(hwnd, WM_CLOSE, 0, 0);
                    return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            DestroyWindow(ui.buddy);
            return 0;
        case WM_DESTROY:
            ui.signOn = nullptr;
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// The roster's lParam holds a one-based contact index. Group headers use zero.
int Index(HWND tree, HTREEITEM item) {
    TVITEMA row{};
    row.hItem = item;
    row.mask = TVIF_PARAM;
    return item && TreeView_GetItem(tree, &row) ? static_cast<int>(row.lParam) - 1 : -1;
}

int Selected() {
    HWND tree = GetDlgItem(ui.buddy, Roster);
    return Index(tree, TreeView_GetSelection(tree));
}

HTREEITEM AddRow(HWND tree, HTREEITEM parent, const std::string &label, int index = -1) {
    TVINSERTSTRUCTA row{};
    row.hParent = parent;
    row.hInsertAfter = TVI_LAST;
    row.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE;
    row.item.stateMask = TVIS_BOLD;
    row.item.state = index < 0 ? TVIS_BOLD : 0;
    row.item.lParam = index + 1;
    row.item.pszText = const_cast<char *>(label.c_str());
    return TreeView_InsertItem(tree, &row);
}

bool Editing(HWND hwnd) {
    return TabCtrl_GetCurSel(GetDlgItem(hwnd, Tabs)) == 1;
}

void Populate(HWND hwnd) {
    auto tree = GetDlgItem(hwnd, Roster);
    bool editing = Editing(hwnd);
    ui.members.clear();
    for (const auto &contact : ui.contacts) ui.members.insert(PeerKey(contact.name));
    if (ui.prefs.rule == ContactRule::Buddies) {
        for (const auto &im : ui.ims) RefreshActions(im.second);
        if (ui.room) RefreshActions(ui.room);
    }
    TreeView_DeleteAllItems(tree);
    auto groups = ui.groups;
    if (!editing) groups.emplace_back("Offline");
    for (auto &group : groups) {
        bool offline = !editing && group == "Offline";
        int total = 0;
        std::vector<int> visible;
        for (size_t i = 0; i < ui.contacts.size(); ++i) {
            const auto &c = ui.contacts[i];
            if (!offline && c.group != group) continue;
            ++total;
            if (editing || (offline != c.online)) visible.push_back(static_cast<int>(i));
        }
        auto label =
            editing ? group
                    : group + " (" + std::to_string(visible.size()) + "/" + std::to_string(total) + ")";
        auto header = AddRow(tree, TVI_ROOT, label);
        for (int i : visible)
            AddRow(tree, header,
                   ui.contacts[i].name + (State(ui.contacts[i].name).blocked ? " (blocked)" : ""), i);
        if (!offline) TreeView_Expand(tree, header, TVE_EXPAND);
    }
    TreeView_SelectItem(tree, TreeView_GetRoot(tree));
    for (int id : {Im, Chat, Info, Away, Setup})
        ShowWindow(GetDlgItem(hwnd, id), editing ? SW_HIDE : SW_SHOW);
    for (int id : {Add, Mobile, AddGroup, Remove, ReturnToList})
        ShowWindow(GetDlgItem(hwnd, id), editing ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(hwnd, Status), editing ? SW_HIDE : SW_SHOW);
    SetDlgItemTextA(hwnd, Status, ui.away ? "Away" : "Available");
}

// Stage an entire dialog transaction, including any nested New Group dialogs.
// Cancelling the outer dialog must leave the visible list untouched.
struct RosterEdit {
    std::vector<std::string> groups;
    size_t group = 0;
    std::vector<Contact> additions;
};

bool SameName(const std::string &a, const std::string &b) {
    return lstrcmpiA(a.c_str(), b.c_str()) == 0;
}

bool NewContact(RosterEdit &edit, const std::string &name, const std::string &mobile = {}) {
    auto duplicate = [&](const Contact &c) {
        return SameName(name, c.name) || (!mobile.empty() && mobile == c.mobile);
    };
    if (name.empty() || name.size() > 32 ||
        std::any_of(ui.contacts.begin(), ui.contacts.end(), duplicate) ||
        std::any_of(edit.additions.begin(), edit.additions.end(), duplicate))
        return false;
    edit.additions.push_back({name, edit.groups[edit.group], true, false, mobile});
    return true;
}

struct Country {
    const char *label, *prefix;
};
constexpr Country countries[] = {{"United States / Canada (+1)", "+1"},
                                 {"United Kingdom (+44)", "+44"},
                                 {"Australia (+61)", "+61"},
                                 {"France (+33)", "+33"},
                                 {"Germany (+49)", "+49"},
                                 {"Japan (+81)", "+81"}};

INT_PTR CALLBACK RosterDialog(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(hwnd, DWLP_USER, lp);
        auto &edit = *reinterpret_cast<RosterEdit *>(lp);
        if (GetDlgItem(hwnd, 370)) {
            SendDlgItemMessageA(hwnd, 370, EM_SETLIMITTEXT, 32, 0);
        } else if (GetDlgItem(hwnd, 498)) {
            SendDlgItemMessageA(hwnd, 720, STM_SETICON, GetClassLongPtrA(ui.buddy, GCLP_HICON), 0);
            for (auto &group : edit.groups)
                SendDlgItemMessageA(hwnd, 227, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(group.c_str()));
            SendDlgItemMessageA(hwnd, 227, CB_SETCURSEL, edit.group, 0);
            SendDlgItemMessageA(hwnd, 498, EM_SETLIMITTEXT, 4096, 0);
            SetFocus(GetDlgItem(hwnd, 498));
            return FALSE;
        } else {
            for (auto &country : countries)
                SendDlgItemMessageA(hwnd, 109, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(country.label));
            SendDlgItemMessageA(hwnd, 109, CB_SETCURSEL, 0, 0);
            SendDlgItemMessageA(hwnd, 1693, EM_SETLIMITTEXT, 14, 0);
            SendDlgItemMessageA(hwnd, 1702, EM_SETLIMITTEXT, 32, 0);
        }
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    auto &edit = *reinterpret_cast<RosterEdit *>(GetWindowLongPtrA(hwnd, DWLP_USER));
    if (LOWORD(wp) == 551) {
        if (DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(249), hwnd, RosterDialog,
                            reinterpret_cast<LPARAM>(&edit)) == IDOK) {
            SendDlgItemMessageA(hwnd, 227, CB_ADDSTRING, 0,
                                reinterpret_cast<LPARAM>(edit.groups.back().c_str()));
            SendDlgItemMessageA(hwnd, 227, CB_SETCURSEL, edit.group, 0);
            SetFocus(GetDlgItem(hwnd, 498));
        }
        return TRUE;
    }
    if (LOWORD(wp) != IDOK) return FALSE;
    edit.additions.clear();
    if (GetDlgItem(hwnd, 370)) {
        auto group = Name(GetDlgItem(hwnd, 370));
        if (group.empty() || SameName(group, "Offline") ||
            std::any_of(edit.groups.begin(), edit.groups.end(),
                        [&](const auto &s) { return SameName(s, group); })) {
            MessageBoxA(hwnd, "Enter a new group name. Offline is reserved.", "New Group",
                        MB_ICONINFORMATION);
            SetFocus(GetDlgItem(hwnd, 370));
            return TRUE;
        }
        edit.group = edit.groups.size();
        edit.groups.push_back(group);
    } else if (GetDlgItem(hwnd, 498)) {
        auto selected = SendDlgItemMessageA(hwnd, 227, CB_GETCURSEL, 0, 0);
        if (selected == CB_ERR) return TRUE;
        edit.group = static_cast<size_t>(selected);
        char buffer[4097]{};
        GetDlgItemTextA(hwnd, 498, buffer, sizeof(buffer));
        std::istringstream input(buffer);
        std::string line;
        while (std::getline(input, line)) {
            size_t begin = line.find_first_not_of(" \t\r");
            if (begin == std::string::npos) continue;
            auto name = line.substr(begin, line.find_last_not_of(" \t\r") - begin + 1);
            if (!NewContact(edit, name)) {
                SetDlgItemTextA(hwnd, 721, "Check for duplicate names or names longer than 32 characters.");
                SetFocus(GetDlgItem(hwnd, 498));
                return TRUE;
            }
        }
        if (edit.additions.empty()) {
            SetDlgItemTextA(hwnd, 721, "Enter at least one screen name.");
            SetFocus(GetDlgItem(hwnd, 498));
            return TRUE;
        }
    } else {
        auto selected = SendDlgItemMessageA(hwnd, 109, CB_GETCURSEL, 0, 0);
        if (selected == CB_ERR) return TRUE;
        auto digits = Name(GetDlgItem(hwnd, 1693));
        auto alias = Name(GetDlgItem(hwnd, 1702));
        auto phone = countries[selected].prefix + digits;
        if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos ||
            phone.size() > 16 || !NewContact(edit, alias.empty() ? phone : alias, phone)) {
            MessageBoxA(hwnd, "Enter a number using digits only. The number and display name must be new.",
                        "Specify Mobile Number", MB_ICONINFORMATION);
            SetFocus(GetDlgItem(hwnd, 1693));
            return TRUE;
        }
    }
    EndDialog(hwnd, IDOK);
    return TRUE;
}

size_t GroupIndex(HWND tree, HTREEITEM item) {
    if (auto parent = TreeView_GetParent(tree, item)) item = parent;
    size_t index = 0;
    for (auto row = TreeView_GetRoot(tree); row && row != item; row = TreeView_GetNextSibling(tree, row))
        ++index;
    return index;
}

void EditRoster(HWND hwnd, int command) {
    HWND tree = GetDlgItem(hwnd, Roster);
    RosterEdit edit{ui.groups, GroupIndex(tree, TreeView_GetSelection(tree)), {}};
    if (edit.group >= edit.groups.size()) edit.group = 0;
    int dialog = command == Add ? 109 : command == Mobile ? 341 : 249;
    if (DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(dialog), hwnd, RosterDialog,
                        reinterpret_cast<LPARAM>(&edit)) != IDOK)
        return;
    ui.groups = std::move(edit.groups);
    ui.contacts.insert(ui.contacts.end(), edit.additions.begin(), edit.additions.end());
    Populate(hwnd);
    auto row = TreeView_GetRoot(tree);
    for (size_t i = 0; i < edit.group && row; ++i)
        row = TreeView_GetNextSibling(tree, row);
    if (!edit.additions.empty()) {
        row = TreeView_GetChild(tree, row);
        while (row && TreeView_GetNextSibling(tree, row))
            row = TreeView_GetNextSibling(tree, row);
    }
    TreeView_SelectItem(tree, row);
    TreeView_EnsureVisible(tree, row);
    SetFocus(tree);
}

void MessageWindow(const std::string &name, bool chat = false);

void BuddyInfo(HWND owner, const std::string &name) {
    auto state = State(name);
    std::string text = name;
    auto contact = std::find_if(ui.contacts.begin(), ui.contacts.end(),
                                [&](auto &c) { return SameName(c.name, name); });
    if (contact != ui.contacts.end()) {
        text += "\n" + contact->group + "\n" +
                (!contact->online ? "Offline"
                 : contact->away  ? "Away"
                                  : "Online");
        if (!contact->mobile.empty()) text += "\n" + contact->mobile + " (local only)";
    }
    text += "\nWarning Level: " + std::to_string(state.warning) + "%";
    if (state.blocked) text += "\nBlocked for this session";
    MessageBoxA(owner, text.c_str(), "Buddy Info", MB_ICONINFORMATION);
}

void BuddyAction(HWND hwnd, int command) {
    int i = Selected();
    if (command == Block) {
        if (i >= 0) BlockBuddy(hwnd, ui.contacts[i].name);
        return;
    }
    if (i < 0) {
        HWND tree = GetDlgItem(hwnd, Roster);
        auto item = TreeView_GetSelection(tree);
        auto child = TreeView_GetChild(tree, item);
        if (command == Remove) {
            auto group = GroupIndex(tree, item);
            if (child || group < 3 || group >= ui.groups.size()) {
                MessageBoxA(hwnd, "Select a buddy or an empty group you created.", "List Setup",
                            MB_ICONINFORMATION);
            } else if (MessageBoxA(hwnd, ("Delete the group " + ui.groups[group] + "?").c_str(),
                                   "List Setup", MB_YESNO | MB_DEFBUTTON2) == IDYES) {
                ui.groups.erase(ui.groups.begin() + group);
                Populate(hwnd);
            }
            return;
        }
        if (!child) {
            MessageBeep(MB_ICONEXCLAMATION);
            return;
        }
        TreeView_SelectItem(tree, child);
        i = Index(tree, child);
    }
    if (i < 0) return;
    const auto &c = ui.contacts[i];
    if (command == Info) {
        BuddyInfo(hwnd, c.name);
    } else if (command == Remove) {
        if (MessageBoxA(hwnd, ("Remove " + c.name + " from the local list?").c_str(), "List Setup",
                        MB_YESNO | MB_DEFBUTTON2) == IDYES) {
            ui.contacts.erase(ui.contacts.begin() + i);
            Populate(hwnd);
        }
    } else {
        MessageWindow(c.name);
    }
}

HMENU BuddyMenu() {
    HMENU bar = CreateMenu();
    auto aim = Submenu(bar, "&My AIM");
    AppendMenuA(aim, MF_STRING, Away, "Set &Away");
    AppendMenuA(aim, MF_STRING, Setup, "Setup &Buddy List...\tAlt+S");
    auto options = Submenu(aim, "Edit &Options");
    AppendMenuA(options, MF_STRING, EditPreferences, "Edit &Preferences...\tF3");
    AppendMenuA(aim, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(aim, MF_STRING, LoadList, "&Load Buddy List...");
    AppendMenuA(aim, MF_STRING, SaveList, "&Save Buddy List...");
    AppendMenuA(aim, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(aim, MF_STRING, SignOff, "S&ign Off");
    AppendMenuA(aim, MF_STRING, Quit, "E&xit");
    auto people = Submenu(bar, "&People");
    AppendMenuA(people, MF_STRING, Info, "Get Buddy Inf&o...\tAlt+O");
    AppendMenuA(people, MF_STRING, Im, "Send &Instant Message...\tAlt+I");
    AppendMenuA(people, MF_STRING, Chat, "Join &Chat Room...");
    AppendMenuA(people, MF_STRING, Add, "&Add Buddy...");
    AppendMenuA(people, MF_STRING, Block, "Bloc&k Buddy...");
    auto help = Submenu(bar, "&Help");
    AppendMenuA(help, MF_STRING, Artwork, "Art&work...");
    AppendMenuA(help, MF_STRING, About, "&About OpenAIM...");
    return bar;
}

void LayoutBuddy(HWND hwnd, int w, int h) {
    Move(hwnd, Tabs, 1, 72, w - 2, 25);
    Move(hwnd, Roster, 2, 96, w - 4, h - 162);
    Move(hwnd, Status, 2, h - 66, w - 4, 19);
    int n = 0;
    for (int id : {Im, Chat, Info, Away, Setup}) {
        Move(hwnd, id, n * w / 5, h - 46, (n + 1) * w / 5 - n * w / 5, 44);
        ++n;
    }
    n = 0;
    for (int id : {Add, Mobile, AddGroup, Remove}) {
        Move(hwnd, id, n * w / 4, h - 66, (n + 1) * w / 4 - n * w / 4, 40);
        ++n;
    }
    Move(hwnd, ReturnToList, (w - 140) / 2, h - 25, 140, 23);
}

LRESULT Notify(HWND hwnd, NMHDR *event) {
    HWND tree = GetDlgItem(hwnd, Roster);
    switch (event->code) {
        case TCN_SELCHANGE:
            Populate(hwnd);
            return 0;
        case NM_DBLCLK: {
            if (event->hwndFrom != tree || Editing(hwnd)) break;
            TVHITTESTINFO hit{};
            GetCursorPos(&hit.pt);
            ScreenToClient(tree, &hit.pt);
            if (Index(tree, TreeView_HitTest(tree, &hit)) >= 0) BuddyAction(hwnd, Im);
            break;
        }
        case NM_CUSTOMDRAW: {
            if (event->hwndFrom != tree) break;
            auto draw = reinterpret_cast<NMTVCUSTOMDRAW *>(event);
            if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                auto item = reinterpret_cast<HTREEITEM>(draw->nmcd.dwItemSpec);
                int i = static_cast<int>(draw->nmcd.lItemlParam) - 1;
                if (item == TreeView_GetSelection(tree)) {
                    draw->clrText = RGB(0, 0, 0);
                    draw->clrTextBk = RGB(255, 248, 123);
                }
                if (i < 0) {
                    SelectObject(draw->nmcd.hdc, ui.groupFont);
                    return CDRF_NEWFONT | CDRF_NOTIFYPOSTPAINT;
                }
                if (item != TreeView_GetSelection(tree) &&
                    (!ui.contacts[i].online || ui.contacts[i].away)) {
                    draw->clrText = RGB(124, 124, 124);
                    SelectObject(draw->nmcd.hdc, ui.awayFont);
                    return CDRF_NEWFONT;
                }
            } else if (draw->nmcd.dwDrawStage == CDDS_ITEMPOSTPAINT) {
                auto item = reinterpret_cast<HTREEITEM>(draw->nmcd.dwItemSpec);
                RECT row{};
                if (TreeView_GetChild(tree, item) && TreeView_GetItemRect(tree, item, &row, TRUE)) {
                    bool expanded = TreeView_GetItemState(tree, item, TVIS_EXPANDED) != 0;
                    LONG x = row.left - 10, y = (row.top + row.bottom) / 2;
                    RECT box{x - 7, y - 7, x + 7, y + 7};
                    POINT down[] = {{x - 4, y - 2}, {x + 4, y - 2}, {x, y + 2}};
                    POINT right[] = {{x - 2, y - 4}, {x - 2, y + 4}, {x + 2, y}};
                    HDC dc = draw->nmcd.hdc;
                    int saved = SaveDC(dc);
                    FillRect(dc, &box, GetSysColorBrush(COLOR_WINDOW));
                    SelectObject(dc, GetStockObject(NULL_PEN));
                    SelectObject(dc, GetSysColorBrush(COLOR_WINDOWTEXT));
                    Polygon(dc, expanded ? down : right, 3);
                    RestoreDC(dc, saved);
                }
            }
            break;
        }
    }
    return 0;
}

LRESULT CALLBACK BuddyProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            auto tabs = Control(hwnd, Tabs, WC_TABCONTROLA, "", WS_TABSTOP);
            TCITEMA tab{};
            tab.mask = TCIF_TEXT;
            tab.pszText = const_cast<char *>("Online");
            TabCtrl_InsertItem(tabs, 0, &tab);
            tab.pszText = const_cast<char *>("List Setup");
            TabCtrl_InsertItem(tabs, 1, &tab);
            auto tree = Control(hwnd, Roster, WC_TREEVIEWA, "",
                                TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | WS_TABSTOP, 0, 0, 0,
                                0, WS_EX_CLIENTEDGE);
            TreeView_SetItemHeight(tree, 17);
            Control(hwnd, Status, "STATIC", "", SS_CENTER | SS_CENTERIMAGE | SS_SUNKEN);
            Action(hwnd, Im, "&IM");
            Action(hwnd, Chat, "&Chat");
            Action(hwnd, Info, "I&nfo");
            Action(hwnd, Away, "&Away");
            Action(hwnd, Setup, "Se&tup");
            Action(hwnd, Add, "&Add Buddy");
            Action(hwnd, Mobile, "&Mobile");
            Action(hwnd, AddGroup, "&Group");
            Action(hwnd, Remove, "&Delete");
            Control(hwnd, ReturnToList, "BUTTON", "&Return to Buddy List", BS_PUSHBUTTON | WS_TABSTOP);
            Populate(hwnd);
            return 0;
        }
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO *>(lp)->ptMinTrackSize = {230, 302};
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) LayoutBuddy(hwnd, LOWORD(lp), HIWORD(lp));
            return 0;
        case WM_DRAWITEM:
            Button(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
            return TRUE;
        case WM_NOTIFY:
            return Notify(hwnd, reinterpret_cast<NMHDR *>(lp));
        case WM_INITMENUPOPUP: {
            HMENU people = GetSubMenu(GetMenu(hwnd), 1);
            if (reinterpret_cast<HMENU>(wp) == people) {
                int index = Selected();
                std::string name = index >= 0 ? ui.contacts[index].name : "";
                ModifyMenuA(people, Block, MF_BYCOMMAND | (Other(name) ? MF_ENABLED : MF_GRAYED), Block,
                            State(name).blocked ? "Unbloc&k Buddy..." : "Bloc&k Buddy...");
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            RECT r{};
            GetClientRect(hwnd, &r);
            int x = (r.right - 151) / 2;
            Banner(BeginPaint(hwnd, &ps), {x, 4, x + 151, 68}, true);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case Im:
                case Info:
                case Block:
                case Remove:
                    BuddyAction(hwnd, LOWORD(wp));
                    return 0;
                case Chat:
                    MessageWindow("RetroAIM", true);
                    return 0;
                case EditPreferences:
                    ShowPreferences(hwnd, Page::Privacy);
                    return 0;
                case SaveList:
                case LoadList: {
                    const bool saving = LOWORD(wp) == SaveList;
                    if (BuddyFileDialog(hwnd, saving, ui.groups, ui.contacts) && !saving) Populate(hwnd);
                    SetFocus(GetDlgItem(hwnd, Roster));
                    return 0;
                }
                case SignOff:
                    ShowSignOn();
                    return 0;
                case Quit:
                    DestroyWindow(hwnd);
                    return 0;
                case Away:
                    ui.away = !ui.away;
                    CheckMenuItem(GetMenu(hwnd), Away, ui.away ? MF_CHECKED : MF_UNCHECKED);
                    SetDlgItemTextA(hwnd, Status, ui.away ? "Away" : "Available");
                    return 0;
                case Setup:
                    TabCtrl_SetCurSel(GetDlgItem(hwnd, Tabs), !Editing(hwnd));
                    Populate(hwnd);
                    return 0;
                case ReturnToList:
                    TabCtrl_SetCurSel(GetDlgItem(hwnd, Tabs), 0);
                    Populate(hwnd);
                    SetFocus(GetDlgItem(hwnd, Roster));
                    return 0;
                case Add:
                case AddGroup:
                case Mobile:
                    EditRoster(hwnd, LOWORD(wp));
                    return 0;
                case Artwork:
                    ChooseArtwork(hwnd);
                    return 0;
                case About: {
                    std::string text =
                        "OpenAIM 5.9.3861\nLocal preview. Messages stay on this computer.\n\n";
                    text += std::string(ArtStatus()) + "\n";
                    text += ui.data->idleStatus + "\n" + ui.data->protoStatus;
                    MessageBoxA(hwnd, text.c_str(), "About OpenAIM", MB_ICONINFORMATION);
                    return 0;
                }
            }
            break;
        case WM_DESTROY:
            while (!ui.ims.empty())
                DestroyWindow(ui.ims.begin()->second);
            if (ui.room) DestroyWindow(ui.room);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

HMENU ConversationMenu(bool room) {
    HMENU bar = CreateMenu();
    auto file = Submenu(bar, "&File");
    AppendMenuA(file, MF_STRING, Clear, "C&lear Window");
    AppendMenuA(file, MF_STRING, room ? ChatPreferences : ImPreferences,
                room ? "C&hat Preferences..." : "&IM Preferences...");
    AppendMenuA(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(file, MF_STRING, Close, "&Close");
    auto edit = Submenu(bar, "&Edit");
    AppendMenuA(edit, MF_STRING, Undo, "&Undo\tCtrl+Z");
    AppendMenuA(edit, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(edit, MF_STRING, Cut, "Cu&t\tCtrl+X");
    AppendMenuA(edit, MF_STRING, Copy, "&Copy\tCtrl+C");
    AppendMenuA(edit, MF_STRING, Paste, "&Paste\tCtrl+V");
    AppendMenuA(edit, MF_STRING, SelectAll, "Select &All\tCtrl+A");
    if (!room) {
        auto insert = Submenu(bar, "I&nsert");
        AppendMenuA(insert, MF_STRING, Smile, "&Smiley...");
        AppendMenuA(insert, MF_STRING, Link, "&Link...");
        AppendMenuA(insert, MF_STRING, Timestamp, "&Timestamp\tF2");
    }
    auto people = Submenu(bar, "&People");
    AppendMenuA(people, MF_STRING, Info, room ? "&Get Info..." : "&Info...\tAlt+O");
    if (room) AppendMenuA(people, MF_STRING, Direct, "&IM");
    AppendMenuA(people, MF_STRING, Warn, "&Warn...");
    if (!room) AppendMenuA(people, MF_STRING, Block, "&Block...");
    AppendMenuA(people, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(people, MF_STRING, Im, "Buddy &List");
    if (!room) {
        AppendMenuA(people, MF_STRING, Chat, "Join &Chat Room...");
        AppendMenuA(bar, MF_RIGHTJUSTIFY | MF_DISABLED, WarningLevel, "");
    } else {
        auto view = Submenu(bar, "&View");
        AppendMenuA(view, MF_STRING, Timestamp, "&Timestamp\tF2");
        // Keep the existing formatting commands reachable from Edit in a room.
        AppendMenuA(edit, MF_SEPARATOR, 0, nullptr);
        AppendMenuA(edit, MF_STRING, Smile, "&Smiley...");
        AppendMenuA(edit, MF_STRING, Link, "&Link...");
    }
    return bar;
}

void LayoutConversation(HWND hwnd, int w, int h, bool room) {
    const int middle = h - 148;
    Move(hwnd, History, 5, 5, w - 10 - (room ? 112 : 0), middle - 10);
    if (room) Move(hwnd, People, w - 112, 5, 107, middle - 10);
    int x = 7;
    for (int id : {Color, Highlight, Smaller, Normal, Larger, Bold, Italic, Underline, Link, Smile}) {
        int width = id == Link ? 39 : 27;
        Move(hwnd, id, x, middle, width, 23);
        x += width;
        if (id == Highlight || id == Larger || id == Underline) x += 8;
    }
    Move(hwnd, Input, 5, middle + 26, w - 10, 53);
    Move(hwnd, Warn, 5, h - 52, 44, 47);
    Move(hwnd, room ? Direct : Block, 49, h - 52, 44, 47);
    Move(hwnd, Expressions, w - 282, h - 52, 78, 47);
    Move(hwnd, Games, w - 204, h - 52, 56, 47);
    Move(hwnd, Talk, w - 148, h - 52, 69, 47);
    Move(hwnd, Send, w - 70, h - 52, 64, 47);
}

void ApplyStyle(HWND edit, CHARFORMAT2A &cf, WPARAM scope = SCF_SELECTION) {
    SendMessageA(edit, EM_SETCHARFORMAT, scope, reinterpret_cast<LPARAM>(&cf));
}

void Style(HWND edit, COLORREF color, bool bold, WPARAM scope = SCF_SELECTION) {
    CHARFORMAT2A cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_COLOR | CFM_BACKCOLOR | CFM_SIZE | CFM_FACE;
    cf.dwEffects = CFE_AUTOBACKCOLOR | (bold ? CFE_BOLD : 0);
    cf.yHeight = 220;
    cf.crTextColor = color;
    lstrcpyA(cf.szFaceName, "Times New Roman");
    ApplyStyle(edit, cf, scope);
}

void Format(HWND edit, int id) {
    CHARFORMAT2A cf{};
    cf.cbSize = sizeof(cf);
    SendMessageA(edit, EM_GETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
    if (id == Color) {
        cf.dwMask = CFM_COLOR;
        cf.dwEffects &= ~CFE_AUTOCOLOR;
        cf.crTextColor = cf.crTextColor == 0                ? RGB(0, 0, 225)
                         : cf.crTextColor == RGB(0, 0, 225) ? RGB(209, 0, 0)
                                                            : 0;
    } else if (id == Highlight) {
        cf.dwMask = CFM_BACKCOLOR;
        cf.dwEffects ^= CFE_AUTOBACKCOLOR;
        cf.crBackColor = RGB(255, 249, 114);
    } else if (id == Smaller || id == Larger || id == Normal) {
        cf.dwMask = CFM_SIZE;
        cf.yHeight = id == Normal ? 220 : std::clamp(cf.yHeight + (id == Larger ? 20 : -20), 140L, 720L);
    } else {
        cf.dwMask = id == Bold ? CFM_BOLD : id == Italic ? CFM_ITALIC : CFM_UNDERLINE;
        cf.dwEffects ^= cf.dwMask;
    }
    ApplyStyle(edit, cf);
    SetFocus(edit);
}

void Insert(HWND edit, const std::string &text) {
    SendMessageA(edit, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(text.c_str()));
}

void BeginLine(HWND history, const std::string &from, bool mine) {
    SendMessageA(history, EM_SETSEL, -1, -1);
    Style(history, mine ? RGB(212, 0, 0) : RGB(0, 0, 225), true);
    auto speaker = from;
    if (ui.prefs.timestamps && from == ui.data->myScreenName) {
        char time[40]{};
        if (GetTimeFormatA(LOCALE_USER_DEFAULT, 0, nullptr, "h:mm:ss tt", time, sizeof(time)))
            speaker += std::string(" (") + time + ")";
    }
    Insert(history, speaker + ": ");
    Style(history, 0, false);
}

void EndLine(HWND history) {
    SendMessageA(history, EM_SETSEL, -1, -1);
    if (SendMessageA(history, EM_LINELENGTH, -1, 0) > 0) Insert(history, "\r");
    SendMessageA(history, EM_SCROLLCARET, 0, 0);
    SendMessageA(history, EM_EMPTYUNDOBUFFER, 0, 0);
}

std::string Recipient(HWND hwnd) {
    if (auto list = GetDlgItem(hwnd, People)) {
        LRESULT index = SendMessageA(list, LB_GETCURSEL, 0, 0);
        if (index == LB_ERR) return {};
        LRESULT length = SendMessageA(list, LB_GETTEXTLEN, index, 0);
        if (length <= 0 || length > 256) return {};
        char name[257]{};
        if (SendMessageA(list, LB_GETTEXT, index, reinterpret_cast<LPARAM>(name)) == LB_ERR) return {};
        return name;
    }
    for (auto &im : ui.ims)
        if (im.second == hwnd) return im.first;
    return {};
}

bool CanWarn(const std::string &name) {
    auto state = State(name);
    // The English client excludes numerical ICQ identifiers (strings 2063/2064).
    return Other(name) && !state.blocked && state.warning < 100 &&
           name.find_first_not_of("0123456789 ") != std::string::npos;
}

bool CanSend(HWND hwnd) {
    if (!GetWindowTextLengthA(GetDlgItem(hwnd, Input))) return false;
    return GetDlgItem(hwnd, People) || !State(Recipient(hwnd)).blocked;
}

void RefreshActions(HWND hwnd) {
    auto name = Recipient(hwnd);
    auto state = State(name);
    bool room = GetDlgItem(hwnd, People) != nullptr;
    auto menu = GetMenu(hwnd);
    CheckMenuItem(GetSubMenu(menu, room ? 3 : 2), Timestamp,
                  MF_BYCOMMAND | (ui.prefs.timestamps ? MF_CHECKED : MF_UNCHECKED));
    auto people = GetSubMenu(menu, room ? 2 : 3);
    auto toggle = [&](int id, bool enabled) {
        EnableMenuItem(people, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
        if (auto control = GetDlgItem(hwnd, id)) EnableWindow(control, enabled);
    };
    toggle(Info, !name.empty());
    toggle(Warn, CanWarn(name));
    if (room) {
        toggle(Direct, Other(name));
    } else {
        SetDlgItemTextA(hwnd, Block, state.blocked ? "Unbloc&k" : "Bloc&k");
        ModifyMenuA(people, Block, MF_BYCOMMAND, Block, state.blocked ? "Un&block..." : "&Block...");
        toggle(Block, Other(name));
        std::string label;
        for (char ch : name.substr(0, 16)) {
            if (ch == '&') label += '&';
            label += ch;
        }
        label += "'s Warning Level: " + std::to_string(state.warning) + "%";
        ModifyMenuA(menu, WarningLevel, MF_BYCOMMAND | MF_RIGHTJUSTIFY | MF_DISABLED, WarningLevel,
                    label.c_str());
        DrawMenuBar(hwnd);
    }
    EnableWindow(GetDlgItem(hwnd, Send), CanSend(hwnd));
}

void Notice(HWND hwnd, const std::string &message) {
    auto history = GetDlgItem(hwnd, History);
    SendMessageA(history, EM_SETSEL, -1, -1);
    Style(history, RGB(91, 91, 91), false);
    Insert(history, message + "\r");
    EndLine(history);
}

void UpdatePeer(HWND owner, const std::string &name, const std::string &message) {
    for (auto &im : ui.ims) {
        if (PeerKey(im.first) != PeerKey(name)) continue;
        RefreshActions(im.second);
        Notice(im.second, message);
    }
    if (ui.room) {
        RefreshActions(ui.room);
        if (owner == ui.room) Notice(ui.room, message);
    }
}

void FillParticipants(HWND list, const std::string &selected = {}) {
    // Sort the room snapshot, not the current roster. Editing the Buddy List
    // while the room is open must not add or remove participants on a sort.
    auto names = ui.roomMembers;
    if (ui.prefs.alphabetic)
        std::stable_sort(names.begin(), names.end(),
                         [](auto &a, auto &b) { return lstrcmpiA(a.c_str(), b.c_str()) < 0; });
    SendMessageA(list, LB_RESETCONTENT, 0, 0);
    for (auto &name : names) {
        auto index = SendMessageA(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        if (name == selected) SendMessageA(list, LB_SETCURSEL, index, 0);
    }
}

void ApplyPreferences(const Preferences &prefs) {
    auto previous = ui.prefs;
    ui.prefs = prefs;
    auto tree = GetDlgItem(ui.buddy, Roster);
    if (previous.face != prefs.face || previous.points != prefs.points) {
        auto regular = RosterFont(tree, prefs);
        auto bold = RosterFont(tree, prefs, true);
        auto italic = RosterFont(tree, prefs, false, true);
        if (regular && bold && italic) {
            std::swap(ui.rosterFont, regular);
            std::swap(ui.groupFont, bold);
            std::swap(ui.awayFont, italic);
            SendMessageA(tree, WM_SETFONT, reinterpret_cast<WPARAM>(ui.rosterFont), TRUE);
            TreeView_SetItemHeight(tree, -1);
            TreeView_SetItemHeight(tree, std::max(17, TreeView_GetItemHeight(tree) + 2));
        }
        if (regular) DeleteObject(regular);
        if (bold) DeleteObject(bold);
        if (italic) DeleteObject(italic);
    }
    if (ui.room && previous.alphabetic != prefs.alphabetic)
        FillParticipants(GetDlgItem(ui.room, People), Recipient(ui.room));
    for (auto &im : ui.ims) {
        RefreshActions(im.second);
        if (Blocked(previous, im.first) != Blocked(ui.prefs, im.first)) {
            bool block = Blocked(ui.prefs, im.first);
            Notice(im.second, im.first + (block ? " is blocked for this session." : " is unblocked."));
        }
    }
    if (ui.room) RefreshActions(ui.room);
    if (previous.rule == prefs.rule && previous.allowed == prefs.allowed &&
        previous.blocked == prefs.blocked)
        return;
    // Update the row in place to keep the selected group, expansion state and scroll position.
    for (auto group = TreeView_GetRoot(tree); group; group = TreeView_GetNextSibling(tree, group)) {
        for (auto row = TreeView_GetChild(tree, group); row; row = TreeView_GetNextSibling(tree, row)) {
            int i = Index(tree, row);
            if (i < 0) continue;
            const auto &name = ui.contacts[i].name;
            bool block = Blocked(ui.prefs, name);
            if (block == Blocked(previous, name)) continue;
            auto label = name + (block ? " (blocked)" : "");
            TVITEMA item{};
            item.mask = TVIF_TEXT;
            item.hItem = row;
            item.pszText = label.data();
            TreeView_SetItem(tree, &item);
        }
    }
}

void ShowPreferences(HWND owner, Page start) {
    // The desktop has independent top-level windows. Avoid conflicting edits
    // to the same list while the modal dialog is staging changes.
    std::vector<HWND> paused;
    auto pause = [&](HWND window) {
        if (window && window != owner && IsWindowEnabled(window)) {
            paused.push_back(window);
            EnableWindow(window, FALSE);
        }
    };
    pause(ui.buddy);
    pause(ui.room);
    for (const auto &im : ui.ims)
        pause(im.second);
    EditOptions(owner, start, ui.data->myScreenName, ui.prefs, ApplyPreferences);
    for (auto window : paused)
        EnableWindow(window, TRUE);
}

void BlockBuddy(HWND owner, const std::string &name) {
    if (!Other(name)) return;
    bool block = !State(name).blocked;
    auto prefs = ui.prefs;
    auto key = PeerKey(name);
    // Switching to a populated inactive list could unexpectedly change other
    // contacts. Do not make that choice for the user or remove a roster entry.
    if (prefs.rule == ContactRule::Everyone && prefs.blocked.empty()) prefs.rule = ContactRule::Block;
    if (prefs.rule == ContactRule::Nobody && prefs.allowed.empty()) prefs.rule = ContactRule::Allow;
    if (prefs.rule != ContactRule::Allow && prefs.rule != ContactRule::Block) {
        if (MessageBoxA(owner,
                        "Your Privacy setting controls this buddy. Open Preferences to change "
                        "which list is active?",
                        "Privacy Preferences", MB_YESNO | MB_ICONQUESTION) == IDYES)
            ShowPreferences(owner, Page::Privacy);
        return;
    }
    std::string prompt = (block ? "Block " : "Unblock ") + name + "?\n\n";
    prompt += block ? "You won't be able to send instant messages to this buddy until you unblock "
                      "them or sign off. This affects only the local preview."
                    : "You will be able to send local instant messages to this buddy again.";
    if (MessageBoxA(owner, prompt.c_str(), block ? "Block Buddy" : "Unblock Buddy",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return;
    bool usingBlock = prefs.rule == ContactRule::Block;
    auto &names = usingBlock ? prefs.blocked : prefs.allowed;
    if (block == usingBlock)
        names[key] = name;
    else
        names.erase(key);
    ApplyPreferences(prefs);
}

struct Warning {
    std::string name;
    int current;
    int next;
    bool anonymous = false;
};

INT_PTR CALLBACK WarningDialog(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrA(hwnd, DWLP_USER, lp);
        auto &warning = *reinterpret_cast<Warning *>(lp);
        SetWindowTextA(hwnd, (warning.name + " : Send Warning").c_str());
    } else if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    } else if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        EndDialog(hwnd, IDOK);
        return TRUE;
    } else if (msg != WM_COMMAND || LOWORD(wp) != 383) {
        return FALSE;
    }
    auto &warning = *reinterpret_cast<Warning *>(GetWindowLongPtrA(hwnd, DWLP_USER));
    warning.anonymous = IsDlgButtonChecked(hwnd, 383) == BST_CHECKED;
    // Example increments for the local preview. No server policy is inferred from the template.
    warning.next = std::min(100, warning.current + (warning.anonymous ? 3 : 10));
    auto text = "Raise " + warning.name + "'s warning level from " + std::to_string(warning.current) +
                "% to " + std::to_string(warning.next) +
                "%? This preview changes the level for this session only. Nobody will be notified.";
    SetDlgItemTextA(hwnd, 384, text.c_str());
    return TRUE;
}

void WarnBuddy(HWND owner, const std::string &name) {
    if (!CanWarn(name)) return;
    Warning warning{name, State(name).warning, 0};
    if (DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(142), owner, WarningDialog,
                        reinterpret_cast<LPARAM>(&warning)) != IDOK)
        return;
    ui.warnings[PeerKey(name)] = warning.next;
    std::string from = warning.anonymous ? "Anonymous warning" : "Warning from " + ui.data->myScreenName;
    UpdatePeer(owner, name,
               from + " (local). " + name + " is now at " + std::to_string(warning.next) + "%.");
}

// Transfer formatting without using the system clipboard or accepting objects.
DWORD CALLBACK Collect(DWORD_PTR context, LPBYTE bytes, LONG count, LONG *copied) {
    reinterpret_cast<std::string *>(context)->append(reinterpret_cast<char *>(bytes), count);
    *copied = count;
    return 0;
}

struct Reader {
    const char *data;
    size_t remaining;
};

DWORD CALLBACK Supply(DWORD_PTR context, LPBYTE bytes, LONG count, LONG *copied) {
    auto &input = *reinterpret_cast<Reader *>(context);
    *copied = static_cast<LONG>(std::min(input.remaining, static_cast<size_t>(count)));
    std::memcpy(bytes, input.data, *copied);
    input.data += *copied;
    input.remaining -= *copied;
    return 0;
}

void SendLocal(HWND hwnd) {
    HWND editor = GetDlgItem(hwnd, Input);
    if (!CanSend(hwnd)) return;
    std::string rtf;
    EDITSTREAM out{reinterpret_cast<DWORD_PTR>(&rtf), 0, Collect};
    SendMessageA(editor, EM_STREAMOUT, SF_RTFNOOBJS, reinterpret_cast<LPARAM>(&out));
    if (out.dwError || rtf.empty()) return;
    HWND history = GetDlgItem(hwnd, History);
    BeginLine(history, ui.data->myScreenName, true);
    Reader reader{rtf.data(), rtf.size()};
    EDITSTREAM in{reinterpret_cast<DWORD_PTR>(&reader), 0, Supply};
    if (SendMessageA(history, EM_STREAMIN, SF_RTF | SFF_SELECTION, reinterpret_cast<LPARAM>(&in)) &&
        !in.dwError) {
        SetWindowTextA(editor, "");
    }
    EndLine(history);
    SetFocus(editor);
}

void SmileyMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    const char *faces[] = {":-)", ";-)", ":-D", ":-(", ":-P"};
    for (int i = 0; i < 5; ++i)
        AppendMenuA(menu, MF_STRING, i + 1, faces[i]);
    RECT r{};
    GetWindowRect(GetDlgItem(hwnd, Smile), &r);
    int pick = TrackPopupMenu(menu, TPM_RETURNCMD, r.left, r.bottom, 0, hwnd, nullptr);
    if (pick > 0) Insert(GetDlgItem(hwnd, Input), faces[pick - 1]);
    DestroyMenu(menu);
    SetFocus(GetDlgItem(hwnd, Input));
}

LRESULT CALLBACK ConversationProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    HWND edit = GetDlgItem(hwnd, Input);
    HWND history = GetDlgItem(hwnd, History);
    switch (msg) {
        case WM_CREATE: {
            std::string title = reinterpret_cast<CREATESTRUCTA *>(lp)->lpszName;
            char cls[32]{};
            GetClassNameA(hwnd, cls, sizeof(cls));
            bool room = !std::strcmp(cls, "OpenAimChatRoom");
            DWORD style = ES_MULTILINE | ES_AUTOVSCROLL | WS_TABSTOP;
            history = Control(hwnd, History, "RichEdit20A", "", style | ES_READONLY | WS_VSCROLL, 0, 0, 0,
                              0, WS_EX_CLIENTEDGE);
            if (room) {
                auto list = Control(hwnd, People, "LISTBOX", "",
                                    LBS_NOINTEGRALHEIGHT | LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP, 0, 0,
                                    0, 0, WS_EX_CLIENTEDGE);
                ui.roomMembers = {ui.data->myScreenName};
                for (auto &c : ui.contacts)
                    if (c.online) ui.roomMembers.push_back(c.name);
                FillParticipants(list);
            }
            Action(hwnd, Color, "A");
            Action(hwnd, Highlight, "A");
            Action(hwnd, Smaller, "A-");
            Action(hwnd, Normal, "A");
            Action(hwnd, Larger, "A+");
            Action(hwnd, Bold, "B");
            Action(hwnd, Italic, "I");
            Action(hwnd, Underline, "U");
            Action(hwnd, Link, "link");
            Action(hwnd, Smile, "Smiley");
            edit = Control(hwnd, Input, "RichEdit20A", "", style | ES_WANTRETURN, 0, 0, 0, 0,
                           WS_EX_CLIENTEDGE);
            if (!edit || !history) return -1;
            SendMessageA(edit, EM_EXLIMITTEXT, 0, 4096);
            SendMessageA(history, EM_EXLIMITTEXT, 0, 0x7ffffffe);
            SendMessageA(edit, EM_SETEVENTMASK, 0, ENM_CHANGE);
            Style(edit, 0, false, SCF_DEFAULT);
            Style(history, 0, false, SCF_DEFAULT);
            Action(hwnd, Warn, "&Warn");
            if (room)
                Action(hwnd, Direct, "&IM");
            else
                Action(hwnd, Block, "Bloc&k");
            Action(hwnd, Expressions, "E&xpressions");
            Action(hwnd, Games, "&Games");
            Action(hwnd, Talk, "&Talk");
            Action(hwnd, Send, "&Send");
            for (int id : {Warn, Games, Talk, Send})
                EnableWindow(GetDlgItem(hwnd, id), FALSE);
            if (room || title.rfind("Darkahn :", 0) == 0) {
                for (auto &line : room ? ui.data->chatLines : ui.data->imLines) {
                    auto colon = line.find(": ");
                    if (colon == std::string::npos) continue;
                    BeginLine(history, line.substr(0, colon), line.rfind("Vespera", 0) == 0);
                    Insert(history, line.substr(colon + 2));
                    EndLine(history);
                }
            }
            return 0;
        }
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO *>(lp)->ptMinTrackSize = {398, 268};
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED)
                LayoutConversation(hwnd, LOWORD(lp), HIWORD(lp), GetDlgItem(hwnd, People) != nullptr);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT r{};
            GetClientRect(hwnd, &r);
            RECT tools{5, r.bottom - 150, r.right - 5, r.bottom - 123};
            RECT actions{4, r.bottom - 55, r.right - 4, r.bottom - 2};
            for (int x : {64, 153, 242}) {
                RECT line{x, r.bottom - 148, x + 2, r.bottom - 125};
                DrawEdge(dc, &line, EDGE_ETCHED, BF_LEFT);
            }
            DrawEdge(dc, &tools, EDGE_ETCHED, BF_RECT);
            DrawEdge(dc, &actions, EDGE_ETCHED, BF_RECT);
            for (int x : {94, static_cast<int>(r.right) - 76}) {
                RECT divider{x, r.bottom - 53, x + 2, r.bottom - 4};
                DrawEdge(dc, &divider, EDGE_ETCHED, BF_LEFT);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DRAWITEM:
            Button(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
            return TRUE;
        case WM_CONTEXTMENU: {
            auto list = GetDlgItem(hwnd, People);
            if (!list || reinterpret_cast<HWND>(wp) != list) break;
            POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            if (lp == -1) {
                auto index = SendMessageA(list, LB_GETCURSEL, 0, 0);
                RECT row{};
                if (index == LB_ERR ||
                    SendMessageA(list, LB_GETITEMRECT, index, reinterpret_cast<LPARAM>(&row)) == LB_ERR)
                    return 0;
                pt = {row.left, row.bottom};
                ClientToScreen(list, &pt);
            } else {
                POINT point = pt;
                ScreenToClient(list, &point);
                auto hit = SendMessageA(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(point.x, point.y));
                RECT row{};
                if (HIWORD(hit) ||
                    SendMessageA(list, LB_GETITEMRECT, LOWORD(hit), reinterpret_cast<LPARAM>(&row)) ==
                        LB_ERR ||
                    !PtInRect(&row, point))
                    return 0;
                SendMessageA(list, LB_SETCURSEL, LOWORD(hit), 0);
                RefreshActions(hwnd);
            }
            auto menu = GetSubMenu(GetMenu(hwnd), 2);
            TrackPopupMenu(menu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
            return 0;
        }
        case WM_COMMAND: {
            HWND target = GetFocus() == history ? history : edit;
            switch (LOWORD(wp)) {
                case Input:
                    if (HIWORD(wp) == EN_CHANGE) EnableWindow(GetDlgItem(hwnd, Send), CanSend(hwnd));
                    return 0;
                case ImPreferences:
                case ChatPreferences:
                    ShowPreferences(hwnd, Page::Messages);
                    SetFocus(edit);
                    return 0;
                case Timestamp: {
                    auto prefs = ui.prefs;
                    prefs.timestamps = !prefs.timestamps;
                    ApplyPreferences(prefs);
                    return 0;
                }
                case People:
                    if (HIWORD(wp) == LBN_SELCHANGE) RefreshActions(hwnd);
                    if (HIWORD(wp) != LBN_DBLCLK) return 0;
                    [[fallthrough]];
                case Direct: {
                    auto name = Recipient(hwnd);
                    if (Other(name)) MessageWindow(name);
                    return 0;
                }
                case Info: {
                    auto name = Recipient(hwnd);
                    if (!name.empty()) BuddyInfo(hwnd, name);
                    return 0;
                }
                case Warn:
                    WarnBuddy(hwnd, Recipient(hwnd));
                    SetFocus(edit);
                    return 0;
                case Block:
                    if (!GetDlgItem(hwnd, People)) BlockBuddy(hwnd, Recipient(hwnd));
                    SetFocus(edit);
                    return 0;
                case Send:
                    SendLocal(hwnd);
                    return 0;
                case Clear:
                    SetWindowTextA(history, "");
                    return 0;
                case Im:
                    Display(ui.buddy, Roster);
                    return 0;
                case Chat:
                    MessageWindow("RetroAIM", true);
                    return 0;
                case Close:
                    DestroyWindow(hwnd);
                    return 0;
                case Color:
                case Highlight:
                case Smaller:
                case Normal:
                case Larger:
                case Bold:
                case Italic:
                case Underline:
                    Format(edit, LOWORD(wp));
                    return 0;
                case Smile:
                case Expressions:
                    SmileyMenu(hwnd);
                    return 0;
                case Link: {
                    CHARRANGE sel{};
                    SendMessageA(edit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&sel));
                    if (sel.cpMin == sel.cpMax)
                        Insert(edit, "https://");
                    else {
                        CHARFORMAT2A cf{};
                        cf.cbSize = sizeof(cf);
                        cf.dwMask = CFM_UNDERLINE | CFM_COLOR;
                        cf.dwEffects = CFE_UNDERLINE;
                        cf.crTextColor = RGB(0, 0, 220);
                        ApplyStyle(edit, cf);
                    }
                    SetFocus(edit);
                    return 0;
                }
                case Undo:
                    SendMessageA(edit, WM_UNDO, 0, 0);
                    return 0;
                case Cut:
                    SendMessageA(edit, WM_CUT, 0, 0);
                    return 0;
                case Copy:
                    SendMessageA(target, WM_COPY, 0, 0);
                    return 0;
                case Paste:
                    SendMessageA(edit, WM_PASTE, 0, 0);
                    return 0;
                case SelectAll:
                    SendMessageA(target, EM_SETSEL, 0, -1);
                    return 0;
            }
            break;
        }
        case WM_DESTROY:
            if (ui.room == hwnd) {
                ui.room = nullptr;
                ui.roomMembers.clear();
            } else {
                auto it = std::find_if(ui.ims.begin(), ui.ims.end(),
                                       [&](auto &pair) { return pair.second == hwnd; });
                if (it != ui.ims.end()) ui.ims.erase(it);
            }
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void MessageWindow(const std::string &name, bool chat) {
    HWND &window = chat ? ui.room : ui.ims[name];
    if (!window) {
        int offset = chat ? 0 : static_cast<int>((ui.ims.size() - 1) % 6) * 18;
        auto title =
            chat ? "Chat Room: " + name : name + " : " + ui.data->myScreenName + " - Instant Message";
        window = Window(chat ? "OpenAimChatRoom" : "OpenAimImWindow", title, 264 + offset,
                        chat ? 356 : 20 + offset, 452, chat ? 244 : 278, ConversationMenu(chat));
        if (!window) {
            if (!chat) ui.ims.erase(name);
            return;
        }
        RefreshActions(window);
        if (!chat && State(name).blocked) Notice(window, name + " is blocked for this session.");
    }
    Display(window, Input);
}

void SeedContacts() {
    std::map<unsigned, std::string> groups;
    for (auto &item : ui.data->roster)
        if (item.type == 1) groups[item.groupId] = item.name;
    for (auto &item : ui.data->roster) {
        if (item.type != 0) continue;
        auto group = groups.find(item.groupId);
        ui.contacts.push_back({item.name, group == groups.end() ? "Buddies" : group->second});
    }
    if (ui.contacts.empty())
        ui.contacts = {{"Darkahn", "Buddies"},
                       {"Lilitari", "Buddies", true, true},
                       {"Wren", "Family"},
                       {"12345678", "Co-Workers"}};
    ui.contacts.push_back({"Muse", "Buddies", false});
    ui.contacts.push_back({"Red", "Family", false});
    for (auto &c : ui.contacts)
        if (std::find(ui.groups.begin(), ui.groups.end(), c.group) == ui.groups.end())
            ui.groups.push_back(c.group);
}

bool Key(MSG &msg) {
    HWND window = GetAncestor(msg.hwnd, GA_ROOT);
    if (!window) return false;
    if (window == ui.signOn && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN &&
        !SendDlgItemMessageA(window, ScreenName, CB_GETDROPPEDSTATE, 0, 0)) {
        int id = GetDlgCtrlID(msg.hwnd);
        SendMessageA(window, WM_COMMAND, id >= Help && id <= Forgot ? id : SignOn, 0);
        return true;
    }
    if (window == ui.buddy) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_F3) {
            SendMessageA(window, WM_COMMAND, EditPreferences, 0);
            return true;
        }
        // English menu 103 identifies these shortcuts for the buddy window.
        if (msg.message == WM_SYSKEYDOWN && (msg.lParam & (1L << 29)) &&
            !(GetKeyState(VK_CONTROL) & 0x8000)) {
            int command = msg.wParam == 'S' ? Setup : msg.wParam == 'O' ? Info : msg.wParam == 'I' ? Im : 0;
            if (command) {
                SendMessageA(window, WM_COMMAND, command, 0);
                return true;
            }
        }
        HWND tree = GetDlgItem(window, Roster);
        if (msg.hwnd == tree && msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            if (Selected() >= 0)
                BuddyAction(window, Im);
            else
                TreeView_Expand(tree, TreeView_GetSelection(tree), TVE_TOGGLE);
            return true;
        }
    }
    if (GetDlgItem(window, Input) == msg.hwnd && msg.message == WM_KEYDOWN) {
        const bool im = window != ui.room;
        const bool ctrl = GetKeyState(VK_CONTROL) & 0x8000;
        const bool shift = GetKeyState(VK_SHIFT) & 0x8000;
        if (msg.wParam == VK_RETURN && !shift && (ctrl || !im || !ui.prefs.multiline)) {
            SendLocal(window);
            return true;
        }
        if (msg.wParam == VK_TAB) {
            if (im && ui.prefs.tab && !ctrl && !shift)
                Insert(msg.hwnd, "\t");
            else
                SetFocus(GetNextDlgTabItem(window, msg.hwnd, shift));
            return true;
        }
    }
    if (GetDlgItem(window, Input)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_F2) {
            SendMessageA(window, WM_COMMAND, Timestamp, 0);
            return true;
        }
        if (msg.message == WM_SYSKEYDOWN && (msg.lParam & (1L << 29)) &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && msg.wParam == 'O') {
            SendMessageA(window, WM_COMMAND, Info, 0);
            return true;
        }
        if (msg.hwnd == GetDlgItem(window, People) && msg.message == WM_KEYDOWN &&
            msg.wParam == VK_RETURN) {
            SendMessageA(window, WM_COMMAND, Direct, 0);
            return true;
        }
    }
    if (window == ui.buddy || window == ui.signOn || GetDlgItem(window, Input))
        return IsDialogMessageA(window, &msg) != FALSE;
    return false;
}
} // namespace

int RunDesktop(Desktop &data, int show) {
    ui.data = &data;
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_TREEVIEW_CLASSES | ICC_TAB_CLASSES};
    InitCommonControlsEx(&icc);
    HMODULE rich = LoadLibraryA("riched20.dll");
    if (!rich) {
        MessageBoxA(nullptr, "Rich Edit 2.0 is required.", "OpenAIM", MB_ICONERROR);
        return 1;
    }
    ui.font = Font(12);
    ui.awayFont = Font(12, false, true);
    ui.groupFont = Font(13, true);
    if (data.chooseArtwork) {
        auto path = ChooseArtwork();
        if (!path.empty()) data.artPath = path;
    }
    if (data.artPath) LoadLocalArt(data.artPath->c_str());
    HICON icon = LocalIcon() ? LocalIcon() : AppIcon();
    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.hIcon = wc.hIconSm = icon;
    auto reg = [&](const char *name, WNDPROC fn) {
        wc.lpszClassName = name;
        wc.lpfnWndProc = fn;
        RegisterClassExA(&wc);
    };
    reg("OpenAimBuddyList", BuddyProc);
    reg("OpenAimSignOn", SignOnProc);
    reg("OpenAimImWindow", ConversationProc);
    reg("OpenAimChatRoom", ConversationProc);
    SeedContacts();
    ui.buddy =
        Window("OpenAimBuddyList", data.myScreenName + "'s Buddy List", 22, 20, 222, 580, BuddyMenu());
    if (ui.buddy) {
        if (data.openSignOn) {
            ShowSignOn();
            if (!ui.signOn) ShowContacts();
        } else {
            ShowWindow(ui.buddy, show);
            SetFocus(GetDlgItem(ui.buddy, Roster));
            if (data.openIm) MessageWindow("Darkahn");
            if (data.openChat) MessageWindow("RetroAIM", true);
        }
        MSG msg{};
        while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
            if (Key(msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
    if (!LocalIcon()) DestroyIcon(icon);
    FreeLocalArt();
    DeleteObject(ui.font);
    if (ui.rosterFont) DeleteObject(ui.rosterFont);
    DeleteObject(ui.awayFont);
    DeleteObject(ui.groupFont);
    FreeLibrary(rich);
    return ui.buddy ? 0 : 1;
}
