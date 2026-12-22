// Drives OpenAIM desktops that are signed on to a private AIM server, the way desktop_smoke.cpp drives
// the offline preview. Run it with tools/check_desktop.sh, never against a public server.
#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>
#include "../src/aim/art.h"
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

namespace {
using namespace classic;

int failures = 0;
std::string server, password, annName, benName;
constexpr int ShowIdle = 252, ShowTyping = 1636; // Boxes on the Privacy page

#define CHECK(condition)                                                                      \
    do {                                                                                      \
        if (!(condition)) {                                                                   \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition);                          \
            ++failures;                                                                       \
        }                                                                                     \
    } while (0)
// For steps that the rest of the check depends on.
#define NEED(condition)                                                                       \
    do {                                                                                      \
        if (!(condition)) {                                                                   \
            std::printf("STOP line %d: %s\n", __LINE__, #condition);                          \
            ++failures;                                                                       \
            return;                                                                           \
        }                                                                                     \
    } while (0)

bool Await(const std::function<bool()> &ready, int ms = 8000) {
    for (auto began = GetTickCount(); GetTickCount() - began < static_cast<DWORD>(ms); Sleep(20))
        if (ready()) return true;
    return ready();
}

std::wstring Text(HWND window) {
    std::wstring text(20000, L'\0');
    text.resize(static_cast<size_t>(
        SendMessageW(window, WM_GETTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()))));
    return text;
}
std::wstring Widen(const std::string &s) { return {s.begin(), s.end()}; }
bool Has(HWND window, const std::wstring &part) { return Text(window).find(part) != std::wstring::npos; }
bool Has(HWND window, const std::string &part) { return Has(window, Widen(part)); }
bool Has(HWND window, int id, const std::string &part) { return Has(GetDlgItem(window, id), part); }

size_t Count(HWND window, const std::wstring &part) {
    const auto text = Text(window);
    size_t n = 0;
    for (size_t at = text.find(part); at != std::wstring::npos; at = text.find(part, at + 1)) ++n;
    return n;
}

// Every message starts a line of its own.
bool OwnLine(HWND conversation, const std::string &start) {
    const auto text = Text(GetDlgItem(conversation, History));
    const auto at = text.find(Widen(start));
    return at != std::wstring::npos && (!at || text[at - 1] == L'\n' || text[at - 1] == L'\r');
}

void Enter(HWND window, int id, const std::string &text) {
    SendDlgItemMessageA(window, id, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(text.c_str()));
}
void Click(HWND window, int id) { PostMessageA(GetDlgItem(window, id), BM_CLICK, 0, 0); }
void Choose(HWND window, int command) { PostMessageA(window, WM_COMMAND, command, 0); }
bool Shown(HWND window, int id) { return IsWindowVisible(GetDlgItem(window, id)) != FALSE; }

// One running aim.exe and the person using it.
struct Desk {
    std::string name;
    PROCESS_INFORMATION process{};
    explicit Desk(std::string who) : name(std::move(who)) {}
    ~Desk() {
        if (!process.hProcess) return;
        TerminateProcess(process.hProcess, 1);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }

    bool start(const std::string &where) {
        char desktop[256]{};
        DWORD bytes = 0;
        GetUserObjectInformationA(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, desktop, sizeof(desktop), &bytes);
        STARTUPINFOA info{};
        info.cb = sizeof(info);
        info.lpDesktop = desktop;
        std::string command = "aim.exe --built-in --server " + where;
        return CreateProcessA(".\\aim.exe", command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &info, &process);
    }
    HWND now(const char *cls, const std::string &title = "") const {
        for (HWND w = nullptr; (w = FindWindowExA(nullptr, w, cls, nullptr));) {
            DWORD owner = 0;
            GetWindowThreadProcessId(w, &owner);
            if (owner == process.dwProcessId && IsWindowVisible(w) && (title.empty() || Has(w, title))) return w;
        }
        return nullptr;
    }
    HWND find(const char *cls, const std::string &title = "", int ms = 8000) const {
        HWND found = nullptr;
        Await([&] { return (found = now(cls, title)) != nullptr; }, ms);
        return found;
    }
    HWND dialog(const std::string &title) const { return find("#32770", title); }
    HWND list() const { return find("OpenAimBuddyList"); }
    HWND im(const std::string &with) const { return find("OpenAimImWindow", with + " : "); }

    // Switch one of the two boxes about what other people may see.
    bool toggle(int box) const {
        Choose(list(), EditPreferences);
        HWND shell = dialog(name + "'s OpenAIM Preferences"), page = nullptr;
        if (!shell || !Await([&] { return (page = GetDlgItem(shell, 292)) != nullptr; })) return false;
        if (!IsWindowEnabled(GetDlgItem(page, ShowIdle)) || !IsWindowEnabled(GetDlgItem(page, ShowTyping))) return false;
        SendDlgItemMessageA(page, box, BM_CLICK, 0, 0);
        SendMessageA(shell, WM_COMMAND, IDOK, 0);
        return Await([&] { return !IsWindow(shell); });
    }
    // Close a notice after checking what it says.
    bool notice(const std::string &title, const std::string &text) const {
        HWND w = dialog(title);
        const bool right = w && Has(w, 461, text);
        if (w) SendMessageA(w, WM_COMMAND, IDOK, 0);
        return right;
    }

    // Tree rows live in the other process, so read them through its memory.
    std::string row(HWND tree, HTREEITEM item) const {
        char text[128]{};
        auto remote = static_cast<char *>(
            VirtualAllocEx(process.hProcess, nullptr, 512, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!remote) return "";
        TVITEMA wanted{};
        wanted.mask = TVIF_TEXT;
        wanted.hItem = item;
        wanted.pszText = remote + sizeof(wanted);
        wanted.cchTextMax = sizeof(text);
        WriteProcessMemory(process.hProcess, remote, &wanted, sizeof(wanted), nullptr);
        SendMessageA(tree, TVM_GETITEMA, 0, reinterpret_cast<LPARAM>(remote));
        ReadProcessMemory(process.hProcess, remote + sizeof(wanted), text, sizeof(text) - 1, nullptr);
        VirtualFreeEx(process.hProcess, remote, 0, MEM_RELEASE);
        return text;
    }
    // Every row, groups flush left and buddies after a space. For example "Buddies (1/1), Ann,Offline (0/1),"
    std::string rows() const {
        std::string out;
        HWND tree = GetDlgItem(now("OpenAimBuddyList"), Roster);
        for (auto group = TreeView_GetRoot(tree); group; group = TreeView_GetNextSibling(tree, group)) {
            out += row(tree, group) + ",";
            for (auto one = TreeView_GetChild(tree, group); one; one = TreeView_GetNextSibling(tree, one))
                out += " " + row(tree, one) + ",";
        }
        return out;
    }
    bool shows(const std::string &part) const {
        std::string last;
        if (Await([&] { return (last = rows()).find(part) != std::string::npos; })) return true;
        std::printf("  %s's list is \"%s\"\n", name.c_str(), last.c_str());
        return false;
    }
    // News from the server may rebuild the list at any moment, so look whether the choice has held.
    bool select(const std::string &buddy) const {
        HWND tree = GetDlgItem(list(), Roster);
        return Await([&] {
            for (auto group = TreeView_GetRoot(tree); group; group = TreeView_GetNextSibling(tree, group))
                for (auto one = TreeView_GetChild(tree, group); one; one = TreeView_GetNextSibling(tree, one))
                    if (row(tree, one) == buddy) TreeView_SelectItem(tree, one);
            const auto chosen = TreeView_GetSelection(tree);
            return chosen && row(tree, chosen) == buddy;
        });
    }

    HWND sign_on(const std::string &secret) const {
        HWND sign = find("OpenAimSignOn");
        if (!sign) return nullptr;
        Enter(sign, ScreenName, name);
        Enter(sign, Password, secret);
        Choose(sign, SignOn);
        return sign;
    }
    bool add(const std::string &names) const {
        Choose(list(), Add);
        HWND box = dialog("Add Buddies");
        if (!box) return false;
        Enter(box, 498, names);
        SendMessageA(box, WM_COMMAND, IDOK, 0);
        return Await([&] { return !IsWindow(box); });
    }
    HWND open_im(const std::string &with) const {
        select(with);
        Choose(list(), Im);
        return im(with);
    }
    static void say(HWND conversation, const std::string &text) {
        Enter(conversation, Input, text);
        SendMessageA(conversation, WM_COMMAND, Send, 0);
    }
};

// Put back the settings of whoever runs this.
struct Settings {
    static constexpr wchar_t key[] = L"Software\\CodaLilitari\\ClassicClients\\OpenAIM-5.9.3861";
    wchar_t values[2][300]{};
    bool had[2]{};
    static const wchar_t *id(int i) { return i ? L"ScreenName" : L"Server"; }
    static bool read(int i, wchar_t (&value)[300]) {
        DWORD bytes = sizeof(value);
        return RegGetValueW(HKEY_CURRENT_USER, key, id(i), RRF_RT_REG_SZ, nullptr, value, &bytes) == ERROR_SUCCESS;
    }
    static void write(int i, const wchar_t *value) {
        RegSetKeyValueW(HKEY_CURRENT_USER, key, id(i), REG_SZ, value,
                        static_cast<DWORD>((lstrlenW(value) + 1) * sizeof(wchar_t)));
    }
    Settings() {
        for (int i : {0, 1}) had[i] = read(i, values[i]);
    }
    ~Settings() {
        for (int i : {0, 1}) {
            if (had[i]) write(i, values[i]);
            else RegDeleteKeyValueW(HKEY_CURRENT_USER, key, id(i));
        }
    }
};

void TwoPeople() {
    Desk ann(annName), ben(benName);
    NEED(ann.start(server));
    HWND sign = ann.find("OpenAimSignOn");
    NEED(sign);
    auto secret = GetDlgItem(sign, Password);
    CHECK(IsWindowEnabled(secret) && SendMessageA(secret, EM_GETPASSWORDCHAR, 0, 0) == '*' && Text(secret).empty());
    CHECK(!IsWindowEnabled(GetDlgItem(sign, SavePass)) && !IsWindowEnabled(GetDlgItem(sign, AutoLogin)));
    CHECK(!Shown(sign, IDCANCEL));
    ann.sign_on("");
    Sleep(200);
    CHECK(Shown(sign, SignOn) && !ann.now("OpenAimBuddyList"));
    ann.sign_on("not the password");
    CHECK(ann.notice("Sign On", "incorrect"));
    CHECK(Await([&] { return Shown(sign, SignOn) && !Shown(sign, IDCANCEL); }));
    ann.sign_on(password);
    NEED(ann.find("OpenAimBuddyList", annName));
    CHECK(Await([&] { return !IsWindow(sign); }));
    CHECK(!IsWindowEnabled(GetDlgItem(ann.list(), Mobile)));
    std::puts("sign-on, empty and wrong password");

    // An empty account is offered a first group. The server's answer fills the list.
    CHECK(ann.add(benName + "\r\nNever Here"));
    CHECK(ann.shows("Buddies (0/2),Offline (2/2), " + benName + ", Never Here,"));
    NEED(ben.start(server));
    NEED(ben.sign_on(password) && ben.find("OpenAimBuddyList", benName));
    CHECK(ann.shows("Buddies (1/2), " + benName + ",Offline (1/2),"));
    CHECK(ben.add(annName));
    CHECK(ben.shows("Buddies (1/1), " + annName + ","));
    // The server keeps typing notices from idle people, and whoever runs this may have left the keyboard.
    CHECK(ann.toggle(ShowIdle) && ben.toggle(ShowIdle));
    std::puts("lists on the server and arrivals");

    HWND toBen = ann.open_im(benName);
    NEED(toBen);
    Desk::say(toBen, "Hello from Ann");
    CHECK(Has(toBen, History, "Hello from Ann") && Text(GetDlgItem(toBen, Input)).empty());
    HWND toAnn = ben.im(annName);
    NEED(toAnn);
    CHECK(Await([&] { return Has(toAnn, History, annName + ": Hello from Ann"); }));
    Enter(toAnn, Input, "typing this slowly");
    CHECK(Await([&] { return Has(toBen, TypingNote, benName + " is typing"); }));
    CHECK(Await([&] { return Has(toBen, TypingNote, benName + " has entered text"); }));
    const std::wstring words = L"caf\u00E9 \u041F\u0440\u0438\u0432\u0435\u0442 1 < 2 & 3";
    SendMessageW(GetDlgItem(toAnn, Input), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(words.c_str()));
    SendMessageA(toAnn, WM_COMMAND, Send, 0);
    CHECK(Await([&] { return Has(GetDlgItem(toBen, History), Widen(benName) + L": " + words); }));
    CHECK(Await([&] { return Text(GetDlgItem(toBen, TypingNote)).empty(); }));
    ann.select("Never Here");
    Choose(ann.list(), Im);
    HWND nobody = ann.im("Never Here");
    CHECK(nobody);
    Desk::say(nobody, "anyone?");
    CHECK(Await([&] { return Has(nobody, History, "not delivered"); }));
    SendMessageA(nobody, WM_CLOSE, 0, 0);
    std::puts("messages, other alphabets, typing and an unreachable buddy");

    Choose(ben.list(), Away);
    HWND edit = ben.dialog("Edit Away Message");
    NEED(edit);
    Enter(edit, 418, "Out walking, %n");
    Click(edit, 421);
    HWND away = ben.dialog("Current Away Message");
    NEED(away);
    CHECK(Has(ben.list(), Status, "Away") && Has(away, 425, "Out walking"));
    // The server may answer once or twice before it hears about a change of Ben's.
    auto info_shows = [&](const std::string &text) {
        if (!ann.select(benName)) return false;
        Choose(ann.list(), Info);
        HWND info = ann.dialog("User Info: " + benName);
        const bool shows = info && Has(info, 649, text);
        if (info) SendMessageA(info, WM_COMMAND, IDCANCEL, 0);
        return shows;
    };
    CHECK(Await([&] { return info_shows("Out walking, " + annName); }));
    Desk::say(toBen, "still there?");
    CHECK(Await([&] { return Has(toBen, History, "Auto response from " + benName + ": Out walking, " + annName); }));
    CHECK(Await([&] { return SendDlgItemMessageA(away, 417, LB_GETCOUNT, 0, 0) == 1; }));
    // Double-click a person there to open the conversation.
    ShowWindow(toAnn, SW_MINIMIZE);
    CHECK(Await([&] { return IsIconic(toAnn) != FALSE; }));
    SendDlgItemMessageA(away, 417, LB_SETCURSEL, 0, 0);
    SendMessageA(away, WM_COMMAND, MAKEWPARAM(417, LBN_DBLCLK), reinterpret_cast<LPARAM>(GetDlgItem(away, 417)));
    CHECK(Await([&] { return !IsIconic(toAnn); }));
    Desk::say(toBen, "guess not");
    CHECK(Await([&] { return Has(toAnn, History, "guess not"); }));
    CHECK(OwnLine(toAnn, annName + ": still there?") && OwnLine(toAnn, annName + ": guess not"));
    CHECK(OwnLine(toBen, benName + ": caf") && OwnLine(toBen, "Auto response from " + benName));
    CHECK(Count(GetDlgItem(toBen, History), L"Auto response") == 1);
    SendMessageA(away, WM_COMMAND, IDCANCEL, 0);
    CHECK(Await([&] { return !IsWindow(away) && Has(ben.list(), Status, "Available"); }));
    CHECK(Await([&] { return info_shows("No profile."); }));
    std::puts("away, one automatic reply and user info");

    Choose(toBen, Warn);
    HWND warn = ann.dialog(benName + " : Send Warning");
    NEED(warn);
    CHECK(!Has(warn, 384, "preview"));
    SendMessageA(warn, WM_COMMAND, IDOK, 0);
    CHECK(Await([&] { return Has(toBen, History, "warning level is now 10%"); }));
    CHECK(ben.notice("Warning Received", annName + " warned you"));
    std::puts("warning");

    auto join = [](Desk &who) -> HWND {
        Choose(who.list(), Chat);
        HWND ask = who.dialog("Join Room");
        if (!ask) return nullptr;
        Enter(ask, 483, "Desk check");
        SendMessageA(ask, WM_COMMAND, IDOK, 0);
        return who.find("OpenAimChatRoom", "Desk check");
    };
    HWND annRoom = join(ann), benRoom = nullptr;
    NEED(annRoom && (benRoom = join(ben)));
    auto people = [](HWND room) { return SendDlgItemMessageA(room, People, LB_GETCOUNT, 0, 0); };
    CHECK(Await([&] { return people(annRoom) == 2 && people(benRoom) == 2; }));
    CHECK(Await([&] { return Has(annRoom, History, benName + " has entered the room."); }));
    CHECK(!Has(benRoom, History, "has entered"));
    Desk::say(annRoom, "welcome in");
    CHECK(Await([&] { return Has(benRoom, History, annName + ": welcome in"); }));
    CHECK(Count(GetDlgItem(annRoom, History), L"welcome in") == 1 && !Has(toBen, History, "welcome in"));
    SendMessageA(benRoom, WM_CLOSE, 0, 0);
    CHECK(Await([&] { return Has(annRoom, History, benName + " has left the room.") && people(annRoom) == 1; }));
    SendMessageA(annRoom, WM_CLOSE, 0, 0);
    HWND again = join(ann);
    CHECK(again && Await([&] { return people(again) == 1; }));
    std::puts("chat room");

    Choose(toBen, Block);
    HWND ask = ann.dialog("Block Buddy");
    NEED(ask);
    SendMessageA(ask, WM_COMMAND, IDYES, 0);
    CHECK(ben.shows("Buddies (0/1),"));
    CHECK(ann.shows(benName + " (blocked)"));
    CHECK(Await([&] { return !IsWindowEnabled(GetDlgItem(toBen, Warn)); }));
    Sleep(300); // Let every list update arrive. None of them may lift the block again.
    CHECK(Count(GetDlgItem(toBen, History), L"blocked") == 1);
    Choose(toBen, Block);
    ask = ann.dialog("Unblock Buddy");
    NEED(ask);
    SendMessageA(ask, WM_COMMAND, IDYES, 0);
    CHECK(ben.shows("Buddies (1/1),"));
    std::puts("block and unblock");

    // Typing notices are a choice.
    CHECK(ben.toggle(ShowTyping));
    Enter(toAnn, Input, "nobody can see this yet");
    Sleep(800);
    CHECK(Text(GetDlgItem(toBen, TypingNote)).empty());
    Enter(toAnn, Input, "");
    CHECK(ben.toggle(ShowTyping));
    Enter(toAnn, Input, "now they can");
    CHECK(Await([&] { return Has(toBen, TypingNote, "is typing"); }));
    Enter(toAnn, Input, "");
    CHECK(Await([&] { return Text(GetDlgItem(toBen, TypingNote)).empty(); }));
    std::puts("typing notices off and on");

    // Save the list, lose a buddy, then load the file. The server must end up with the buddy again.
    wchar_t folder[MAX_PATH]{};
    GetTempPathW(MAX_PATH, folder);
    const auto file = std::wstring(folder) + L"openaim-live-" + std::to_wstring(GetCurrentProcessId()) + L".txt";
    auto transfer = [&](int command, const char *title, bool replace) {
        Choose(ann.list(), command);
        HWND box = ann.dialog(title);
        if (!box) return false;
        SendDlgItemMessageW(box, 733, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(file.c_str()));
        if (replace) SendDlgItemMessageA(box, 359, BM_CLICK, 0, 0);
        SendMessageA(box, WM_COMMAND, IDOK, 0);
        return Await([&] { return !IsWindow(box); });
    };
    CHECK(transfer(SaveList, "Save Buddy List", false));
    ann.select("Never Here");
    Choose(ann.list(), Remove);
    ask = ann.dialog("List Setup");
    NEED(ask);
    SendMessageA(ask, WM_COMMAND, IDYES, 0);
    CHECK(ann.shows("Buddies (1/1),"));
    CHECK(transfer(LoadList, "Load Buddy List", false) && ann.shows("Buddies (1/2),"));
    CHECK(ann.add("Extra Person") && ann.shows("Buddies (1/3),"));
    CHECK(transfer(LoadList, "Load Buddy List", true) && ann.shows("Buddies (1/2),"));
    DeleteFileW(file.c_str());
    std::puts("save, merge and replace the list");

    // A second sign-on ends the first. Its conversations stay and go on after signing on again.
    Desk other(annName);
    NEED(other.start(server) && other.sign_on(password));
    CHECK(other.shows("Buddies (1/2), " + benName + ","));
    CHECK(ann.notice("Signed Off", "somewhere else"));
    sign = ann.find("OpenAimSignOn");
    NEED(sign);
    Enter(toBen, Input, "draft");
    CHECK(IsWindow(toBen) && Has(toBen, History, "Hello from Ann") && !IsWindowEnabled(GetDlgItem(toBen, Send)));
    CHECK(!ann.now("OpenAimBuddyList") && Has(sign, ScreenName, annName));
    NEED(ann.sign_on(password) && ann.find("OpenAimBuddyList", annName));
    CHECK(other.notice("Signed Off", "somewhere else"));
    CHECK(Await([&] { return Has(toBen, History, "signed on again"); }));
    SendMessageA(toBen, WM_COMMAND, Send, 0);
    CHECK(Await([&] { return Has(toAnn, History, "draft"); }));
    std::puts("signed on elsewhere, then back");

    // Somebody else's client may have saved another name meanwhile.
    Settings::write(1, Widen(benName).c_str());
    Choose(ann.list(), SignOff);
    sign = ann.find("OpenAimSignOn");
    CHECK(sign && Has(sign, ScreenName, annName) && !IsWindow(toBen) && !ann.now("OpenAimBuddyList"));
    CHECK(ben.shows("Buddies (0/1),"));
    SendMessageA(ben.list(), WM_CLOSE, 0, 0);
    CHECK(WaitForSingleObject(ben.process.hProcess, 5000) == WAIT_OBJECT_0);
    std::puts("sign off and exit");
}

// A server that accepts the connection and then says nothing.
void Cancel() {
    SOCKET silent = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int size = sizeof(at);
    NEED(!bind(silent, reinterpret_cast<sockaddr *>(&at), size) && !listen(silent, 1) &&
         !getsockname(silent, reinterpret_cast<sockaddr *>(&at), &size));
    Desk ann(annName);
    NEED(ann.start("127.0.0.1:" + std::to_string(ntohs(at.sin_port))));
    HWND sign = ann.sign_on(password);
    NEED(sign);
    CHECK(Await([&] { return Shown(sign, IDCANCEL) && !Shown(sign, SignOn); }));
    Click(sign, IDCANCEL);
    CHECK(Await([&] { return Shown(sign, SignOn) && !Shown(sign, IDCANCEL); }, 500));
    ann.sign_on(password);
    CHECK(Await([&] { return Shown(sign, IDCANCEL); }));
    SendMessageA(sign, WM_CLOSE, 0, 0); // Leaving in the middle must not hang
    CHECK(WaitForSingleObject(ann.process.hProcess, 3000) == WAIT_OBJECT_0);
    closesocket(silent);
    std::puts("cancel a sign-on and exit during one");
}

void SavedServer() {
    Desk ann(annName);
    NEED(ann.start("first.example.com:5191"));
    HWND sign = ann.find("OpenAimSignOn");
    NEED(sign);
    auto connection = [&] {
        Choose(sign, Setup);
        HWND shell = ann.dialog("OpenAIM Preferences");
        Await([&] { return GetDlgItem(shell, 293) != nullptr; });
        Click(GetDlgItem(shell, 293), 1123);
        return std::make_pair(shell, ann.dialog("Connection Preferences"));
    };
    auto [shell, box] = connection();
    NEED(shell && box);
    CHECK(Has(box, 431, "first.example.com") && Has(box, 433, "5191"));
    Enter(box, 431, "bad name");
    PostMessageA(box, WM_COMMAND, IDOK, 0);
    // The refusal is a message box with the same title, owned by the dialog.
    HWND refused = nullptr;
    CHECK(Await([&] {
        for (HWND w = nullptr; (w = FindWindowExA(nullptr, w, "#32770", nullptr));)
            if (GetWindow(w, GW_OWNER) == box && IsWindowVisible(w)) refused = w;
        return refused != nullptr;
    }));
    // Windows numbers the only button of its own notices like Cancel, Wine like OK.
    if (refused) SendMessageA(refused, WM_COMMAND, GetDlgItem(refused, IDOK) ? IDOK : IDCANCEL, 0);
    CHECK(Await([&] { return IsWindowEnabled(box) != FALSE; }));
    Enter(box, 431, "second.example.com");
    Enter(box, 433, "5190");
    SendMessageA(box, WM_COMMAND, IDOK, 0);
    CHECK(Await([&] { return Has(GetDlgItem(shell, 293), 1637, "second.example.com:5190"); }));
    wchar_t value[300]{};
    CHECK(Settings::read(0, value) && std::wstring(value) == L"second.example.com:5190");
    SendMessageA(shell, WM_COMMAND, IDOK, 0);
    CHECK(Await([&] { return !IsWindow(shell); }));
    // An empty server returns to the offline preview.
    auto [last, clear] = connection();
    NEED(last && clear);
    Click(clear, 452);
    CHECK(Await([&] { return Text(GetDlgItem(clear, 431)).empty(); }));
    SendMessageA(clear, WM_COMMAND, IDOK, 0);
    CHECK(Await([&] { return !Settings::read(0, value); }));
    SendMessageA(last, WM_COMMAND, IDOK, 0);
    CHECK(Await([&] { return !IsWindowEnabled(GetDlgItem(sign, Password)) && Has(sign, Password, "Offline preview"); }));
    SendMessageA(sign, WM_CLOSE, 0, 0);
    CHECK(WaitForSingleObject(ann.process.hProcess, 3000) == WAIT_OBJECT_0);
    std::puts("server settings");
}
} // namespace

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--hold") { // An invisible window, for tools/check_desktop.sh
        MSG msg;
        const HWND window = CreateWindowA("STATIC", "", 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
        while (window && GetMessageA(&msg, nullptr, 0, 0) > 0) DispatchMessageA(&msg);
        return 0;
    }
    auto setting = [](const char *name) {
        const char *value = std::getenv(name);
        return std::string(value ? value : "");
    };
    server = setting("AIM_SERVER");
    password = setting("AIM_PASSWORD");
    const auto names = setting("AIM_NAMES");
    const auto first = names.find(','), second = names.find(',', first + 1);
    if (server.empty() || password.empty() || second == std::string::npos) {
        std::puts("Run this through tools/check_desktop.sh.");
        return 2;
    }
    annName = names.substr(0, first);
    benName = names.substr(first + 1, second - first - 1);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    WSADATA data{};
    WSAStartup(MAKEWORD(2, 2), &data);
    Settings keep;
    TwoPeople();
    Cancel();
    SavedServer();
    if (failures) std::printf("%d checks failed\n", failures);
    else std::puts("PASS the OpenAIM desktop works against this server");
    return failures ? 1 : 0;
}
