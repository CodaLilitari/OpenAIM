#pragma once

#include <string>
#include <optional>
#include <vector>

#include "oscar_wire.h"

// Only display data crosses this boundary. The preview cannot initiate a
// connection, submit a password or change the loopback demo's settings.
struct Desktop {
    std::string myScreenName = "Vespera";
    std::string idleStatus = "idlemon.dll unavailable";
    std::string protoStatus = "proto.ocm unavailable";
    std::vector<openaim::oscar::FeedbagItem> roster;
    std::vector<std::string> imLines;
    std::vector<std::string> chatLines;
    std::optional<std::wstring> artPath;
    bool chooseArtwork = false;
    bool openSignOn = false;
    bool openChat = false;
    bool openIm = false;
};

int RunDesktop(Desktop &data, int show);
