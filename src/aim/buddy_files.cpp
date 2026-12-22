#include "buddy_files.h"
#include <commdlg.h>
#include <algorithm>
#include <sstream>
#include <utility>

namespace classic {
namespace {
struct Settings {
    bool saving;
    std::vector<std::string> &groups;
    std::vector<Contact> &contacts;
};

constexpr size_t kMaxBytes = 256 * 1024;
constexpr size_t kMaxRows = 4096;

// The existing Win32 roster is ANSI. Reject different code pages instead of
// silently corrupting names. This format is specific to OpenAIM.
std::string Header() {
    return "OpenAIM Buddy List 1\t" + std::to_string(GetACP());
}

bool Valid(const std::string &name) {
    return !name.empty() && name.size() <= 32 && name.front() != ' ' && name.back() != ' ' &&
           std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

bool Equal(const std::string &a, const std::string &b) {
    return lstrcmpiA(a.c_str(), b.c_str()) == 0;
}

bool Serialize(const Settings &state, bool buddies, std::string &out) {
    out = Header() + "\r\n";
    size_t rows = 0;
    for (auto &group : state.groups) {
        if (!Valid(group) || ++rows > kMaxRows) return false;
        out += "G\t" + group + "\r\n";
        if (!buddies) continue;
        for (auto &c : state.contacts) {
            if (c.group != group || !c.mobile.empty()) continue;
            if (!Valid(c.name) || ++rows > kMaxRows) return false;
            out += "B\t" + c.name + "\r\n";
        }
    }
    out += "End\r\n";
    return out.size() <= kMaxBytes;
}

// Parse into copies. A bad record or truncated file cannot partly change the list.
bool Import(Settings &state, const std::string &data, bool buddies, bool replace) {
    auto groups = state.groups;
    auto contacts = state.contacts;
    if (replace) {
        contacts.erase(
            std::remove_if(contacts.begin(), contacts.end(), [](auto &c) { return c.mobile.empty(); }),
            contacts.end());
        // The three standard groups remain available in List Setup. A list from a server may be shorter.
        groups.resize(std::min<size_t>(3, groups.size()));
        for (const auto &c : contacts)
            if (std::find(groups.begin(), groups.end(), c.group) == groups.end()) groups.push_back(c.group);
    }
    std::istringstream input(data);
    std::string line, group;
    auto next = [&] {
        if (!std::getline(input, line)) return false;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    if (!next() || line != Header()) return false;
    size_t rows = 0;
    while (next()) {
        if (line == "End") {
            if (group.empty() || next()) return false;
            state.groups.swap(groups);
            state.contacts.swap(contacts);
            return true;
        }
        if (++rows > kMaxRows || line.size() < 3 || line[1] != '\t') return false;
        auto name = line.substr(2);
        if (!Valid(name)) return false;
        if (line[0] == 'G') {
            if (Equal(name, "Offline")) return false;
            auto it = std::find_if(groups.begin(), groups.end(), [&](auto &g) { return Equal(g, name); });
            if (it == groups.end()) {
                group = name;
                groups.push_back(group);
            } else
                group = *it;
        } else if (line[0] == 'B' && !group.empty()) {
            if (buddies && std::none_of(contacts.begin(), contacts.end(),
                                        [&](auto &c) { return Equal(c.name, name); }))
                contacts.push_back({name, group});
        } else
            return false;
    }
    return false;
}

void Browse(HWND h, bool saving) {
    wchar_t file[MAX_PATH]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = h;
    dialog.lpstrFilter = L"OpenAIM text files\0*.txt\0";
    dialog.lpstrDefExt = L"txt";
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags =
        OFN_NOCHANGEDIR | OFN_DONTADDTORECENT | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_HIDEREADONLY;
    if (!saving) dialog.Flags |= OFN_FILEMUSTEXIST;
    if (saving ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) SetDlgItemTextW(h, 733, file);
}

bool Transfer(HWND h, Settings &state) {
    auto error = [&](const wchar_t *text) {
        SetDlgItemTextW(h, 735, text);
        SetFocus(GetDlgItem(h, 733));
        return false;
    };
    wchar_t file[MAX_PATH + 2]{};
    int n = GetDlgItemTextW(h, 733, file, MAX_PATH + 2);
    if (n < 4 || n >= MAX_PATH || file[1] != L':' || file[2] != L'\\' || wcschr(file + 2, L':'))
        return error(L"Enter a full local path or choose Browse.");
    wchar_t root[] = {file[0], L':', L'\\', 0};
    auto drive = GetDriveTypeW(root);
    if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE) return error(L"Choose a local drive.");
    bool buddies = IsDlgButtonChecked(h, 732) == BST_CHECKED;
    bool replace = IsDlgButtonChecked(h, 359) == BST_CHECKED;
    std::string data;
    if (state.saving) {
        if (lstrcmpiW(file + n - 4, L".txt")) return error(L"Use a new .txt file for this list.");
        if (!Serialize(state, buddies, data)) return error(L"Check the list size and names before saving.");
        HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE)
            return error(L"Choose a new file in a writable folder. Existing files are kept.");
        DWORD count = 0;
        bool ok = WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &count, nullptr) &&
                  count == data.size();
        CloseHandle(f);
        if (!ok) return error(L"Write failed. A partial file may remain.");
        return true;
    }
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (f == INVALID_HANDLE_VALUE) return error(L"Unable to open the selected file.");
    LARGE_INTEGER size{};
    DWORD count = 0;
    bool ok = GetFileType(f) == FILE_TYPE_DISK && GetFileSizeEx(f, &size) && size.QuadPart > 0 &&
              size.QuadPart <= static_cast<LONGLONG>(kMaxBytes);
    if (ok) {
        data.resize(static_cast<size_t>(size.QuadPart));
        ok = ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &count, nullptr) &&
             count == data.size();
    }
    CloseHandle(f);
    if (!ok || !Import(state, data, buddies, replace))
        return error(L"Choose a complete OpenAIM list using this Windows code page.");
    return true;
}

INT_PTR CALLBACK Dialog(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(h, DWLP_USER, lp);
        CheckDlgButton(h, 731, BST_CHECKED);
        CheckDlgButton(h, 732, BST_CHECKED);
        SendDlgItemMessageW(h, 733, EM_SETLIMITTEXT, MAX_PATH, 0);
        SetFocus(GetDlgItem(h, 733));
        return FALSE;
    }
    if (msg == WM_CLOSE) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    auto *state = reinterpret_cast<Settings *>(GetWindowLongPtrW(h, DWLP_USER));
    if (!state) return FALSE;
    switch (LOWORD(wp)) {
        case 359:
            SetDlgItemTextW(h, 735,
                            IsDlgButtonChecked(h, 359) == BST_CHECKED
                                ? L"Load will discard unsaved non-mobile buddies and groups."
                                : L"Existing buddies and groups will be kept.");
            return TRUE;
        case 732:
            if (GetDlgItem(h, 359)) {
                bool names = IsDlgButtonChecked(h, 732) == BST_CHECKED;
                if (!names) {
                    CheckDlgButton(h, 359, BST_UNCHECKED);
                    SetDlgItemTextW(h, 735, L"Only group names will be merged into the list.");
                } else
                    SetDlgItemTextW(h, 735, L"Existing buddies and groups will be kept.");
                EnableWindow(GetDlgItem(h, 359), names);
            }
            return TRUE;
        case 734:
            Browse(h, state->saving);
            return TRUE;
        case IDCANCEL:
            EndDialog(h, IDCANCEL);
            return TRUE;
        case IDOK:
            if (Transfer(h, *state)) EndDialog(h, IDOK);
            return TRUE;
    }
    return FALSE;
}
} // namespace

bool BuddyFileDialog(HWND owner, bool saving, std::vector<std::string> &groups,
                     std::vector<Contact> &contacts) {
    Settings settings{saving, groups, contacts};
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(saving ? 134 : 135), owner, Dialog,
                           reinterpret_cast<LPARAM>(&settings)) == IDOK;
}
} // namespace classic
