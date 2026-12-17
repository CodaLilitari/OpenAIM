#pragma once
// Portable cross-platform (POSIX + WinSock2) OSCAR TCP client session.
// Supports BUCP MD5 (AIM 4.x–5.9 / open-oscar-server) and legacy ROAST (AIM 2.x / ICQ UIN).

#include <cstdint>
#include <string>
#include <vector>

#include "oscar_wire.h"

namespace openaim::oscar {

struct HostPort {
    std::string host = kOpenOscarDefaultHost;
    uint16_t port = kDefaultOscarPort;
};

bool parse_host_port(const std::string &spec, HostPort &out, uint16_t defaultPort = kDefaultOscarPort);

struct BosLoginResult {
    std::string screenName;
    std::string bosHost;
    uint16_t bosPort = kDefaultOscarPort;
    std::vector<uint8_t> authCookie;
};

class OscarSession {
public:
    OscarSession() = default;
    ~OscarSession();

    OscarSession(const OscarSession &) = delete;
    OscarSession &operator=(const OscarSession &) = delete;

    // 1. BUCP MD5 Auth (SNAC 0x0017/0x0006 -> 0x0007 -> 0x0002 -> 0x0003) -> BOS Redirect
    bool login_bucp(const HostPort &authServer,
                    const std::string &screenName,
                    const std::string &password,
                    BosLoginResult &bosOut,
                    std::string &errorOut,
                    bool doubleMd5 = true);

    // 2. Legacy ROAST Auth (FLAP Ch1 XOR — AIM 2.x & classic ICQ UIN) -> BOS Redirect
    bool login_roast(const HostPort &authServer,
                     const std::string &screenNameOrUin,
                     const std::string &password,
                     BosLoginResult &bosOut,
                     std::string &errorOut);

    // 3. Connect to BOS with authCookie and complete Ready handshake + SSI Feedbag roster pull
    bool connect_bos(const BosLoginResult &bos,
                     std::vector<FeedbagItem> &rosterOut,
                     std::string &errorOut);

    bool send_snac(const SnacPacket &snac);
    bool recv_snac(SnacPacket &out);
    bool send_im(const std::string &destScreenName, const std::string &htmlText);
    bool recv_im(IcbmMessage &out);
    bool send_typing(const std::string &destScreenName, uint16_t eventType);
    bool set_profile_and_away(const std::string &profileHtml, const std::string &awayHtml);
    void disconnect();

    bool is_connected() const { return connected_; }
    const std::string &screen_name() const { return screenName_; }

private:
    bool open_socket(const HostPort &hp, std::string &err);
    void close_socket();
    bool send_flap(uint8_t channel, const std::vector<uint8_t> &payload);
    bool recv_flap(FlapFrame &out);

    intptr_t sock_ = -1;
    bool connected_ = false;
    uint16_t nextSeq_ = 1;
    uint32_t nextReqId_ = 1;
    uint64_t nextCookie_ = 0x41494D3539000001ULL;
    std::string screenName_;
    std::vector<uint8_t> rxBuf_;
};

} // namespace openaim::oscar
