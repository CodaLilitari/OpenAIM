#pragma once
#include <windows.h>
#include <string>

#include "oscar_session.h"

namespace classic {
// Where Sign On connects. With no server the client stays an offline preview.
struct Connection {
    openaim::oscar::HostPort server{"", openaim::oscar::kDefaultOscarPort};
    bool live() const { return !server.host.empty(); }
    std::string text() const;
};

// The last screen name that signed on, offered next time. Passwords are never saved.
std::string RememberedName();
void RememberName(const std::string &name);

// The saved server, unless the command line chose one for this run.
const Connection &CurrentConnection();
void UseConnection(const Connection &connection);
// Dialog 294. True when the user changed and saved the server.
bool EditConnection(HWND owner);
} // namespace classic
