// AIM 5.9 windows. With a server set they show a live session, otherwise an offline preview.
// See docs/SCREENSHOTS.md.
#define NOMINMAX
#include "art.h"
#include "desktop.h"
#include "buddy_files.h"
#include "connection.h"
#include "live_client.h"
#include "preferences.h"
#include "rich_text.h"
#include "session_dialogs.h"
#include "art_setup.h"
#include <commctrl.h>
#include <richedit.h>
#include <algorithm>
#include <cstring>
#include <ctime>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include <sstream>
#include <utility>

namespace {
using namespace classic;
namespace oscar = openaim::oscar;
using Kind = oscar::LiveEvent::Kind;

constexpr UINT kLiveEvent = WM_APP + 1;
constexpr DWORD kIdleAfter = 10 * 60; // Seconds without input. The original's default.
constexpr UINT kTypingPause = 5000;   // Milliseconds without a key before "is typing" ends

// A session and the events it has reported. The worker thread adds an event and wakes the Buddy List
// window, which handles it on the window thread.
struct Session {
    std::mutex lock;
    std::deque<oscar::LiveEvent> events;
    oscar::LiveClient client; // Last, so that its thread ends before the queue goes away.
};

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
    HICON icon = nullptr;
    bool away = false;

    // The rest belongs to a server session. The preview never uses it.
    std::unique_ptr<Session> session;
    std::vector<std::unique_ptr<Session>> retired; // Signed off, still closing their connections
    bool live = false;                             // The windows show a server's list and messages
    bool signedOn = false;
    int step = 0; // Sign-on progress, 1 to 3
    bool idle = false, roomOpen = false, roomFilled = false;
    unsigned privacyEdits = 0;
    HWND awayWindow = nullptr, warnedFrom = nullptr;
    std::string joining;
    std::pair<std::string, std::string> reveal; // Group and buddy to select once the server has them
    std::pair<std::string, std::string> hidden, standIn; // The user's selection and the row shown for it
    std::map<HWND, int> typing;                 // What each IM window last told the other person
    std::vector<std::string> localGroups;       // The preview's own list while a server's is shown
    std::vector<Contact> localContacts;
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
void BeginSession(const std::string &name, const char *password);
void EndSession();
void CloseConversations();
void OpenChat(HWND owner);
void ChangeAway(HWND owner);
void DrainEvents();
void CheckIdle();
void ReapSessions();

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

// Where typing should start: the first empty field.
int FirstField(HWND signOn) {
    const bool named = GetWindowTextLengthA(GetDlgItem(signOn, ScreenName)) > 0;
    return named && CurrentConnection().live() ? Password : ScreenName;
}

// After a lost connection the open conversations stay, so nothing already said is lost.
void ShowSignOn(bool lost = false) {
    if (!ui.signOn)
        ui.signOn = Window("OpenAimSignOn", "Sign On - OpenAIM", 22, 20, 222, 404, nullptr,
                           WS_OVERLAPPED | WS_SYSMENU | WS_CAPTION | WS_MINIMIZEBOX);
    if (!ui.signOn) return;
    if (!lost) {
        CloseConversations();
        ui.warnings.clear();
        ApplyPreferences(Preferences{});
        Populate(ui.buddy);
    }
    ShowWindow(ui.buddy, SW_HIDE);
    Display(ui.signOn, FirstField(ui.signOn));
}

// Match the controls to the server setting and to a sign-on in progress.
void RefreshSignOn(HWND hwnd) {
    const bool live = CurrentConnection().live(), busy = ui.step != 0;
    auto password = GetDlgItem(hwnd, Password);
    if ((IsWindowEnabled(password) != FALSE) != live) {
        SendMessageA(password, EM_SETPASSWORDCHAR, live ? '*' : 0, 0);
        SetWindowTextA(password, live ? "" : "Offline preview");
        EnableWindow(password, live);
        // The sample name is no use on a server. Offer the last name that signed on.
        auto name = Name(GetDlgItem(hwnd, ScreenName));
        if (live && (name.empty() || name == ui.data->myScreenName))
            SetDlgItemTextA(hwnd, ScreenName, RememberedName().c_str());
        if (!live && name.empty()) SetDlgItemTextA(hwnd, ScreenName, ui.data->myScreenName.c_str());
    }
    for (int id : {ScreenName, GetName, Password, Forgot, SavePass, AutoLogin, Help, Setup, SignOn})
        ShowWindow(GetDlgItem(hwnd, id), busy ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDCANCEL), busy ? SW_SHOW : SW_HIDE);
    if (GetForegroundWindow() == hwnd) SetFocus(GetDlgItem(hwnd, busy ? IDCANCEL : FirstField(hwnd)));
    InvalidateRect(hwnd, nullptr, TRUE);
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
            Control(hwnd, Password, "EDIT", "Offline preview", ES_AUTOHSCROLL | WS_TABSTOP | WS_DISABLED, 15, 256,
                    198, 21, WS_EX_CLIENTEDGE);
            SendDlgItemMessageA(hwnd, Password, EM_LIMITTEXT, 64, 0);
            Action(hwnd, Forgot, "Forgot Password?", 14, 278, 99, 17);
            Control(hwnd, SavePass, "BUTTON", "Save password", BS_AUTOCHECKBOX | WS_DISABLED, 15, 301, 107,
                    19);
            Control(hwnd, AutoLogin, "BUTTON", "Auto-login", BS_AUTOCHECKBOX | WS_DISABLED, 138, 301, 81,
                    19);
            Action(hwnd, Help, "&Help", 3, 327, 38, 43);
            Action(hwnd, Setup, "Se&tup", 45, 327, 42, 43);
            Action(hwnd, SignOn, "&Sign On", 150, 327, 60, 43);
            Control(hwnd, IDCANCEL, "BUTTON", "Cancel", BS_PUSHBUTTON | WS_TABSTOP, 74, 335, 75, 23);
            RefreshSignOn(hwnd);
            return 0;
        }
        case WM_DRAWITEM:
            Button(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
            return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            auto dc = BeginPaint(hwnd, &paint);
            if (ui.step) SignOnProgress(dc, ui.step);
            else SignOnLabels(dc);
            EndPaint(hwnd, &paint);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case GetName:
                    if (CurrentConnection().live())
                        MessageBoxA(hwnd, "Ask whoever runs your server for a screen name. OpenAIM can't create one.",
                                    "Get a Screen Name", MB_ICONINFORMATION);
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
                                CurrentConnection().live()
                                    ? ("Enter the screen name and password you use on " +
                                       CurrentConnection().server.host +
                                       ".\n\nWhoever runs that server can reset a forgotten password. "
                                       "OpenAIM never saves it.")
                                          .c_str()
                                    : "Enter a screen name or ICQ number to preview your Buddy List.\n"
                                      "This local session has no account or password. Messages stay here.\n\n"
                                      "To use an AIM server, choose Setup, then Connection.",
                                "OpenAIM Help", MB_ICONINFORMATION);
                    return 0;
                case Setup: {
                    const auto before = CurrentConnection().text();
                    ShowPreferences(hwnd, Page::SignOn);
                    // Conversations left from another server can't continue on this one.
                    if (before != CurrentConnection().text()) CloseConversations();
                    RefreshSignOn(hwnd);
                    return 0;
                }
                case SignOn:
                case IDOK: {
                    if (ui.step) return 0;
                    auto name = Name(GetDlgItem(hwnd, ScreenName));
                    if (name.empty()) {
                        SetFocus(GetDlgItem(hwnd, ScreenName));
                        MessageBeep(MB_ICONEXCLAMATION);
                        return 0;
                    }
                    if (CurrentConnection().live()) {
                        char password[66]{};
                        GetDlgItemTextA(hwnd, Password, password, sizeof(password));
                        if (*password) {
                            BeginSession(name, password);
                            RefreshSignOn(hwnd);
                        } else {
                            SetFocus(GetDlgItem(hwnd, Password));
                            MessageBeep(MB_ICONEXCLAMATION);
                        }
                        SecureZeroMemory(password, sizeof(password));
                        return 0;
                    }
                    if (ui.live) {
                        CloseConversations();
                        ui.live = false;
                        ui.groups = std::move(ui.localGroups);
                        ui.contacts = std::move(ui.localContacts);
                        Populate(ui.buddy);
                    }
                    ui.data->myScreenName = name;
                    ShowContacts();
                    return 0;
                }
                case IDCANCEL:
                    if (ui.step) {
                        EndSession();
                        RefreshSignOn(hwnd);
                    } else {
                        SendMessageA(hwnd, WM_CLOSE, 0, 0);
                    }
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

size_t GroupIndex(HWND tree, HTREEITEM item) {
    if (auto parent = TreeView_GetParent(tree, item)) item = parent;
    size_t index = 0;
    for (auto row = TreeView_GetRoot(tree); row && row != item; row = TreeView_GetNextSibling(tree, row))
        ++index;
    return index;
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
    EnableWindow(GetDlgItem(hwnd, Mobile), !ui.live); // No server carries text messages
    for (int id : {Im, Chat, Info, Away, Setup})
        ShowWindow(GetDlgItem(hwnd, id), editing ? SW_HIDE : SW_SHOW);
    for (int id : {Add, Mobile, AddGroup, Remove, ReturnToList})
        ShowWindow(GetDlgItem(hwnd, id), editing ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(hwnd, Status), editing ? SW_HIDE : SW_SHOW);
    SetDlgItemTextA(hwnd, Status, ui.away ? "Away" : "Available");
}

// What the tree shows, by name, so that a change from the server does not move the user's place in it.
struct TreePlace {
    using Row = std::pair<std::string, std::string>; // Group, then buddy or nothing
    std::map<std::string, bool> open;
    Row selected, top;
};

std::string GroupAt(size_t index) { return index < ui.groups.size() ? ui.groups[index] : "Offline"; }

TreePlace NotePlace(HWND tree) {
    TreePlace place;
    auto describe = [&](HTREEITEM item) -> TreePlace::Row {
        if (!item) return {};
        int i = Index(tree, item);
        return {GroupAt(GroupIndex(tree, item)),
                i >= 0 && i < static_cast<int>(ui.contacts.size()) ? ui.contacts[i].name : ""};
    };
    size_t index = 0;
    for (auto row = TreeView_GetRoot(tree); row; row = TreeView_GetNextSibling(tree, row), ++index)
        if (TreeView_GetChild(tree, row))
            place.open[GroupAt(index)] = (TreeView_GetItemState(tree, row, TVIS_EXPANDED) & TVIS_EXPANDED) != 0;
    place.selected = describe(TreeView_GetSelection(tree));
    place.top = describe(TreeView_GetFirstVisible(tree));
    return place;
}

// The buddy may have moved between a group and Offline. Prefer the same group, then any row.
HTREEITEM FindRow(HWND tree, const TreePlace::Row &wanted) {
    HTREEITEM group = nullptr, elsewhere = nullptr;
    size_t index = 0;
    for (auto row = TreeView_GetRoot(tree); row; row = TreeView_GetNextSibling(tree, row), ++index) {
        const bool here = GroupAt(index) == wanted.first;
        if (here) group = row;
        if (wanted.second.empty()) continue;
        for (auto child = TreeView_GetChild(tree, row); child; child = TreeView_GetNextSibling(tree, child)) {
            int i = Index(tree, child);
            if (i < 0 || PeerKey(ui.contacts[i].name) != PeerKey(wanted.second)) continue;
            if (here) return child;
            elsewhere = child;
        }
    }
    return elsewhere ? elsewhere : group;
}

void ReturnToPlace(HWND tree, const TreePlace &place) {
    size_t index = 0;
    for (auto row = TreeView_GetRoot(tree); row; row = TreeView_GetNextSibling(tree, row), ++index) {
        auto known = place.open.find(GroupAt(index));
        if (known != place.open.end()) TreeView_Expand(tree, row, known->second ? TVE_EXPAND : TVE_COLLAPSE);
    }
    auto selected = FindRow(tree, place.selected);
    // Selecting a row inside a closed group would open it.
    if (auto parent = selected ? TreeView_GetParent(tree, selected) : nullptr;
        parent && !(TreeView_GetItemState(tree, parent, TVIS_EXPANDED) & TVIS_EXPANDED))
        selected = parent;
    if (selected) TreeView_SelectItem(tree, selected);
    if (auto top = FindRow(tree, place.top)) TreeView_SelectSetFirstVisible(tree, top);
}

// Stage an entire dialog transaction, including any nested New Group dialogs.
// Cancelling the outer dialog must leave the visible list untouched.
struct RosterEdit {
    std::vector<std::string> groups;
    size_t group = 0;
    std::vector<Contact> additions;
    std::string suggested;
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
            SetDlgItemTextA(hwnd, 498, edit.suggested.c_str());
            if (ui.live) SetDlgItemTextA(hwnd, 721, "Enter one name per line. The server keeps your list.");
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

// Send a loaded file to the server as the differences from the list it has now.
void SendList(const std::vector<std::string> &groups, const std::vector<Contact> &contacts) {
    if (!ui.signedOn) return;
    auto &client = ui.session->client;
    auto listed = [](const std::vector<Contact> &list, const Contact &wanted) {
        return std::any_of(list.begin(), list.end(), [&](const Contact &c) {
            return c.group == wanted.group && PeerKey(c.name) == PeerKey(wanted.name);
        });
    };
    auto has = [](const std::vector<std::string> &list, const std::string &name) {
        return std::find(list.begin(), list.end(), name) != list.end();
    };
    for (const auto &group : ui.groups) {
        if (!has(groups, group)) {
            client.remove_group(ToUtf8(group));
            continue;
        }
        for (const auto &c : ui.contacts)
            if (c.group == group && !listed(contacts, c)) client.remove_buddy(ToUtf8(c.name), ToUtf8(group));
    }
    for (const auto &group : groups) {
        std::vector<std::string> names;
        for (const auto &c : contacts)
            if (c.group == group && !listed(ui.contacts, c)) names.push_back(ToUtf8(c.name));
        if (!names.empty()) client.add_buddies(ToUtf8(group), names);
        else if (!has(ui.groups, group)) client.add_group(ToUtf8(group));
    }
}

void EditRoster(HWND hwnd, int command, const std::string &suggested = {}) {
    HWND tree = GetDlgItem(ui.buddy, Roster);
    RosterEdit edit{ui.groups, GroupIndex(tree, TreeView_GetSelection(tree)), {}, suggested};
    const size_t known = edit.groups.size();
    if (edit.groups.empty() && command == Add) edit.groups.push_back("Buddies"); // A new account has no groups
    if (edit.group >= edit.groups.size()) edit.group = 0;
    int dialog = command == Add ? 109 : command == Mobile ? 341 : 249;
    if (DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(dialog), hwnd, RosterDialog,
                        reinterpret_cast<LPARAM>(&edit)) != IDOK)
        return;
    if (ui.live) {
        // The server keeps the list. Its answer updates the window.
        if (!ui.signedOn) return;
        std::vector<std::string> names;
        for (const auto &c : edit.additions) names.push_back(ToUtf8(c.name));
        for (size_t i = known; i < edit.groups.size(); ++i)
            if (i != edit.group || names.empty()) ui.session->client.add_group(ToUtf8(edit.groups[i]));
        if (!names.empty()) ui.session->client.add_buddies(ToUtf8(edit.groups[edit.group]), names);
        ui.reveal = {edit.groups[edit.group], edit.additions.empty() ? "" : edit.additions.back().name};
        if (hwnd == ui.buddy) SetFocus(tree);
        return;
    }
    ui.groups = std::move(edit.groups);
    ui.contacts.insert(ui.contacts.end(), edit.additions.begin(), edit.additions.end());
    Populate(ui.buddy);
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
    if (hwnd == ui.buddy) SetFocus(tree);
}

// A quiet window opens or flashes without taking the keyboard away from what you are doing.
HWND MessageWindow(const std::string &name, bool chat = false, bool quiet = false);

void BuddyInfo(const std::string &name) {
    if (ui.live) {
        if (ui.signedOn) ui.session->client.request_details(ToUtf8(name)); // The answer opens the window
        return;
    }
    auto state = State(name);
    oscar::TextStyle label;
    label.bold = true;
    std::vector<oscar::TextRun> text{{ToUtf8(name) + "\n", label}};
    auto contact = std::find_if(ui.contacts.begin(), ui.contacts.end(),
                                [&](auto &c) { return SameName(c.name, name); });
    if (contact != ui.contacts.end()) {
        text.push_back({ToUtf8(contact->group) + "\n" +
                        (!contact->online ? "Offline"
                         : contact->away  ? "Away"
                                          : "Online") +
                        "\n"});
        if (!contact->mobile.empty()) text.push_back({ToUtf8(contact->mobile) + " (local only)\n"});
    }
    text.push_back({"Warning Level: " + std::to_string(state.warning) + "%"});
    if (state.blocked) text.push_back({"\nBlocked for this session"});
    ShowUserInfo(name, text, ui.icon);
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
            // The Online tab shows offline buddies elsewhere, so ask the list itself.
            const auto name = GroupAt(group);
            const bool used = std::any_of(ui.contacts.begin(), ui.contacts.end(),
                                          [&](auto &c) { return c.group == name; });
            if (child || used || group >= ui.groups.size() || (!ui.live && group < 3)) {
                MessageBoxA(hwnd, "Select a buddy or an empty group you created.", "List Setup",
                            MB_ICONINFORMATION);
            } else if (MessageBoxA(hwnd, ("Delete the group " + name + "?").c_str(), "List Setup",
                                   MB_YESNO | MB_DEFBUTTON2) == IDYES) {
                if (ui.live) {
                    if (ui.signedOn) ui.session->client.remove_group(ToUtf8(name));
                    return;
                }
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
    const auto c = ui.contacts[i]; // A copy, because the list can change while a question is open.
    if (command == Info) {
        BuddyInfo(c.name);
    } else if (command == Remove) {
        const auto question = "Remove " + c.name + (ui.live ? " from your Buddy List?" : " from the local list?");
        if (MessageBoxA(hwnd, question.c_str(), "List Setup", MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
        if (ui.live) {
            if (ui.signedOn) ui.session->client.remove_buddy(ToUtf8(c.name), ToUtf8(c.group));
            return;
        }
        ui.contacts.erase(ui.contacts.begin() + i);
        Populate(hwnd);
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

// The list gives each name the room that it needs in the list's own font. Group names stand in a larger one,
// and Windows cuts off the end. Such a name is drawn once more in full.
void FinishGroupName(HDC dc, HWND tree, HTREEITEM item, RECT row) {
    char name[128]{};
    TVITEMA text{};
    text.hItem = item;
    text.mask = TVIF_TEXT;
    text.pszText = name;
    text.cchTextMax = sizeof(name);
    const int saved = SaveDC(dc);
    SelectObject(dc, ui.groupFont);
    SIZE size{};
    if (TreeView_GetItem(tree, &text) && GetTextExtentPoint32A(dc, name, lstrlenA(name), &size) &&
        row.left + size.cx + 4 > row.right) {
        const bool selected = item == TreeView_GetSelection(tree);
        row.right = row.left + size.cx + 4;
        SetTextColor(dc, selected ? RGB(0, 0, 0) : GetSysColor(COLOR_WINDOWTEXT));
        SetBkColor(dc, selected ? RGB(255, 248, 123) : GetSysColor(COLOR_WINDOW));
        ExtTextOutA(dc, row.left + 2, (row.top + row.bottom - size.cy) / 2, ETO_OPAQUE | ETO_CLIPPED, &row, name,
                    static_cast<UINT>(lstrlenA(name)), nullptr);
        if (selected && GetFocus() == tree) DrawFocusRect(dc, &row);
    }
    RestoreDC(dc, saved);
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
                if (i >= static_cast<int>(ui.contacts.size())) return CDRF_DODEFAULT;
                const auto &c = ui.contacts[i];
                if (item != TreeView_GetSelection(tree) && (!c.online || c.away || c.idle)) {
                    draw->clrText = RGB(124, 124, 124);
                    if (c.online && !c.away) return CDRF_DODEFAULT; // Idle buddies are dimmed only
                    SelectObject(draw->nmcd.hdc, ui.awayFont);
                    return CDRF_NEWFONT;
                }
            } else if (draw->nmcd.dwDrawStage == CDDS_ITEMPOSTPAINT) {
                auto item = reinterpret_cast<HTREEITEM>(draw->nmcd.dwItemSpec);
                RECT row{};
                if (!TreeView_GetItemRect(tree, item, &row, TRUE)) break;
                FinishGroupName(draw->nmcd.hdc, tree, item, row);
                if (TreeView_GetChild(tree, item)) {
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
        case kLiveEvent:
            DrainEvents();
            return 0;
        case WM_TIMER:
            DrainEvents(); // In case the queue was too full for a wake-up
            CheckIdle();
            ReapSessions();
            return 0;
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
                    OpenChat(hwnd);
                    return 0;
                case EditPreferences:
                    ShowPreferences(hwnd, Page::Privacy);
                    return 0;
                case SaveList:
                case LoadList: {
                    const bool saving = LOWORD(wp) == SaveList;
                    // Work on copies. A live list can change while the dialog is open.
                    auto groups = ui.groups;
                    auto contacts = ui.contacts;
                    if (BuddyFileDialog(hwnd, saving, groups, contacts) && !saving) {
                        if (ui.live) {
                            SendList(groups, contacts);
                        } else {
                            ui.groups = std::move(groups);
                            ui.contacts = std::move(contacts);
                            Populate(hwnd);
                        }
                    }
                    SetFocus(GetDlgItem(hwnd, Roster));
                    return 0;
                }
                case SignOff:
                    EndSession();
                    ShowSignOn();
                    return 0;
                case Quit:
                    DestroyWindow(hwnd);
                    return 0;
                case Away:
                    ChangeAway(hwnd);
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
                    std::string text = "OpenAIM 5.9.3861\n";
                    text += ui.live ? "Signed on through " + CurrentConnection().server.host +
                                          ". Messages are not encrypted.\n\n"
                                    : "Local preview. Messages stay on this computer.\n\n";
                    text += std::string(ArtStatus()) + "\n";
                    text += ui.data->idleStatus + "\n" + ui.data->protoStatus;
                    MessageBoxA(hwnd, text.c_str(), "About OpenAIM", MB_ICONINFORMATION);
                    return 0;
                }
            }
            break;
        case WM_DESTROY:
            EndSession();
            CloseConversations();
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
    AppendMenuA(people, MF_STRING, AddPerson, room ? "&Add To Buddy List..." : "&Add to Buddy List...\tAlt+A");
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
    const int note = GetDlgItem(hwnd, TypingNote) ? 15 : 0;
    Move(hwnd, History, 5, 5, w - 10 - (room ? 112 : 0), middle - 10 - note);
    if (note) Move(hwnd, TypingNote, 7, middle - 4 - note, w - 14, note);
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

void ApplyStyle(HWND edit, CHARFORMAT2W &cf) {
    SendMessageW(edit, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
}

void Style(HWND edit, COLORREF color, bool bold) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_COLOR | CFM_BACKCOLOR | CFM_SIZE | CFM_FACE;
    cf.dwEffects = CFE_AUTOBACKCOLOR | (bold ? CFE_BOLD : 0);
    cf.yHeight = kPlainHeight;
    cf.crTextColor = color;
    lstrcpyW(cf.szFaceName, L"Times New Roman");
    ApplyStyle(edit, cf);
}

void Format(HWND edit, int id) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    SendMessageW(edit, EM_GETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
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
        cf.yHeight = id == Normal ? kPlainHeight : NextHeight(cf.yHeight, id == Larger);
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
    GoToEnd(history);
    Style(history, mine ? RGB(212, 0, 0) : RGB(0, 0, 225), true);
    auto speaker = from;
    if (ui.prefs.timestamps && (ui.live || from == ui.data->myScreenName)) {
        char time[40]{};
        if (GetTimeFormatA(LOCALE_USER_DEFAULT, 0, nullptr, "h:mm:ss tt", time, sizeof(time)))
            speaker += std::string(" (") + time + ")";
    }
    Insert(history, speaker + ": ");
    Style(history, 0, false);
}

void EndLine(HWND history) {
    GoToEnd(history);
    CHARRANGE end{};
    SendMessageA(history, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&end));
    const auto line = SendMessageA(history, EM_EXLINEFROMCHAR, 0, end.cpMax);
    if (SendMessageA(history, EM_LINEINDEX, line, 0) < end.cpMax) Insert(history, "\r");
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
    if (ui.live && !ui.signedOn) return false;
    auto state = State(name);
    // The English client excludes numerical ICQ identifiers (strings 2063/2064).
    return Other(name) && !state.blocked && state.warning < 100 &&
           name.find_first_not_of("0123456789 ") != std::string::npos;
}

bool CanSend(HWND hwnd) {
    if (!GetWindowTextLengthA(GetDlgItem(hwnd, Input)) || (ui.live && !ui.signedOn)) return false;
    if (GetDlgItem(hwnd, People)) return !ui.live || ui.roomOpen;
    return !State(Recipient(hwnd)).blocked;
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
    toggle(AddPerson, Other(name) && !ui.members.count(PeerKey(name)) && (!ui.live || ui.signedOn));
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
    KeepPlace keep(history);
    GoToEnd(history);
    Style(history, RGB(91, 91, 91), false);
    Insert(history, message + "\r");
    EndLine(history);
}

void AddLine(HWND hwnd, const std::string &from, bool mine, const std::string &html) {
    auto history = GetDlgItem(hwnd, History);
    KeepPlace keep(history);
    BeginLine(history, from, mine);
    AppendRuns(history, oscar::parse_aim_html(html));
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
            Notice(im.second, im.first + (!block    ? " is unblocked."
                                          : ui.live ? " is blocked."
                                                    : " is blocked for this session."));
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

// Apply a change the user made and hand the privacy part to the server, which enforces it.
void ChangePreferences(const Preferences &prefs) {
    const auto before = ui.prefs;
    ApplyPreferences(prefs);
    if (!ui.signedOn) return;
    CheckIdle();
    if (before.rule == prefs.rule && before.allowed == prefs.allowed && before.blocked == prefs.blocked) return;
    auto names = [](const Names &list) {
        std::vector<std::string> out;
        for (const auto &entry : list) out.push_back(ToUtf8(entry.second));
        return out;
    };
    ++ui.privacyEdits;
    ui.session->client.set_privacy(prefs.rule == ContactRule::Nobody    ? oscar::PrivacyMode::DenyAll
                                   : prefs.rule == ContactRule::Allow   ? oscar::PrivacyMode::PermitListed
                                   : prefs.rule == ContactRule::Block   ? oscar::PrivacyMode::DenyListed
                                   : prefs.rule == ContactRule::Buddies ? oscar::PrivacyMode::PermitBuddies
                                                                        : oscar::PrivacyMode::PermitAll,
                                   names(prefs.allowed), names(prefs.blocked));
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
    EditOptions(owner, start, owner == ui.signOn ? "" : ui.data->myScreenName, ui.signedOn, ui.prefs,
                ChangePreferences);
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
    if (ui.live)
        prompt += block ? "They will see you as offline, and neither of you can send the other messages."
                        : "They will be able to see when you are online and send you messages.";
    else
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
    ChangePreferences(prefs);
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
    if (ui.live) {
        // The server decides the new level and may refuse. It accepts a warning only after a message.
        SetDlgItemTextA(hwnd, 384,
                        ("Warn " + warning.name + "? A higher warning level limits how often someone can send "
                         "messages. " + (warning.anonymous ? "They will be told that someone warned them."
                                                           : "They will be told that you warned them."))
                            .c_str());
        return TRUE;
    }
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
    if (ui.live) {
        if (!ui.signedOn) return;
        ui.warnedFrom = owner;
        ui.session->client.warn(ToUtf8(name), warning.anonymous);
        return;
    }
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
    if (ui.live) {
        const auto html = oscar::to_aim_html(ReadRuns(editor));
        if (!oscar::fits_in_message(html)) {
            Notice(hwnd, "This message is too long to send. Shorten it or remove some formatting.");
            return;
        }
        if (GetDlgItem(hwnd, People)) ui.session->client.send_room(html);
        else ui.session->client.send_im(ToUtf8(Recipient(hwnd)), html);
    }
    std::string rtf;
    EDITSTREAM out{reinterpret_cast<DWORD_PTR>(&rtf), 0, Collect};
    SendMessageA(editor, EM_STREAMOUT, SF_RTFNOOBJS, reinterpret_cast<LPARAM>(&out));
    if (out.dwError || rtf.empty()) return;
    HWND history = GetDlgItem(hwnd, History);
    KeepPlace keep(history);
    BeginLine(history, ui.data->myScreenName, true);
    Reader reader{rtf.data(), rtf.size()};
    EDITSTREAM in{reinterpret_cast<DWORD_PTR>(&reader), 0, Supply};
    if (SendMessageA(history, EM_STREAMIN, SF_RTF | SFF_SELECTION, reinterpret_cast<LPARAM>(&in)) &&
        !in.dwError) {
        // The next message starts with the same formatting, as in the original.
        CHARFORMAT2W cf{};
        cf.cbSize = sizeof(cf);
        GoToEnd(editor);
        SendMessageW(editor, EM_GETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
        SetWindowTextA(editor, "");
        ApplyStyle(editor, cf);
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

// Levels as in LiveClient::send_typing. Only changes are sent.
void TellTyping(HWND hwnd, int level) {
    if (!ui.signedOn || GetDlgItem(hwnd, People)) return;
    if (level && !ui.prefs.showTyping) return;
    auto name = Recipient(hwnd);
    auto &last = ui.typing[hwnd];
    if (last == level || State(name).blocked) return;
    last = level;
    ui.session->client.send_typing(ToUtf8(name), level);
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
            history = Control(hwnd, History, "RichEdit20W", "", style | ES_READONLY | WS_VSCROLL, 0, 0, 0,
                              0, WS_EX_CLIENTEDGE);
            if (room) {
                auto list = Control(hwnd, People, "LISTBOX", "",
                                    LBS_NOINTEGRALHEIGHT | LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP, 0, 0,
                                    0, 0, WS_EX_CLIENTEDGE);
                ui.roomMembers.clear(); // The server says who is in a live room
                if (!ui.live) {
                    ui.roomMembers = {ui.data->myScreenName};
                    for (auto &c : ui.contacts)
                        if (c.online) ui.roomMembers.push_back(c.name);
                }
                FillParticipants(list);
            } else if (ui.live) {
                Control(hwnd, TypingNote, "STATIC", "", SS_LEFTNOWORDWRAP | SS_NOPREFIX);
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
            edit = Control(hwnd, Input, "RichEdit20W", "", style | ES_WANTRETURN, 0, 0, 0, 0,
                           WS_EX_CLIENTEDGE);
            if (!edit || !history) return -1;
            SendMessageA(edit, EM_EXLIMITTEXT, 0, 4096);
            SendMessageA(history, EM_EXLIMITTEXT, 0, 0x7ffffffe);
            SendMessageA(edit, EM_SETEVENTMASK, 0, ENM_CHANGE);
            MakePlain(edit);
            MakePlain(history);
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
            if (!ui.live && (room || title.rfind("Darkahn :", 0) == 0)) {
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
                    if (HIWORD(wp) == EN_CHANGE) {
                        EnableWindow(GetDlgItem(hwnd, Send), CanSend(hwnd));
                        const bool any = GetWindowTextLengthA(edit) > 0;
                        TellTyping(hwnd, any ? 2 : 0);
                        if (any) SetTimer(hwnd, 1, kTypingPause, nullptr);
                        else KillTimer(hwnd, 1);
                    }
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
                    if (!name.empty()) BuddyInfo(name);
                    return 0;
                }
                case AddPerson: {
                    auto name = Recipient(hwnd);
                    if (Other(name) && !ui.members.count(PeerKey(name))) EditRoster(hwnd, Add, name);
                    for (const auto &im : ui.ims) RefreshActions(im.second);
                    if (ui.room) RefreshActions(ui.room);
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
                    if (!ui.live || ui.signedOn) Display(ui.buddy, Roster);
                    return 0;
                case Chat:
                    OpenChat(hwnd);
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
                        CHARFORMAT2W cf{};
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
        case WM_TIMER:
            KillTimer(hwnd, 1);
            TellTyping(hwnd, 1);
            return 0;
        case WM_DESTROY:
            TellTyping(hwnd, 0);
            ui.typing.erase(hwnd);
            if (ui.room == hwnd) {
                if (ui.signedOn && ui.roomOpen) ui.session->client.leave_room();
                ui.roomOpen = false;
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

HWND FindIm(const std::string &name) {
    for (const auto &im : ui.ims)
        if (PeerKey(im.first) == PeerKey(name)) return im.second;
    return nullptr;
}

HWND MessageWindow(const std::string &name, bool chat, bool quiet) {
    HWND window = chat ? ui.room : FindIm(name);
    const bool fresh = !window;
    if (fresh) {
        int offset = chat ? 0 : static_cast<int>(ui.ims.size() % 6) * 18;
        auto title =
            chat ? "Chat Room: " + name : name + " : " + ui.data->myScreenName + " - Instant Message";
        window = Window(chat ? "OpenAimChatRoom" : "OpenAimImWindow", title, 264 + offset,
                        chat ? 356 : 20 + offset, 452, chat ? 244 : 278, ConversationMenu(chat));
        if (!window) return nullptr;
        (chat ? ui.room : ui.ims[name]) = window;
        RefreshActions(window);
        if (!chat && State(name).blocked)
            Notice(window, name + (ui.live ? " is blocked." : " is blocked for this session."));
    }
    if (!quiet) {
        Display(window, Input);
        return window;
    }
    if (fresh) ShowWindow(window, SW_SHOWNOACTIVATE);
    if (GetForegroundWindow() != window) {
        FLASHWINFO flash{sizeof(flash), window, FLASHW_ALL | FLASHW_TIMERNOFG, 0, 0};
        FlashWindowEx(&flash);
    }
    return window;
}

void CloseConversations() {
    while (!ui.ims.empty())
        DestroyWindow(ui.ims.begin()->second);
    if (ui.room) DestroyWindow(ui.room);
}

// --- Live session ---

void BeginSession(const std::string &name, const char *password) {
    auto session = std::make_unique<Session>();
    auto *queue = session.get();
    const HWND target = ui.buddy;
    oscar::LiveClient::Options options;
    options.server = CurrentConnection().server;
    options.screenName = name;
    options.password = password;
    ui.session = std::move(session);
    ui.step = 1;
    SetTimer(ui.buddy, 1, 1000, nullptr);
    queue->client.start(std::move(options), [queue, target](oscar::LiveEvent event) {
        {
            std::lock_guard<std::mutex> hold(queue->lock);
            queue->events.push_back(std::move(event));
        }
        PostMessageA(target, kLiveEvent, 0, 0);
    });
}

void ShowStatus() {
    CheckMenuItem(GetMenu(ui.buddy), Away, ui.away ? MF_CHECKED : MF_UNCHECKED);
    SetDlgItemTextA(ui.buddy, Status, ui.away ? "Away" : "Available");
}

// Leave without waiting. The connection closes on its own thread, which may still be looking up a name.
void EndSession() {
    if (!ui.session) return;
    ui.session->client.cancel();
    ui.retired.push_back(std::move(ui.session));
    ui.signedOn = ui.idle = ui.roomOpen = false;
    ui.step = 0;
    ui.joining.clear();
    ui.reveal = ui.hidden = {};
    ui.typing.clear();
    if (ui.awayWindow) DestroyWindow(std::exchange(ui.awayWindow, nullptr));
    ui.away = false;
    ShowStatus();
}

void ReapSessions() {
    ui.retired.erase(std::remove_if(ui.retired.begin(), ui.retired.end(),
                                    [](const auto &session) { return !session->client.running(); }),
                     ui.retired.end());
}

void CheckIdle() {
    if (!ui.signedOn) return;
    LASTINPUTINFO last{sizeof(last), 0};
    if (!GetLastInputInfo(&last)) return;
    const DWORD seconds = (GetTickCount() - last.dwTime) / 1000;
    const bool idle = ui.prefs.showIdle && seconds >= kIdleAfter;
    if (idle == ui.idle) return;
    ui.idle = idle;
    ui.session->client.set_idle(idle ? seconds : 0);
}

void ChangeAway(HWND owner) {
    if (!ui.live) {
        ui.away = !ui.away;
        ShowStatus();
        return;
    }
    if (ui.awayWindow) {
        Display(ui.awayWindow, IDCANCEL);
        return;
    }
    std::string html;
    if (!EditAwayMessage(owner, html) || !ui.signedOn || ui.away) return;
    ui.session->client.set_away(html);
    ui.away = true;
    ShowStatus();
    ui.awayWindow = ShowAwayMessage(
        html, ui.icon,
        [] {
            if (ui.signedOn) ui.session->client.set_away("");
            ui.away = false;
            ShowStatus();
            if (ui.awayWindow) DestroyWindow(std::exchange(ui.awayWindow, nullptr));
        },
        [](const std::string &name) { MessageWindow(name); });
}

void OpenChat(HWND owner) {
    if (!ui.live) {
        MessageWindow("RetroAIM", true);
        return;
    }
    // One room at a time. Close the window to leave it.
    if (ui.room && ui.roomOpen) {
        Display(ui.room, Input);
        return;
    }
    RoomChoice choice;
    if (!ui.signedOn || !ui.joining.empty() || !AskForRoom(owner, choice) || !ui.signedOn) return;
    ui.joining = choice.name;
    ui.session->client.join_room(ToUtf8(choice.name), static_cast<uint16_t>(choice.exchange));
}

void ApplyRoster(const oscar::LiveRoster &roster) {
    // Settle the privacy settings first, while the tree and the list still match.
    if (roster.privacyEdits >= ui.privacyEdits) {
        auto prefs = ui.prefs;
        auto fill = [](Names &names, const std::vector<std::string> &list) {
            names.clear();
            for (const auto &name : list) names[PeerKey(ToAnsi(name))] = ToAnsi(name);
        };
        fill(prefs.allowed, roster.permitted);
        fill(prefs.blocked, roster.denied);
        switch (roster.privacy) {
            case oscar::PrivacyMode::PermitAll: prefs.rule = ContactRule::Everyone; break;
            case oscar::PrivacyMode::DenyAll: prefs.rule = ContactRule::Nobody; break;
            case oscar::PrivacyMode::PermitListed: prefs.rule = ContactRule::Allow; break;
            case oscar::PrivacyMode::DenyListed: prefs.rule = ContactRule::Block; break;
            case oscar::PrivacyMode::PermitBuddies: prefs.rule = ContactRule::Buddies; break;
        }
        if (!(prefs == ui.prefs)) ApplyPreferences(prefs);
    }
    auto tree = GetDlgItem(ui.buddy, Roster);
    auto place = NotePlace(tree);
    // A buddy who signs off can disappear into a closed group. Go back when the row returns.
    if (!ui.hidden.first.empty() && place.selected == ui.standIn) place.selected = ui.hidden;
    ui.groups.clear();
    ui.contacts.clear();
    for (const auto &group : roster.groups) ui.groups.push_back(ToAnsi(group));
    for (const auto &buddy : roster.buddies) {
        Contact c{ToAnsi(buddy.name), ToAnsi(buddy.group), buddy.online, buddy.online && buddy.info.away()};
        c.idle = buddy.online && buddy.info.idleMinutes > 0;
        if (buddy.online) ui.warnings[PeerKey(c.name)] = buddy.info.warningPercent();
        ui.contacts.push_back(std::move(c));
    }
    SendMessageA(tree, WM_SETREDRAW, FALSE, 0);
    Populate(ui.buddy);
    ReturnToPlace(tree, place);
    ui.standIn = NotePlace(tree).selected;
    ui.hidden = ui.standIn == place.selected ? TreePlace::Row{} : place.selected;
    if (!ui.reveal.first.empty()) {
        if (auto row = FindRow(tree, ui.reveal);
            row && (ui.reveal.second.empty() || Index(tree, row) >= 0)) {
            TreeView_SelectItem(tree, row);
            TreeView_EnsureVisible(tree, row);
            ui.reveal = ui.hidden = {};
        }
    }
    SendMessageA(tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(tree, nullptr, TRUE);
    for (const auto &im : ui.ims) RefreshActions(im.second);
    if (ui.room) RefreshActions(ui.room);
}

std::string Duration(long long minutes) {
    auto count = [](long long n, const char *unit) { return std::to_string(n) + " " + unit + (n == 1 ? "" : "s"); };
    if (minutes < 1) return "less than a minute";
    if (minutes < 60) return count(minutes, "minute");
    if (minutes < 60 * 24) return count(minutes / 60, "hour") + ", " + count(minutes % 60, "minute");
    return count(minutes / (60 * 24), "day") + ", " + count(minutes / 60 % 24, "hour");
}

void ShowDetails(const oscar::LiveEvent &event) {
    oscar::TextStyle bold;
    bold.bold = true;
    std::vector<oscar::TextRun> text;
    auto row = [&](const char *label, const std::string &value) {
        text.push_back({label, bold});
        text.push_back({value + "\n"});
    };
    row("Screen Name: ", event.name);
    row("Warning Level: ", std::to_string(event.level) + "%");
    const auto online = static_cast<long long>(std::time(nullptr)) - event.person.onlineSince;
    if (event.person.onlineSince && online >= 0) row("Online: ", Duration(online / 60));
    if (event.person.idleMinutes) row("Idle: ", Duration(event.person.idleMinutes));
    auto section = [&](const char *title, const std::string &html) {
        text.push_back({std::string("\n") + title + "\n", bold});
        for (auto &run : oscar::parse_aim_html(oscar::fill_marks(html, ToUtf8(ui.data->myScreenName))))
            text.push_back(std::move(run));
        text.push_back({"\n"});
    };
    if (!event.away.empty()) section("Away Message", event.away);
    if (!event.text.empty()) section("Personal Profile", event.text);
    if (event.away.empty() && event.text.empty()) text.push_back({"\nNo profile."});
    ShowUserInfo(ToAnsi(event.name), text, ui.icon);
}

void Handle(const oscar::LiveEvent &event) {
    const auto name = ToAnsi(event.name), words = ToAnsi(event.text);
    const auto &me = ui.data->myScreenName;
    switch (event.kind) {
        case Kind::Progress:
            ui.step = event.level;
            if (ui.signOn) InvalidateRect(ui.signOn, nullptr, FALSE);
            return;
        case Kind::SignOnFailed:
            EndSession();
            if (ui.signOn) {
                RefreshSignOn(ui.signOn);
                SendDlgItemMessageA(ui.signOn, Password, EM_SETSEL, 0, -1);
            }
            ShowAlert("Sign On", words);
            return;
        case Kind::SignedOn: {
            // Conversations kept after a lost connection go on when the same person returns.
            if (!ui.live || PeerKey(name) != PeerKey(me)) CloseConversations();
            if (!ui.live) {
                ui.localGroups = ui.groups;
                ui.localContacts = ui.contacts;
            }
            ui.live = ui.signedOn = true;
            ui.step = 0;
            ui.privacyEdits = 0;
            ui.warnings.clear();
            ui.data->myScreenName = name;
            RememberName(name);
            ApplyRoster(event.roster);
            TreeView_SelectItem(GetDlgItem(ui.buddy, Roster), TreeView_GetRoot(GetDlgItem(ui.buddy, Roster)));
            for (const auto &im : ui.ims) Notice(im.second, "You are signed on again.");
            ShowContacts();
            return;
        }
        case Kind::Disconnected: {
            const bool inRoom = ui.room && ui.roomOpen;
            EndSession();
            for (const auto &im : ui.ims) {
                Notice(im.second, "You are signed off. " + words);
                SetDlgItemTextA(im.second, TypingNote, "");
                RefreshActions(im.second);
            }
            if (inRoom) Notice(ui.room, "You are signed off. " + words);
            if (ui.room) RefreshActions(ui.room);
            ShowSignOn(true);
            ShowAlert("Signed Off", words);
            return;
        }
        case Kind::RosterChanged:
            ApplyRoster(event.roster);
            return;
        case Kind::Message: {
            ui.warnings[PeerKey(name)] = event.person.warningPercent();
            auto window = MessageWindow(name, false, true);
            if (!window) return;
            SetDlgItemTextA(window, TypingNote, "");
            AddLine(window, event.automatic ? "Auto response from " + name : name, false, event.text);
            RefreshActions(window);
            if (ui.awayWindow && !event.automatic) AwayMessageReceived(ui.awayWindow, name);
            return;
        }
        case Kind::AutoReply:
            if (auto window = FindIm(name)) AddLine(window, "Auto response from " + me, true, event.text);
            return;
        case Kind::SendFailed:
            if (auto window = MessageWindow(name, false, true))
                Notice(window, "Your last message was not delivered. " + words);
            return;
        case Kind::Typing:
            if (auto window = FindIm(name))
                SetDlgItemTextA(window, TypingNote,
                                (event.level == 2   ? name + " is typing..."
                                 : event.level == 1 ? name + " has entered text."
                                                    : "")
                                    .c_str());
            return;
        case Kind::Warned:
            ui.warnings[PeerKey(name)] = event.level;
            UpdatePeer(ui.warnedFrom, name, name + "'s warning level is now " + std::to_string(event.level) + "%.");
            return;
        case Kind::WarnFailed:
            ShowAlert("Warn", "The warning to " + name + " was not accepted. " + words);
            return;
        case Kind::WarnedYou:
            ShowAlert("Warning Received", (name.empty() ? "Someone" : name) + " warned you. Your warning level is now " +
                                              std::to_string(event.level) + "%.");
            return;
        case Kind::Details:
            ShowDetails(event);
            return;
        case Kind::DetailsFailed:
            ShowAlert("User Info", "No information about " + name + " is available. " + words);
            return;
        case Kind::ListFailed:
            ui.reveal = {};
            ShowAlert("Buddy List", words);
            return;
        case Kind::RoomJoined:
            ui.joining.clear();
            if (ui.room) DestroyWindow(ui.room); // A closed room's transcript stays until the next room opens
            ui.roomOpen = true;
            ui.roomFilled = false;
            if (!MessageWindow(name, true)) ui.session->client.leave_room();
            return;
        case Kind::RoomFailed:
            ui.joining.clear();
            ShowAlert("Join Room", "OpenAIM could not join the room \"" + name + "\". " + words);
            return;
        case Kind::RoomPeople: {
            if (!ui.room) return;
            std::vector<std::string> people;
            for (const auto &person : event.people) people.push_back(ToAnsi(person));
            auto missing = [](const std::vector<std::string> &list, const std::string &who) {
                return std::none_of(list.begin(), list.end(), [&](auto &x) { return PeerKey(x) == PeerKey(who); });
            };
            // The first list names everyone already there.
            if (ui.roomFilled) {
                for (const auto &who : people)
                    if (missing(ui.roomMembers, who)) Notice(ui.room, who + " has entered the room.");
                for (const auto &who : ui.roomMembers)
                    if (missing(people, who)) Notice(ui.room, who + " has left the room.");
            }
            ui.roomFilled = true;
            const auto selected = Recipient(ui.room);
            ui.roomMembers = std::move(people);
            FillParticipants(GetDlgItem(ui.room, People), selected);
            RefreshActions(ui.room);
            return;
        }
        case Kind::RoomMessage:
            if (!ui.room) return;
            MessageWindow(name, true, true); // Flash the room
            AddLine(ui.room, name, PeerKey(name) == PeerKey(me), event.text);
            return;
        case Kind::RoomClosed:
            ui.roomOpen = false;
            if (!ui.room) return;
            Notice(ui.room, words);
            RefreshActions(ui.room);
            return;
    }
}

void DrainEvents() {
    while (ui.session) {
        oscar::LiveEvent event;
        {
            auto &events = ui.session->events;
            std::lock_guard<std::mutex> hold(ui.session->lock);
            if (events.empty()) return;
            event = std::move(events.front());
            events.pop_front();
            // Every list is complete, so a newer one makes this one unnecessary.
            if (event.kind == Kind::RosterChanged &&
                std::any_of(events.begin(), events.end(), [](auto &e) { return e.kind == Kind::RosterChanged; }))
                continue;
        }
        Handle(event);
    }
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
        if (ui.step) id = SignOn; // Enter must not cancel a sign-on by accident. Escape and Space do.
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
            if (msg.wParam == 'B' && Editing(window)) command = Add; // Accelerator table 103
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
        // Rich Edit's own Shift+Enter makes a soft break, which Wine stores as a space.
        if (msg.wParam == VK_RETURN && shift && !ctrl) {
            Insert(msg.hwnd, "\r");
            return true;
        }
        // Strings 321 to 323 give these three to the original's message windows.
        if (ctrl && !shift && (msg.wParam == 'B' || msg.wParam == 'I' || msg.wParam == 'U')) {
            Format(msg.hwnd, msg.wParam == 'B' ? Bold : msg.wParam == 'I' ? Italic : Underline);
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
        // Accelerator table 100 has Alt+O for Info and Alt+A for Add to Buddy List.
        if (msg.message == WM_SYSKEYDOWN && (msg.lParam & (1L << 29)) &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && (msg.wParam == 'O' || msg.wParam == 'A')) {
            SendMessageA(window, WM_COMMAND, msg.wParam == 'O' ? Info : AddPerson, 0);
            return true;
        }
        if (msg.hwnd == GetDlgItem(window, People) && msg.message == WM_KEYDOWN &&
            msg.wParam == VK_RETURN) {
            SendMessageA(window, WM_COMMAND, Direct, 0);
            return true;
        }
    }
    // The last group is the windows that stay open beside the others, such as User Info.
    if (window == ui.buddy || window == ui.signOn || GetDlgItem(window, Input) ||
        GetClassLongA(window, GCW_ATOM) == 32770)
        return IsDialogMessageW(window, &msg) != FALSE;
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
    ui.icon = icon;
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
        // The Unicode loop lets every keyboard layout reach the message editors.
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (Key(msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        // Let the last sign-off reach the server. Give up on a thread that is stuck looking up a name.
        for (auto &session : ui.retired) {
            for (int i = 0; i < 100 && session->client.running(); ++i) Sleep(20);
            if (session->client.running()) session.release();
        }
        ui.retired.clear();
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
