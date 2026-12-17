// Portable OpenAIM OSCAR CLI client (compatible with mk6i/open-oscar-server & AIM/ICQ OSCAR)
#include <iostream>
#include <string>
#include <vector>

#include "oscar_session.h"

int main(int argc, char **argv) {
    if (argc < 4) {
        std::cout << "Usage: openaim_cli <host:port> <screenname_or_uin> <password> [--roast]\n"
                  << "Example (open-oscar-server): openaim_cli 127.0.0.1:5190 Vespera secret\n";
        return 1;
    }

    openaim::oscar::HostPort hp{};
    if (!openaim::oscar::parse_host_port(argv[1], hp)) {
        std::cerr << "Invalid host:port: " << argv[1] << "\n";
        return 1;
    }
    bool useRoast = (argc >= 5 && std::string(argv[4]) == "--roast");

    openaim::oscar::OscarSession sess;
    openaim::oscar::BosLoginResult bos{};
    std::string err;
    bool ok = useRoast
        ? sess.login_roast(hp, argv[2], argv[3], bos, err)
        : sess.login_bucp(hp, argv[2], argv[3], bos, err);
    if (!ok) {
        std::cerr << "[Auth Failed] " << err << "\n";
        return 2;
    }
    std::cout << "[Auth OK] ScreenName=" << bos.screenName
              << " BOS=" << bos.bosHost << ":" << bos.bosPort
              << " Cookie=" << bos.authCookie.size() << " B\n";

    std::vector<openaim::oscar::FeedbagItem> roster;
    if (!sess.connect_bos(bos, roster, err)) {
        std::cerr << "[BOS Failed] " << err << "\n";
        return 3;
    }
    std::cout << "[BOS Online] Loaded " << roster.size() << " Feedbag items.\n";
    for (const auto &it : roster) {
        std::cout << "  type=" << it.type << " group=" << it.groupId << " name=" << it.name << "\n";
    }
    sess.disconnect();
    return 0;
}
