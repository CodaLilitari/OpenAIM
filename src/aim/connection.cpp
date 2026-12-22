#include "connection.h"
#include <algorithm>
#include <cstring>
#include <optional>

namespace classic {
namespace {
constexpr wchar_t kKey[] = L"Software\\CodaLilitari\\ClassicClients\\OpenAIM-5.9.3861";
constexpr wchar_t kServer[] = L"Server", kName[] = L"ScreenName";
std::optional<Connection> current;
std::string own; // Who signed on in this window. Another client may save another name meanwhile.

// Both values are plain ASCII. Anything else did not come from OpenAIM.
std::string ReadValue(const wchar_t *name) {
    wchar_t text[300]{};
    DWORD bytes = sizeof(text) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, text, &bytes) != ERROR_SUCCESS) return {};
    std::string value;
    for (const wchar_t *c = text; *c; ++c) {
        if (*c < 32 || *c > 126) return {};
        value += static_cast<char>(*c);
    }
    return value;
}

// An empty value removes the entry.
bool WriteValue(const wchar_t *name, const std::string &value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    LSTATUS status;
    if (value.empty()) {
        status = RegDeleteValueW(key, name);
        if (status == ERROR_FILE_NOT_FOUND) status = ERROR_SUCCESS;
    } else {
        const std::wstring text(value.begin(), value.end());
        status = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE *>(text.c_str()),
                                static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

Connection Load() {
    Connection saved;
    openaim::oscar::HostPort where{};
    if (openaim::oscar::parse_host_port(ReadValue(kServer), where)) saved.server = where;
    return saved;
}

void Show(HWND h, const Connection &connection) {
    SetDlgItemTextA(h, 431, connection.server.host.c_str());
    SetDlgItemTextA(h, 433, std::to_string(connection.server.port).c_str());
}

INT_PTR CALLBACK Dialog(HWND h, UINT msg, WPARAM wp, LPARAM) {
    if (msg == WM_INITDIALOG) {
        SendDlgItemMessageA(h, 431, EM_SETLIMITTEXT, 253, 0);
        SendDlgItemMessageA(h, 433, EM_SETLIMITTEXT, 5, 0);
        Show(h, CurrentConnection());
        SetDlgItemTextA(h, 704, "AIM servers of this kind do not encrypt messages. Use a password you use nowhere else. "
                                "Leave Host empty for the offline preview.");
        return TRUE;
    }
    if (msg == WM_CLOSE) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    switch (LOWORD(wp)) {
        case 452:
            Show(h, Connection{});
            SetFocus(GetDlgItem(h, 431));
            return TRUE;
        case IDCANCEL:
            EndDialog(h, IDCANCEL);
            return TRUE;
        case IDOK: {
            char host[254]{}, port[6]{};
            GetDlgItemTextA(h, 431, host, sizeof(host));
            GetDlgItemTextA(h, 433, port, sizeof(port));
            std::string name(host);
            name.erase(0, name.find_first_not_of(" \t"));
            name.erase(name.find_last_not_of(" \t") + 1);
            Connection next;
            if (!name.empty()) {
                // Accept "server:port" in the first field too. Several colons mean an IPv6 address.
                const auto colons = std::count(name.begin(), name.end(), ':');
                const bool clean = std::none_of(name.begin(), name.end(), [](char c) {
                    return c <= 32 || c > 126 || std::strchr("/\\@\"", c);
                });
                auto spec = colons > 1 && name.front() != '[' ? "[" + name + "]" : name;
                if (!colons || spec.back() == ']') spec += ":" + std::string(port);
                if (!clean || !openaim::oscar::parse_host_port(spec, next.server)) {
                    MessageBoxA(h, "Enter a server name such as aim.example.com and a port from 1 to 65535.",
                                "Connection Preferences", MB_ICONINFORMATION);
                    SetFocus(GetDlgItem(h, clean && !colons ? 433 : 431));
                    return TRUE;
                }
            }
            current = next;
            if (!WriteValue(kServer, next.live() ? next.text() : ""))
                MessageBoxA(h, "The server will be used until you exit. Windows did not let OpenAIM save it.",
                            "Connection Preferences", MB_ICONWARNING);
            EndDialog(h, IDOK);
            return TRUE;
        }
    }
    return FALSE;
}
} // namespace

std::string Connection::text() const {
    const bool v6 = server.host.find(':') != std::string::npos;
    return (v6 ? "[" + server.host + "]" : server.host) + ":" + std::to_string(server.port);
}

const Connection &CurrentConnection() {
    if (!current) current = Load();
    return *current;
}

void UseConnection(const Connection &connection) { current = connection; }

std::string RememberedName() {
    auto name = own.empty() ? ReadValue(kName) : own;
    return name.size() <= 32 ? name : "";
}

void RememberName(const std::string &name) {
    own = name;
    WriteValue(kName, name);
}

bool EditConnection(HWND owner) {
    return DialogBoxParamA(GetModuleHandleA(nullptr), MAKEINTRESOURCEA(294), owner, Dialog, 0) == IDOK;
}
} // namespace classic
