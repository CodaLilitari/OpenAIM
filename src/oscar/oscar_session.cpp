#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "oscar_session.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

namespace openaim::oscar {

namespace {
using Clock = std::chrono::steady_clock;

int remaining_ms(Clock::time_point deadline) {
    auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return left > 0 ? static_cast<int>(left) : 0;
}

#ifdef _WIN32
// A program that uses only this library has nobody else to start WinSock.
void start_native() {
    [[maybe_unused]] static const int once = [] { WSADATA wsa{}; return WSAStartup(MAKEWORD(2, 2), &wsa); }();
}
void close_native(intptr_t s) { if (s >= 0) closesocket(static_cast<SOCKET>(s)); }
int send_native(intptr_t s, const uint8_t *p, size_t n) {
    return ::send(static_cast<SOCKET>(s), reinterpret_cast<const char *>(p), static_cast<int>(n), 0);
}
int recv_native(intptr_t s, uint8_t *p, size_t n) {
    return ::recv(static_cast<SOCKET>(s), reinterpret_cast<char *>(p), static_cast<int>(n), 0);
}
bool would_block() {
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
}
void prepare_native(intptr_t s) {
    u_long on = 1;
    ioctlsocket(static_cast<SOCKET>(s), FIONBIO, &on);
    BOOL now = TRUE;
    setsockopt(static_cast<SOCKET>(s), IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&now), sizeof(now));
}
// Returns above zero when ready, zero on timeout and below zero on failure.
int wait_native(intptr_t s, bool writing, int milliseconds) {
    fd_set ready, failed;
    FD_ZERO(&ready);
    FD_ZERO(&failed);
    FD_SET(static_cast<SOCKET>(s), &ready);
    FD_SET(static_cast<SOCKET>(s), &failed);
    timeval tv{milliseconds / 1000, (milliseconds % 1000) * 1000};
    return ::select(0, writing ? nullptr : &ready, writing ? &ready : nullptr, &failed, &tv);
}
#else
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
void start_native() {}
void close_native(intptr_t s) { if (s >= 0) ::close(static_cast<int>(s)); }
int send_native(intptr_t s, const uint8_t *p, size_t n) {
    return static_cast<int>(::send(static_cast<int>(s), p, n, MSG_NOSIGNAL));
}
int recv_native(intptr_t s, uint8_t *p, size_t n) {
    return static_cast<int>(::recv(static_cast<int>(s), p, n, 0));
}
bool would_block() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR; }
void prepare_native(intptr_t s) {
    int fd = static_cast<int>(s), on = 1;
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
#ifdef SO_NOSIGPIPE
    ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));
#endif
}
int wait_native(intptr_t s, bool writing, int milliseconds) {
    pollfd p{static_cast<int>(s), static_cast<short>(writing ? POLLOUT : POLLIN), 0};
    int n = ::poll(&p, 1, milliseconds);
    return n < 0 && errno == EINTR ? 0 : n;
}
#endif

constexpr int kSlice = 100; // Longest single wait before checking for a cancelled sign-on

// Versions of each service this client speaks. Servers accept older clients, so these are the
// levels that match the packets built here.
uint16_t family_version(uint16_t family) {
    switch (family) {
        case fam::kGeneric:
        case fam::kFeedbag: return 3;
        default: return 1;
    }
}

const std::vector<uint16_t> kBosFamilies = {fam::kGeneric, fam::kLocate,  fam::kBuddy,  fam::kIcbm,
                                            fam::kPrivacy, fam::kBart, fam::kFeedbag};
} // namespace

bool parse_host_port(const std::string &spec, HostPort &out, uint16_t defaultPort) {
    if (spec.empty()) return false;
    size_t colon = spec.rfind(':');
    // A bare IPv6 address has several colons and no port.
    if (colon == std::string::npos || (spec.find(':') != colon && spec.front() != '[')) {
        out.host = spec;
        out.port = defaultPort;
        return true;
    }
    std::string host = spec.substr(0, colon), port = spec.substr(colon + 1);
    if (spec.front() == '[') {
        size_t close = spec.find(']');
        if (close == std::string::npos || close < 2) return false;
        host = spec.substr(1, close - 1);
        if (close + 1 == spec.size()) {
            out.host = host;
            out.port = defaultPort;
            return true;
        }
        if (close + 1 != colon) return false;
    }
    if (host.empty() || port.empty() || port.find_first_not_of("0123456789") != std::string::npos) return false;
    unsigned long p = std::strtoul(port.c_str(), nullptr, 10);
    if (port.size() > 5 || p == 0 || p > 65535) return false;
    out.host = host;
    out.port = static_cast<uint16_t>(p);
    return true;
}

OscarSession::~OscarSession() { close_socket(); }

void OscarSession::close_socket() {
    if (sock_ >= 0) {
        close_native(sock_);
        sock_ = -1;
    }
    connected_ = false;
    rxBuf_.clear();
}

bool OscarSession::fail(std::string &errorOut, const std::string &text) {
    errorOut = cancelled() ? "Cancelled." : text;
    close_socket();
    return false;
}

bool OscarSession::open_socket(const HostPort &hp, std::string &err) {
    close_socket();
    start_native();
    pending_.clear();
    const auto where = hp.host + ":" + std::to_string(hp.port);
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *res = nullptr;
    if (getaddrinfo(hp.host.c_str(), std::to_string(hp.port).c_str(), &hints, &res) != 0 || !res)
        return fail(err, "Could not find the server " + hp.host + ".");
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs_);
    bool ok = false;
    for (auto *a = res; a && !ok && !cancelled() && remaining_ms(deadline); a = a->ai_next) {
        auto fd = static_cast<intptr_t>(::socket(a->ai_family, a->ai_socktype, a->ai_protocol));
        if (fd < 0) continue;
        prepare_native(fd);
#ifdef _WIN32
        int n = ::connect(static_cast<SOCKET>(fd), a->ai_addr, static_cast<int>(a->ai_addrlen));
#else
        int n = ::connect(static_cast<int>(fd), a->ai_addr, a->ai_addrlen);
#endif
        ok = n == 0;
        if (!ok && would_block()) {
            int ready = 0;
            while (!ready && !cancelled() && remaining_ms(deadline))
                ready = wait_native(fd, true, std::min(kSlice, remaining_ms(deadline)));
            int problem = 0;
            socklen_t size = sizeof(problem);
#ifdef _WIN32
            getsockopt(static_cast<SOCKET>(fd), SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&problem), &size);
#else
            getsockopt(static_cast<int>(fd), SOL_SOCKET, SO_ERROR, &problem, &size);
#endif
            ok = ready > 0 && problem == 0;
        }
        if (ok) sock_ = fd;
        else close_native(fd);
    }
    freeaddrinfo(res);
    if (!ok || cancelled()) return fail(err, "Could not connect to " + where + ".");
    connected_ = true;
    signoffCode_ = 0;
    nextSeq_ = 1;
    return true;
}

bool OscarSession::send_flap(uint8_t channel, const std::vector<uint8_t> &payload) {
    // The length field is 16 bits. Never let a long payload wrap and desynchronize the stream.
    if (!connected_ || payload.size() > 0xFFFF) return false;
    auto raw = encode_flap({channel, nextSeq_++, payload});
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs_);
    size_t off = 0;
    while (off < raw.size()) {
        int n = send_native(sock_, raw.data() + off, raw.size() - off);
        if (n > 0) {
            off += static_cast<size_t>(n);
            continue;
        }
        if (n == 0 || !would_block() || !remaining_ms(deadline) || cancelled()) {
            close_socket(); // A partial frame cannot be repaired.
            return false;
        }
        wait_native(sock_, true, kSlice);
    }
    return true;
}

PollResult OscarSession::poll_flap(FlapFrame &out, int milliseconds) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(milliseconds);
    while (true) {
        if (size_t consumed = decode_flap(rxBuf_.data(), rxBuf_.size(), out)) {
            rxBuf_.erase(rxBuf_.begin(), rxBuf_.begin() + static_cast<ptrdiff_t>(consumed));
            return PollResult::Packet;
        }
        // Without its marker byte the stream cannot be followed any further.
        if (!connected_ || (!rxBuf_.empty() && rxBuf_[0] != kFlapSentinel)) {
            close_socket();
            return PollResult::Closed;
        }
        if (cancelled()) return PollResult::Idle;
        int left = remaining_ms(deadline);
        int ready = wait_native(sock_, false, std::min(left, kSlice));
        if (ready > 0) {
            uint8_t tmp[4096];
            int n = recv_native(sock_, tmp, sizeof(tmp));
            if (n > 0) {
                rxBuf_.insert(rxBuf_.end(), tmp, tmp + n);
                continue;
            }
            if (n < 0 && would_block()) continue;
        }
        if (ready) {
            close_socket();
            return PollResult::Closed;
        }
        if (!left) return PollResult::Idle;
    }
}

bool OscarSession::send_snac(const SnacPacket &snac) {
    return send_flap(kFlapSnacData, encode_snac(snac));
}

bool OscarSession::send_keepalive() { return send_flap(kFlapKeepAlive, {}); }

PollResult OscarSession::poll_snac(SnacPacket &out, int milliseconds) {
    if (!pending_.empty()) {
        out = std::move(pending_.front());
        pending_.pop_front();
        return PollResult::Packet;
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(milliseconds);
    while (true) {
        FlapFrame f{};
        auto result = poll_flap(f, remaining_ms(deadline));
        if (result != PollResult::Packet) return result;
        if (f.channel == kFlapSignoff) {
            if (auto reason = find_tlv(parse_tlvs(f.payload.data(), f.payload.size()), 0x0009))
                signoffCode_ = reason->value.empty() ? 0 : reason->value.back();
            close_socket();
            return PollResult::Closed;
        }
        if (f.channel == kFlapSnacData && decode_snac(f.payload, out)) return PollResult::Packet;
        // Keep-alives and unknown channels need no answer.
    }
}

bool OscarSession::recv_snac(SnacPacket &out) {
    while (!cancelled()) {
        auto result = poll_snac(out, 1000);
        if (result != PollResult::Idle) return result == PollResult::Packet;
    }
    return false;
}

bool OscarSession::expect_hello(std::string &errorOut) {
    FlapFrame hello{};
    if (poll_flap(hello, timeoutMs_) != PollResult::Packet) return fail(errorOut, "The server did not answer.");
    if (hello.channel != kFlapSignon) return fail(errorOut, "This does not look like an AIM server.");
    return true;
}

// A server may send notices at any time: a welcome message, rate changes, another sign-on. Keep them
// in order for the caller and go on waiting for the one reply that is needed.
bool OscarSession::await_reply(uint16_t family, uint16_t subtype, uint32_t requestId, SnacPacket &out,
                               std::string &errorOut) {
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs_);
    while (true) {
        FlapFrame f{};
        auto result = poll_flap(f, remaining_ms(deadline));
        if (result == PollResult::Closed) return fail(errorOut, "The server closed the connection.");
        if (result == PollResult::Idle) return fail(errorOut, "The server stopped responding.");
        if (f.channel == kFlapSignoff) return fail(errorOut, "The server ended the session.");
        SnacPacket snac{};
        if (f.channel != kFlapSnacData || !decode_snac(f.payload, snac)) continue;
        uint16_t code = 0;
        if (requestId && snac.requestId == requestId && is_error(snac, &code)) {
            errorOut = snac_error_text(code); // The connection is still good.
            return false;
        }
        if (snac.family == family && snac.subtype == subtype && (!requestId || snac.requestId == requestId)) {
            out = std::move(snac);
            return true;
        }
        pending_.push_back(std::move(snac));
    }
}

bool OscarSession::request(const SnacPacket &snac, uint16_t family, uint16_t subtype, SnacPacket &reply,
                           std::string &errorOut) {
    if (!send_snac(snac)) return fail(errorOut, "The connection was lost.");
    return await_reply(family, subtype, snac.requestId, reply, errorOut);
}

namespace {
bool take_redirect(const std::vector<Tlv> &tlvs, const std::string &name, BosLoginResult &out) {
    auto host = find_tlv(tlvs, tlv::kReconnectHost);
    auto cookie = find_tlv(tlvs, tlv::kAuthCookie);
    HostPort where{};
    if (!host || !cookie || !parse_host_port(host->as_string(), where)) return false;
    auto spelling = find_tlv(tlvs, tlv::kScreenName);
    out = {spelling ? spelling->as_string() : name, where.host, where.port, cookie->value};
    return true;
}
} // namespace

bool OscarSession::login_bucp(const HostPort &authServer,
                              const std::string &screenName,
                              const std::string &password,
                              BosLoginResult &bosOut,
                              std::string &errorOut,
                              bool doubleMd5) {
    if (!open_socket(authServer, errorOut)) return false;

    // 1. Server sends FLAP Ch1 version hello (00 00 00 01); client replies with FLAP Ch1 hello
    if (!expect_hello(errorOut)) return false;
    if (answered_) answered_();
    ByteWriter hello;
    hello.u32(0x00000001u);
    if (!send_flap(kFlapSignon, hello.data())) return fail(errorOut, "The connection was lost.");

    // 2. BUCP Challenge Request (0x0017 / 0x0006) -> Challenge Reply (0x0017 / 0x0007).
    //    A server that does not know the name skips the challenge and sends the login reply at once.
    if (!send_snac(build_bucp_challenge_request(nextReqId_++, screenName)))
        return fail(errorOut, "The connection was lost.");
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs_);
    bool answered = false;
    while (true) {
        SnacPacket reply{};
        auto result = poll_snac(reply, remaining_ms(deadline));
        if (result != PollResult::Packet) return fail(errorOut, "The server did not finish checking your password.");
        if (reply.family != fam::kBucp) continue;
        if (reply.subtype == sub::kBucpChallengeReply && !answered) {
            ByteReader r(reply.payload);
            std::string key;
            if (!r.len16_str(key)) return fail(errorOut, "The server sent an unreadable challenge.");
            // 3. BUCP Login Request (0x0017 / 0x0002) -> Login Reply (0x0017 / 0x0003)
            if (!send_snac(build_bucp_login_request(nextReqId_++, screenName, key, password, doubleMd5)))
                return fail(errorOut, "The connection was lost.");
            answered = true;
        } else if (reply.subtype == sub::kBucpLoginReply) {
            auto tlvs = parse_tlvs(reply.payload.data(), reply.payload.size());
            if (auto problem = find_tlv(tlvs, tlv::kErrorCode))
                return fail(errorOut, login_error_text(problem->as_u16()));
            if (!take_redirect(tlvs, screenName, bosOut))
                return fail(errorOut, "The server accepted the password but gave no address to continue at.");
            close_socket();
            return true;
        }
    }
}

bool OscarSession::login_roast(const HostPort &authServer,
                               const std::string &screenNameOrUin,
                               const std::string &password,
                               BosLoginResult &bosOut,
                               std::string &errorOut) {
    if (!open_socket(authServer, errorOut) || !expect_hello(errorOut)) return false;
    if (answered_) answered_();
    auto signon = build_roast_signon_flap(nextSeq_, screenNameOrUin, password);
    if (!send_flap(kFlapSignon, signon.payload)) return fail(errorOut, "The connection was lost.");
    FlapFrame reply{};
    if (poll_flap(reply, timeoutMs_) != PollResult::Packet)
        return fail(errorOut, "The server did not finish checking your password.");
    if (reply.channel != kFlapSignoff) return fail(errorOut, "This does not look like an AIM server.");
    auto tlvs = parse_tlvs(reply.payload.data(), reply.payload.size());
    if (auto problem = find_tlv(tlvs, tlv::kErrorCode)) return fail(errorOut, login_error_text(problem->as_u16()));
    if (!take_redirect(tlvs, screenNameOrUin, bosOut))
        return fail(errorOut, "The server accepted the password but gave no address to continue at.");
    close_socket();
    return true;
}

// Every service starts the same way: cookie, ready notice, versions, then rate limits.
bool OscarSession::start_service(const HostPort &where, const std::vector<uint8_t> &cookie,
                                 const std::vector<uint16_t> &families, std::string &errorOut) {
    if (!open_socket(where, errorOut) || !expect_hello(errorOut)) return false;
    ByteWriter signon;
    signon.u32(0x00000001u);
    signon.tlv(tlv::kAuthCookie, cookie);
    if (!send_flap(kFlapSignon, signon.data())) return fail(errorOut, "The connection was lost.");

    SnacPacket reply{};
    if (!await_reply(fam::kGeneric, sub::kGenServerReady, 0, reply, errorOut)) return false;

    ByteWriter versions;
    for (auto family : families) {
        versions.u16(family);
        versions.u16(family_version(family));
    }
    if (!request({fam::kGeneric, sub::kGenClientVersions, 0, nextReqId_++, versions.take()}, fam::kGeneric,
                 sub::kGenHostVersions, reply, errorOut) ||
        !request({fam::kGeneric, sub::kGenRateParamsReq, 0, nextReqId_++, {}}, fam::kGeneric,
                 sub::kGenRateParamsReply, reply, errorOut))
        return false;

    // Accept the rate classes the server listed. Version 3 entries are 35 bytes each.
    ByteReader rates(reply.payload);
    ByteWriter accept;
    uint16_t count = 0, id = 0;
    if (rates.u16(count))
        for (uint16_t i = 0; i < count && rates.u16(id) && rates.skip(33); ++i) accept.u16(id);
    if (accept.data().empty())
        for (uint16_t n = 1; n <= 5; ++n) accept.u16(n);
    return send_snac({fam::kGeneric, sub::kGenRateParamsAck, 0, nextReqId_++, accept.take()}) ||
           fail(errorOut, "The connection was lost.");
}

bool OscarSession::client_ready(const std::vector<uint16_t> &families) {
    ByteWriter ready;
    for (auto family : families) {
        ready.u16(family);
        ready.u16(family_version(family));
        ready.u16(0x0110);
        ready.u16(0x0629);
    }
    return send_snac({fam::kGeneric, sub::kGenClientReady, 0, nextReqId_++, ready.take()});
}

bool OscarSession::connect_bos(const BosLoginResult &bos,
                               std::vector<FeedbagItem> &rosterOut,
                               std::string &errorOut) {
    screenName_ = bos.screenName;
    if (!start_service({bos.bosHost, bos.bosPort}, bos.authCookie, kBosFamilies, errorOut)) return false;

    // Request SSI Feedbag Roster (0x0013 / 0x0004 -> 0x0006 -> 0x0007 Use)
    SnacPacket reply{};
    if (!request({fam::kFeedbag, sub::kSsiQuery, 0, nextReqId_++, {}}, fam::kFeedbag, sub::kSsiReply, reply, errorOut))
        return fail(errorOut, errorOut);
    if (!parse_feedbag_reply_payload(reply.payload, rosterOut))
        return fail(errorOut, "The server sent an unreadable Buddy List.");
    if (!send_snac({fam::kFeedbag, sub::kSsiUse, 0, nextReqId_++, {}}))
        return fail(errorOut, "The connection was lost.");

    // Allow messages, missed-message notices and typing notices up to 8000 bytes on every channel.
    ByteWriter params;
    params.u16(0);
    params.u32(0x0000000Bu);
    params.u16(8000);
    params.u16(999);
    params.u16(999);
    params.u32(0);
    if (!send_snac({fam::kIcbm, sub::kIcbmSetParams, 0, nextReqId_++, params.take()}) || !client_ready(kBosFamilies))
        return fail(errorOut, "The connection was lost.");
    return true;
}

bool OscarSession::connect_service(OscarSession &bos, uint16_t family, const ChatRoom *room,
                                   std::string &errorOut) {
    SnacPacket reply{};
    if (!bos.request(build_service_request(bos.next_request(), family, room), fam::kGeneric,
                     sub::kGenServiceResponse, reply, errorOut))
        return false;
    BosLoginResult where{};
    if (!take_redirect(parse_tlvs(reply.payload.data(), reply.payload.size()), bos.screen_name(), where)) {
        errorOut = "The server gave no address for that service.";
        return false;
    }
    screenName_ = bos.screen_name();
    const std::vector<uint16_t> families = {fam::kGeneric, family};
    if (!start_service({where.bosHost, where.bosPort}, where.authCookie, families, errorOut)) return false;
    return client_ready(families) || fail(errorOut, "The connection was lost.");
}

bool OscarSession::send_im(const std::string &destScreenName, const std::string &htmlText) {
    return send_snac(build_icbm_send_im(nextReqId_++, nextCookie_++, destScreenName, htmlText));
}

bool OscarSession::recv_im(IcbmMessage &out) {
    SnacPacket snac{};
    while (recv_snac(snac)) {
        if (snac.family == fam::kIcbm && snac.subtype == sub::kIcbmChannelMsgCli && parse_icbm_incoming_im(snac, out))
            return true;
    }
    return false;
}

bool OscarSession::send_typing(const std::string &destScreenName, uint16_t eventType) {
    return send_snac(build_icbm_typing(nextReqId_++, nextCookie_++, destScreenName, eventType));
}

bool OscarSession::set_profile_and_away(const std::string &profileHtml, const std::string &awayHtml) {
    return send_snac(build_set_profile_and_away(nextReqId_++, profileHtml, awayHtml));
}

void OscarSession::disconnect() {
    if (connected_) send_flap(kFlapSignoff, {});
    close_socket();
}

} // namespace openaim::oscar
