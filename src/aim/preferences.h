#pragma once
#include <windows.h>
#include <map>
#include <string>

namespace classic {
// Resource and control numbers from the English AIM 5.9.3861 preferences.
enum class Page { Buddies = 277, Messages = 288, Privacy = 292, SignOn = 293 };
enum class ContactRule { Everyone = 239, Buddies = 240, Nobody = 241, Block = 242, Allow = 243 };

using Names = std::map<std::string, std::string>; // normalized screen name -> display spelling
struct Preferences {
    ContactRule rule = ContactRule::Everyone;
    Names allowed, blocked;
    bool multiline = false, tab = false, timestamps = false, alphabetic = false;
    bool showIdle = true, showTyping = true; // What other people may see. Needs a server.
    std::string face = "Tahoma";
    int points = 9;

    bool operator==(const Preferences &other) const;
    bool permits(const std::string &key, bool buddy) const;
};

std::string PeerKey(std::string name);
HFONT RosterFont(HWND hwnd, const Preferences &prefs, bool bold = false, bool italic = false);

// The live settings belong to the signed-on desktop. Only Apply and OK replace them.
// An empty name means nobody is signed on. The server's own settings are available while online.
void EditOptions(HWND owner, Page start, const std::string &me, bool online, const Preferences &live,
                 void (*apply)(const Preferences &));
} // namespace classic
