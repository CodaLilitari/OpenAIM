#pragma once
#include <windows.h>
#include <functional>
#include <string>
#include <vector>

#include "aim_html.h"

namespace classic {
// Dialog 148. Returns false when cancelled. The message is AIM HTML.
bool EditAwayMessage(HWND owner, std::string &html);

// Dialog 147, shown for as long as the away message is up. Only one exists at a time.
HWND ShowAwayMessage(const std::string &html, HICON icon, std::function<void()> back,
                     std::function<void(const std::string &)> open);
void AwayMessageReceived(HWND window, const std::string &name);

// Dialog 173.
struct RoomChoice {
    std::string name;
    int exchange = 4;
};
bool AskForRoom(HWND owner, RoomChoice &choice);

// Dialog 202. Stays open beside the other windows until it is closed.
void ShowUserInfo(const std::string &name, const std::vector<openaim::oscar::TextRun> &text, HICON icon);

// Dialog 157. A problem or notice from the server. It never waits for an answer, so messages keep
// arriving and the keyboard keeps working in the other windows.
void ShowAlert(const std::string &title, const std::string &text);
} // namespace classic
