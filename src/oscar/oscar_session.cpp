#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "oscar_session.h"

#include <cstdlib>
#include <cstring>

namespace openaim::oscar {

namespace {
#ifdef _WIN32
inline void close_native(intptr_t s) { if (s >= 0) closesocket(static_cast<SOCKET>(s)); }
inline int send_native(intptr_t s, const uint8_t *p, size_t n) {
    return ::send(static_cast<SOCKET>(s), reinterpret_cast<const char *>(p), static_cast<int>(n), 0);
}
inline int recv_native(intptr_t s, uint8_t *p, size_t n) {
    return ::recv(static_cast<SOCKET>(s), reinterpret_cast<char *>(p), static_cast<int>(n), 0);
}
#else
inline void close_native(intptr_t s) { if (s >= 0) ::close(static_cast<int>(s)); }
inline int send_native(intptr_t s, const uint8_t *p, size_t n) {
    return static_cast<int>(::send(static_cast<int>(s), p, n, 0));
}
inline int recv_native(intptr_t s, uint8_t *p, size_t n) {
    return static_cast<int>(::recv(static_cast<int>(s), p, n, 0));
}
#endif
} // namespace

bool parse_host_port(const std::string &spec, HostPort &out, uint16_t defaultPort) {
    if (spec.empty()) return false;
    size_t colon = spec.rfind(':');
    if (colon == std::string::npos) {
        out.host = spec;
        out.port = defaultPort;
        return true;
    }
    out.host = spec.substr(0, colon);
    std::string ps = spec.substr(colon + 1);
    if (out.host.empty() || ps.empty()) return false;
    char *end = nullptr;
    unsigned long p = std::strtoul(ps.c_str(), &end, 10);
    if (!end || *end != '\0' || p == 0 || p > 65535) return false;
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

bool OscarSession::open_socket(const HostPort &hp, std::string &err) {
    close_socket();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo *res = nullptr;
    std::string portStr = std::to_string(hp.port);
    if (getaddrinfo(hp.host.c_str(), portStr.c_str(), &hints, &res) != 0 || !res) {
        err = "Failed to resolve " + hp.host + ":" + portStr;
        return false;
    }
    intptr_t fd = static_cast<intptr_t>(::socket(res->ai_family, res->ai_socktype, res->ai_protocol));
    if (fd < 0) {
        freeaddrinfo(res);
        err = "socket() failed";
        return false;
    }
    if (::connect(static_cast<int>(fd), res->ai_addr, static_cast<int>(res->ai_addrlen)) != 0) {
        close_native(fd);
        freeaddrinfo(res);
        err = "connect() failed to " + hp.host + ":" + portStr;
        return false;
    }
    freeaddrinfo(res);
    sock_ = fd;
    connected_ = true;
    nextSeq_ = 1;
    return true;
}

bool OscarSession::send_flap(uint8_t channel, const std::vector<uint8_t> &payload) {
    if (!connected_) return false;
    auto raw = encode_flap({channel, nextSeq_++, payload});
    size_t off = 0;
    while (off < raw.size()) {
        int n = send_native(sock_, raw.data() + off, raw.size() - off);
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

bool OscarSession::recv_flap(FlapFrame &out) {
    uint8_t tmp[4096];
    while (true) {
        size_t consumed = decode_flap(rxBuf_.data(), rxBuf_.size(), out);
        if (consumed > 0) {
            rxBuf_.erase(rxBuf_.begin(), rxBuf_.begin() + static_cast<ptrdiff_t>(consumed));
            return true;
        }
        int r = recv_native(sock_, tmp, sizeof(tmp));
        if (r <= 0) return false;
        rxBuf_.insert(rxBuf_.end(), tmp, tmp + r);
    }
}

bool OscarSession::send_snac(const SnacPacket &snac) {
    return send_flap(kFlapSnacData, encode_snac(snac));
}

bool OscarSession::recv_snac(SnacPacket &out) {
    FlapFrame f{};
    while (recv_flap(f)) {
        if (f.channel == kFlapSnacData) return decode_snac(f.payload, out);
        if (f.channel == kFlapSignoff) return false;
    }
    return false;
}

bool OscarSession::login_bucp(const HostPort &authServer,
                              const std::string &screenName,
                              const std::string &password,
                              BosLoginResult &bosOut,
                              std::string &errorOut,
                              bool doubleMd5) {
    if (!open_socket(authServer, errorOut)) return false;

    // 1. Server sends FLAP Ch1 version hello (00 00 00 01); client replies with FLAP Ch1 hello
    FlapFrame srvHello{};
    if (!recv_flap(srvHello) || srvHello.channel != kFlapSignon) {
        errorOut = "Expected FLAP Ch1 server hello";
        close_socket();
        return false;
    }
    ByteWriter cliHello;
    cliHello.u32(0x00000001u);
    if (!send_flap(kFlapSignon, cliHello.data())) {
        errorOut = "Failed to send FLAP Ch1 hello";
        close_socket();
        return false;
    }

    // 2. BUCP Challenge Request (0x0017 / 0x0006) -> Challenge Reply (0x0017 / 0x0007)
    if (!send_snac(build_bucp_challenge_request(nextReqId_++, screenName))) {
        errorOut = "Failed to send BUCP challenge request";
        close_socket();
        return false;
    }
    SnacPacket chResp{};
    if (!recv_snac(chResp) || chResp.family != fam::kBucp || chResp.subtype != sub::kBucpChallengeReply) {
        errorOut = "Expected BUCP challenge reply (0x0017/0x0007)";
        close_socket();
        return false;
    }
    ByteReader cr(chResp.payload);
    std::string authKey;
    if (!cr.len16_str(authKey)) {
        errorOut = "Malformed BUCP auth key";
        close_socket();
        return false;
    }

    // 3. BUCP Login Request (0x0017 / 0x0002) -> Login Reply (0x0017 / 0x0003)
    if (!send_snac(build_bucp_login_request(nextReqId_++, screenName, authKey, password, doubleMd5))) {
        errorOut = "Failed to send BUCP login request";
        close_socket();
        return false;
    }
    SnacPacket loginResp{};
    if (!recv_snac(loginResp) || loginResp.family != fam::kBucp || loginResp.subtype != sub::kBucpLoginReply) {
        errorOut = "Expected BUCP login reply (0x0017/0x0003)";
        close_socket();
        return false;
    }

    auto tlvs = parse_tlvs(loginResp.payload.data(), loginResp.payload.size());
    if (auto errTlv = find_tlv(tlvs, tlv::kErrorCode)) {
        errorOut = "OSCAR login error code " + std::to_string(errTlv->as_u16());
        close_socket();
        return false;
    }
    auto hostTlv   = find_tlv(tlvs, tlv::kReconnectHost);
    auto cookieTlv = find_tlv(tlvs, tlv::kAuthCookie);
    if (!hostTlv || !cookieTlv) {
        errorOut = "Missing BOS host or auth cookie TLV";
        close_socket();
        return false;
    }

    HostPort bosHp{};
    parse_host_port(hostTlv->as_string(), bosHp, kDefaultOscarPort);
    bosOut.screenName = find_tlv(tlvs, tlv::kScreenName) ? find_tlv(tlvs, tlv::kScreenName)->as_string() : screenName;
    bosOut.bosHost    = bosHp.host;
    bosOut.bosPort    = bosHp.port;
    bosOut.authCookie = cookieTlv->value;
    close_socket();
    return true;
}

bool OscarSession::login_roast(const HostPort &authServer,
                               const std::string &screenNameOrUin,
                               const std::string &password,
                               BosLoginResult &bosOut,
                               std::string &errorOut) {
    if (!open_socket(authServer, errorOut)) return false;

    FlapFrame srvHello{};
    if (!recv_flap(srvHello) || srvHello.channel != kFlapSignon) {
        errorOut = "Expected FLAP Ch1 hello for ROAST login";
        close_socket();
        return false;
    }
    auto signon = build_roast_signon_flap(nextSeq_++, screenNameOrUin, password);
    if (!send_flap(kFlapSignon, signon.payload)) {
        errorOut = "Failed to send ROAST signon frame";
        close_socket();
        return false;
    }
    FlapFrame reply{};
    if (!recv_flap(reply) || reply.channel != kFlapSignoff) {
        errorOut = "Expected FLAP Ch4 BOS redirect after ROAST login";
        close_socket();
        return false;
    }
    auto tlvs = parse_tlvs(reply.payload.data(), reply.payload.size());
    auto hostTlv   = find_tlv(tlvs, tlv::kReconnectHost);
    auto cookieTlv = find_tlv(tlvs, tlv::kAuthCookie);
    if (!hostTlv || !cookieTlv) {
        errorOut = "ROAST login rejected (missing BOS host/cookie)";
        close_socket();
        return false;
    }
    HostPort bosHp{};
    parse_host_port(hostTlv->as_string(), bosHp, kDefaultOscarPort);
    bosOut.screenName = find_tlv(tlvs, tlv::kScreenName) ? find_tlv(tlvs, tlv::kScreenName)->as_string() : screenNameOrUin;
    bosOut.bosHost    = bosHp.host;
    bosOut.bosPort    = bosHp.port;
    bosOut.authCookie = cookieTlv->value;
    close_socket();
    return true;
}

bool OscarSession::connect_bos(const BosLoginResult &bos,
                               std::vector<FeedbagItem> &rosterOut,
                               std::string &errorOut) {
    if (!open_socket({bos.bosHost, bos.bosPort}, errorOut)) return false;
    screenName_ = bos.screenName;

    // 1. Expect FLAP Ch1 server hello, send FLAP Ch1 version + Auth Cookie TLV (0x0006)
    FlapFrame srvHello{};
    if (!recv_flap(srvHello) || srvHello.channel != kFlapSignon) {
        errorOut = "Expected BOS FLAP Ch1 hello";
        close_socket();
        return false;
    }
    ByteWriter cookieSignon;
    cookieSignon.u32(0x00000001u);
    cookieSignon.tlv(tlv::kAuthCookie, bos.authCookie);
    if (!send_flap(kFlapSignon, cookieSignon.data())) {
        errorOut = "Failed to send BOS auth cookie";
        close_socket();
        return false;
    }

    // 2. Expect Generic Server Ready (0x0001 / 0x0003)
    SnacPacket pkt{};
    if (!recv_snac(pkt) || pkt.family != fam::kGeneric || pkt.subtype != sub::kGenServerReady) {
        errorOut = "Expected BOS Server Ready (0x0001/0x0003)";
        close_socket();
        return false;
    }

    // 3. Send Client Versions (0x0001 / 0x0017), expect Host Versions (0x0001 / 0x0018)
    ByteWriter vers;
    const uint16_t pairs[][2] = {
        {fam::kGeneric, 3}, {fam::kLocate, 1}, {fam::kBuddy, 1},
        {fam::kIcbm, 1}, {fam::kPrivacy, 1}, {fam::kBart, 1}, {fam::kFeedbag, 3}
    };
    for (auto &pr : pairs) { vers.u16(pr[0]); vers.u16(pr[1]); }
    send_snac({fam::kGeneric, sub::kGenClientVersions, 0, nextReqId_++, vers.take()});
    if (!recv_snac(pkt) || pkt.family != fam::kGeneric) {
        errorOut = "Expected BOS Host Versions";
        close_socket();
        return false;
    }

    // 4. Rate params exchange (0x0001 / 0x0006 -> 0x0007 -> 0x0008)
    send_snac({fam::kGeneric, sub::kGenRateParamsReq, 0, nextReqId_++, {}});
    if (!recv_snac(pkt) || pkt.family != fam::kGeneric || pkt.subtype != sub::kGenRateParamsReply) {
        errorOut = "Expected Rate Params Reply";
        close_socket();
        return false;
    }
    ByteWriter rateAck;
    for (uint16_t grp = 1; grp <= 5; ++grp) rateAck.u16(grp);
    send_snac({fam::kGeneric, sub::kGenRateParamsAck, 0, nextReqId_++, rateAck.take()});

    // 5. Request SSI Feedbag Roster (0x0013 / 0x0004 -> 0x0006 -> 0x0007 Use)
    send_snac({fam::kFeedbag, sub::kSsiQuery, 0, nextReqId_++, {}});
    if (!recv_snac(pkt) || pkt.family != fam::kFeedbag || pkt.subtype != sub::kSsiReply) {
        errorOut = "Expected SSI Feedbag Reply (0x0013/0x0006)";
        close_socket();
        return false;
    }
    parse_feedbag_reply_payload(pkt.payload, rosterOut);
    send_snac({fam::kFeedbag, sub::kSsiUse, 0, nextReqId_++, {}});

    // 6. Client Ready (0x0001 / 0x0002)
    ByteWriter ready;
    for (auto &pr : pairs) {
        ready.u16(pr[0]); ready.u16(pr[1]); ready.u16(0x0110); ready.u16(0x0629);
    }
    send_snac({fam::kGeneric, sub::kGenClientReady, 0, nextReqId_++, ready.take()});
    return true;
}

bool OscarSession::send_im(const std::string &destScreenName, const std::string &htmlText) {
    return send_snac(build_icbm_send_im(nextReqId_++, nextCookie_++, destScreenName, htmlText));
}

bool OscarSession::recv_im(IcbmMessage &out) {
    SnacPacket snac{};
    while (recv_snac(snac)) {
        if (snac.family == fam::kIcbm && snac.subtype == sub::kIcbmChannelMsgCli) {
            return parse_icbm_incoming_im(snac, out);
        }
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
    if (connected_) {
        send_flap(kFlapSignoff, {});
    }
    close_socket();
}

} // namespace openaim::oscar
