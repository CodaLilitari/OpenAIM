#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace classic {
struct Contact {
    std::string name, group;
    bool online = true;
    bool away = false;
    std::string mobile{};
    bool idle = false;
};

// Dialogs 134 and 135 implement explicit local export and import only.
bool BuddyFileDialog(HWND owner, bool saving, std::vector<std::string> &groups,
                     std::vector<Contact> &contacts);
} // namespace classic
