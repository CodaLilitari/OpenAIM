#pragma once
// Portable cross-platform (POSIX + WinSock2) OSCAR TCP client session.
// Supports BUCP MD5 (AIM 4.x–5.9 / open-oscar-server) and legacy ROAST (AIM 2.x / ICQ UIN).

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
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

enum class PollResult { Packet, Idle, Closed };

class OscarSession {
public:
    OscarSession() = default;
    ~OscarSession();

    OscarSession(const OscarSession &) = delete;
    OscarSession &operator=(const OscarSession &) = delete;

    // How long to wait for a connection or an expected reply before giving up.
    void set_timeout(int milliseconds) { timeoutMs_ = milliseconds; }
    // Checked several times a second during every wait, so another thread can abandon a sign-on.
    void set_cancel(const std::atomic<bool> *flag) { cancel_ = flag; }
    // Called when the sign-on server has answered, just before the password check starts.
    void set_answered(std::function<void()> hook) { answered_ = std::move(hook); }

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

    // Ask a connected BOS session for another service, then complete that service's handshake here.
    // Chat navigation and each chat room run on their own connections.
    bool connect_service(OscarSession &bos, uint16_t family, const ChatRoom *room, std::string &errorOut);

    // Each request gets its own number. The server repeats it in the reply.
    uint32_t next_request() { return nextReqId_++; }
    uint64_t next_cookie() { return nextCookie_++; }

    // Send a request and wait for its reply. Everything else that arrives is kept for poll_snac().
    bool request(const SnacPacket &snac, uint16_t family, uint16_t subtype, SnacPacket &reply,
                 std::string &errorOut);

    bool send_snac(const SnacPacket &snac);
    // Wait up to the given time for one packet, oldest first.
    PollResult poll_snac(SnacPacket &out, int milliseconds);
    // Wait for the next packet with no time limit. False when the connection ends.
    bool recv_snac(SnacPacket &out);
    bool send_keepalive();
    bool send_im(const std::string &destScreenName, const std::string &htmlText);
    bool recv_im(IcbmMessage &out);
    bool send_typing(const std::string &destScreenName, uint16_t eventType);
    bool set_profile_and_away(const std::string &profileHtml, const std::string &awayHtml);
    void disconnect();

    bool is_connected() const { return connected_; }
    const std::string &screen_name() const { return screenName_; }
    // Why the server ended the session: 1 for a sign-on elsewhere, 2 for a deleted account, 0 if unknown.
    uint16_t signoff_code() const { return signoffCode_; }

private:
    bool open_socket(const HostPort &hp, std::string &err);
    void close_socket();
    bool cancelled() const { return cancel_ && cancel_->load(); }
    bool fail(std::string &errorOut, const std::string &text);
    bool send_flap(uint8_t channel, const std::vector<uint8_t> &payload);
    PollResult poll_flap(FlapFrame &out, int milliseconds);
    bool expect_hello(std::string &errorOut);
    bool await_reply(uint16_t family, uint16_t subtype, uint32_t requestId, SnacPacket &out,
                     std::string &errorOut);
    bool start_service(const HostPort &where, const std::vector<uint8_t> &cookie,
                       const std::vector<uint16_t> &families, std::string &errorOut);
    bool client_ready(const std::vector<uint16_t> &families);

    intptr_t sock_ = -1;
    bool connected_ = false;
    int timeoutMs_ = 20000;
    const std::atomic<bool> *cancel_ = nullptr;
    std::function<void()> answered_;
    uint16_t signoffCode_ = 0;
    uint16_t nextSeq_ = 1;
    uint32_t nextReqId_ = 1;
    uint64_t nextCookie_ = 0x41494D3539000001ULL;
    std::string screenName_;
    std::vector<uint8_t> rxBuf_;
    std::deque<SnacPacket> pending_;
};

} // namespace openaim::oscar
