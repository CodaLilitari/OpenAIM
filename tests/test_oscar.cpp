// Protocol tests that need no server. The small server below answers by packet type, as a real one does,
// and sends notices nobody asked for. Checks stay active in every build type.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "aim_html.h"
#include "live_client.h"
#include "md5.h"
#include "oscar_defs.h"
#include "oscar_session.h"
#include "oscar_wire.h"

using namespace openaim::crypto;
using namespace openaim::oscar;

#define CHECK(condition)                                                                   \
    do {                                                                                   \
        if (!(condition)) {                                                                \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);      \
            std::exit(1);                                                                  \
        }                                                                                  \
    } while (0)

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0 // macOS
#endif

namespace {

// Sockets for the small server. Windows numbers them low enough for an int, too.
#ifdef _WIN32
void close_socket(int fd) { ::closesocket(static_cast<SOCKET>(fd)); }
#else
void close_socket(int fd) { ::close(fd); }
#endif
int accept_one(int listener) { return static_cast<int>(::accept(listener, nullptr, nullptr)); }
void send_bytes(int fd, const void *data, size_t size) {
    ::send(fd, static_cast<const char *>(data), static_cast<int>(size), MSG_NOSIGNAL);
}
int receive_bytes(int fd, void *data, size_t size) {
    return static_cast<int>(::recv(fd, static_cast<char *>(data), static_cast<int>(size), 0));
}
void rest(int milliseconds) { std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds)); }

int bind_loopback(uint16_t &portOut) {
    int fd = static_cast<int>(::socket(AF_INET, SOCK_STREAM, 0));
    CHECK(fd >= 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0);
    CHECK(::listen(fd, 4) == 0);
    socklen_t len = sizeof(a);
    CHECK(::getsockname(fd, reinterpret_cast<sockaddr *>(&a), &len) == 0);
    portOut = ntohs(a.sin_port);
    return fd;
}

// The server's end of one connection.
struct Peer {
    int fd;
    uint16_t seq = 1;
    std::vector<uint8_t> rx;

    explicit Peer(int listener) : fd(accept_one(listener)) {
        CHECK(fd >= 0);
        ByteWriter hello;
        hello.u32(1);
        flap(kFlapSignon, hello.data());
    }
    ~Peer() { close_socket(fd); }
    void flap(uint8_t channel, const std::vector<uint8_t> &payload) {
        auto wire = encode_flap({channel, seq++, payload});
        // Deliver in two pieces, because a real network may split a frame anywhere.
        size_t half = wire.size() / 2;
        send_bytes(fd, wire.data(), half);
        send_bytes(fd, wire.data() + half, wire.size() - half);
    }
    void snac(uint16_t family, uint16_t subtype, uint32_t request, const std::vector<uint8_t> &payload) {
        flap(kFlapSnacData, encode_snac({family, subtype, 0, request, payload}));
    }
    bool receive(FlapFrame &out) {
        uint8_t tmp[4096];
        while (true) {
            if (size_t n = decode_flap(rx.data(), rx.size(), out)) {
                rx.erase(rx.begin(), rx.begin() + static_cast<ptrdiff_t>(n));
                return true;
            }
            const int r = receive_bytes(fd, tmp, sizeof(tmp));
            if (r <= 0) return false;
            rx.insert(rx.end(), tmp, tmp + r);
        }
    }
    bool receive(SnacPacket &out) {
        FlapFrame f{};
        while (receive(f))
            if (f.channel == kFlapSnacData) return decode_snac(f.payload, out);
        return false;
    }
};

std::vector<uint8_t> person(const std::string &name, uint16_t warning, uint16_t flags) {
    ByteWriter w;
    w.len8_str(name);
    w.u16(warning);
    w.u16(2);
    w.tlv_u16(0x0001, flags);
    w.tlv_u16(0x0004, 7);
    return w.take();
}

std::vector<uint8_t> incoming(const std::string &from, uint16_t charset, const std::vector<uint8_t> &text) {
    ByteWriter blob;
    blob.u8(5); blob.u8(1); blob.u16(1); blob.u8(1);
    blob.u8(1); blob.u8(1); blob.u16(static_cast<uint16_t>(4 + text.size()));
    blob.u16(charset); blob.u16(0); blob.bytes(text);
    ByteWriter w;
    w.u64(0x1122334455667788ULL);
    w.u16(1);
    w.bytes(person(from, 125, 0x0010));
    w.tlv(0x0002, blob.data());
    return w.take();
}

const std::string kKey = "9938615190", kPass = "OpenAIMSecret!";
const std::vector<uint8_t> kCookie = {'O', 'S', 'C', 'A', 'R', '_', '5', '9'};

void serve_auth(int listener, uint16_t bosPort) {
    Peer peer(listener);
    FlapFrame hello{};
    CHECK(peer.receive(hello) && hello.channel == kFlapSignon);
    SnacPacket snac{};
    while (peer.receive(snac)) {
        auto tlvs = parse_tlvs(snac.payload.data(), snac.payload.size());
        ByteWriter reply;
        if (snac.subtype == sub::kBucpChallengeReq) {
            if (find_tlv(tlvs, tlv::kScreenName)->as_string() == "Unknown") {
                // Real servers answer an unknown name with a login reply and never send a challenge.
                reply.tlv_str(tlv::kScreenName, "Unknown");
                reply.tlv_u16(tlv::kErrorCode, 1);
                peer.snac(fam::kBucp, sub::kBucpLoginReply, snac.requestId, reply.take());
                continue;
            }
            reply.len16_str(kKey);
            peer.snac(fam::kBucp, sub::kBucpChallengeReply, snac.requestId, reply.take());
            continue;
        }
        CHECK(snac.subtype == sub::kBucpLoginReq);
        // The digest must match the variant that TLV 0x004C announces.
        auto digest = find_tlv(tlvs, tlv::kMd5Digest);
        auto expected = oscar_bucp_md5_hash(kKey, kPass, find_tlv(tlvs, tlv::kHashedPassword).has_value());
        CHECK(digest && digest->value.size() == 16);
        if (std::memcmp(digest->value.data(), expected.data(), 16) != 0) {
            reply.tlv_u16(tlv::kErrorCode, 5);
        } else {
            reply.tlv_str(tlv::kScreenName, "Ves pera");
            reply.tlv_str(tlv::kReconnectHost, "127.0.0.1:" + std::to_string(bosPort));
            reply.tlv(tlv::kAuthCookie, kCookie);
        }
        peer.snac(fam::kBucp, sub::kBucpLoginReply, snac.requestId, reply.take());
    }
}

// Finishes the handshake with notices mixed in, then hands the connection to the test.
template <typename Then> void serve_bos(int listener, Then then) {
    Peer peer(listener);
    FlapFrame f{};
    CHECK(peer.receive(f) && f.channel == kFlapSignon);
    auto cookie = find_tlv(parse_tlvs(f.payload.data() + 4, f.payload.size() - 4), tlv::kAuthCookie);
    CHECK(cookie && cookie->value == kCookie);
    ByteWriter services;
    for (uint16_t family : {1, 2, 3, 4, 9, 0x13}) services.u16(family);
    peer.snac(fam::kGeneric, sub::kGenServerReady, 0, services.take());
    SnacPacket snac{};
    while (peer.receive(snac)) {
        if (snac.family == fam::kGeneric && snac.subtype == sub::kGenClientVersions) {
            peer.snac(fam::kGeneric, sub::kGenHostVersions, snac.requestId, snac.payload);
            // The welcome message arrives where an earlier version of this client expected rate limits.
            ByteWriter motd;
            motd.u16(4);
            motd.tlv_str(0x000B, "Welcome");
            peer.snac(fam::kGeneric, sub::kGenMotd, 0x80000000u, motd.take());
            peer.flap(kFlapKeepAlive, {});
        } else if (snac.family == fam::kGeneric && snac.subtype == sub::kGenRateParamsReq) {
            ByteWriter rates;
            rates.u16(2);
            for (uint16_t id : {1, 7}) {
                rates.u16(id);
                rates.bytes(std::vector<uint8_t>(33, 0));
            }
            peer.snac(fam::kGeneric, sub::kGenRateParamsReply, snac.requestId, rates.take());
        } else if (snac.family == fam::kGeneric && snac.subtype == sub::kGenRateParamsAck) {
            CHECK((snac.payload == std::vector<uint8_t>{0, 1, 0, 7}));
        } else if (snac.family == fam::kFeedbag && snac.subtype == sub::kSsiQuery) {
            // A buddy signs on while the list is still on its way.
            peer.snac(fam::kBuddy, sub::kBuddyArrived, 0, person("Darkahn", 100, 0x0030));
            FeedbagItem root{"", 0, 0, ssi::kGroup}, buddies{"Buddies", 1, 0, ssi::kGroup};
            root.attributes = {{ssi::kAttrOrder, {0, 2, 0, 1}}};
            buddies.attributes = {{ssi::kAttrOrder, {0, 11, 0, 10}}};
            FeedbagItem rule{"", 0, 40, ssi::kPdInfo};
            rule.attributes = {{ssi::kAttrPdMode, {4}}};
            peer.snac(fam::kFeedbag, sub::kSsiReply, snac.requestId,
                      encode_feedbag_reply_payload({root, buddies, {"Family", 2, 0, ssi::kGroup}, {"darkahn", 1, 10, ssi::kBuddy},
                                                    {"Lilitari", 1, 11, ssi::kBuddy}, {"Wren", 2, 12, ssi::kBuddy}, rule,
                                                    {"Pest", 0, 41, ssi::kDeny}}));
        } else if (snac.family == fam::kGeneric && snac.subtype == sub::kGenClientReady) {
            then(peer);
            return;
        }
    }
}

void test_crypto() {
    CHECK(md5_hex("abc") == "900150983cd24fb0d6963f7d28e17f72");
    // Binary-verified ROAST XOR table (AIM 2.x proto.ocm @ 0x11089120)
    auto roasted = oscar_roast_password("RetroAIM59!");
    CHECK(roasted.size() == 11 && roasted[0] == (static_cast<uint8_t>('R') ^ 0xF3));
    CHECK(oscar_unroast_password(roasted) == "RetroAIM59!");
    CHECK(oscar_bucp_md5_hash("2948105921", "hunter2", true) != oscar_bucp_md5_hash("2948105921", "hunter2", false));
    std::puts("[PASS] MD5, BUCP and ROAST");
}

void test_text() {
    // Plain text stays ASCII. Anything else goes out as UTF-16, including characters beyond the first plane.
    CHECK(encode_text("hello").charset == kCharsetAscii);
    const std::string words = "caf\xC3\xA9 \xE2\x98\x95 \xF0\x9F\x98\x80";
    auto wire = encode_text(words);
    CHECK(wire.charset == kCharsetUtf16 && wire.bytes.size() == 2 * 9);
    CHECK(decode_text(wire.charset, wire.bytes.data(), wire.bytes.size()) == words);
    const uint8_t latin[] = {'c', 'a', 'f', 0xE9};
    CHECK(decode_text(kCharsetLatin1, latin, 4) == "caf\xC3\xA9");
    CHECK(decode_text(kCharsetAscii, latin, 4) == "caf\xC3\xA9");
    const std::string utf8 = "caf\xC3\xA9"; // Sent by some clients with the ASCII label
    CHECK(decode_text(kCharsetAscii, reinterpret_cast<const uint8_t *>(utf8.data()), utf8.size()) == utf8);
    const uint8_t broken[] = {0xD8, 0x00, 0x00, 0x41, 0x00};
    CHECK(decode_text(kCharsetUtf16, broken, 5) == "\xEF\xBF\xBD" "A");
    CHECK(encode_text("\xFF").bytes == (std::vector<uint8_t>{0xFF, 0xFD}));
    std::puts("[PASS] Text in every charset");
}

void test_html() {
    auto runs = parse_aim_html("<HTML><BODY BGCOLOR=\"#ffffff\"><FONT FACE=\"Arial\" SIZE=4 COLOR=\"#0000FF\">Hi &amp; <B>bold <I>both</B> after</FONT>"
                               "<BR>next\r\nline</BODY></HTML>");
    CHECK(aim_html_to_text("<html>a<br>b &lt;c&gt; &#9749;&nbsp;</html>") == "a\nb <c> \xE2\x98\x95 ");
    CHECK(runs.size() == 5 && runs[0].text == "Hi & " && runs[0].style.color == 0x0000FF && runs[0].style.size == 4);
    CHECK(runs[1].style.bold && !runs[1].style.italic && runs[2].style.bold && runs[2].style.italic);
    CHECK(runs[3].text == " after" && !runs[3].style.bold && runs[4].text == "\nnext line" && runs[4].style == TextStyle{});
    // Text that only looks like markup, and plain text with real line breaks.
    CHECK(aim_html_to_text("1 < 2 <3 a&b &bogus; x <unfinished") == "1 < 2 <3 a&b &bogus; x <unfinished");
    CHECK(aim_html_to_text("one\r\ntwo\nthree") == "one\ntwo\nthree");
    CHECK(aim_html_to_text("a<!-- AIM_CBegin --><script>x</script>b<P>c") == "axb\nc");
    // Only harmless addresses become links.
    CHECK(parse_aim_html("<A HREF=\"https://example.com/?a=1&amp;b=2\">x</A>")[0].style.link == "https://example.com/?a=1&b=2");
    CHECK(parse_aim_html("<A HREF='javascript:alert(1)'>x</A>")[0].style.link.empty());
    CHECK(parse_aim_html("<A HREF=\"file:///c:/x.exe\">x</A>")[0].style.link.empty());
    TextStyle style;
    style.bold = style.underline = true;
    style.color = 0x12ABEF;
    style.background = 0xFFF972;
    style.size = 5;
    style.link = "http://example.com/?q=\"a\"&b";
    std::vector<TextRun> original = {{"<tag> & \"text\"\nline\ttab ", {}}, {"styled \xE2\x98\x95", style}};
    auto again = parse_aim_html(to_aim_html(original));
    original[1].style.link = "http://example.com/?q=%22a%22&b";
    CHECK(again.size() == 2 && again[0].text == original[0].text && again[1].text == original[1].text && again[1].style == original[1].style);
    std::string deep;
    for (int i = 0; i < 5000; ++i) deep += "<B><FONT SIZE=1>";
    CHECK(aim_html_to_text(deep + "x") == "x");
    CHECK(fill_marks("Hi %n, 100% off %", "A<b>") == "Hi A&lt;b&gt;, 100% off %");
    CHECK(fill_marks("%d %t", "x").find('%') == std::string::npos);
    std::puts("[PASS] AIM HTML");
}

void test_codecs() {
    AimUri uri{};
    CHECK(parse_aim_uri("aim:goim?screenname=Darkahn&message=Hello+AIM+5.9%21", uri));
    CHECK(uri.action == "goim" && uri.screenName == "Darkahn" && uri.message == "Hello AIM 5.9!");
    CHECK(normalize_screen_name("  Dark ahn  ") == "darkahn");

    for (const std::string line : {"Welcome to RetroAIM!", "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"}) {
        std::string sender, text;
        CHECK(parse_chat_incoming_msg(build_chat_send_msg(42, 7, line), sender, text) && text == line);
    }
    SnacPacket room{fam::kChatNav, sub::kNavInfo, 0, 1, {}};
    ByteWriter info, outer;
    info.u16(4); info.len8_str("4-0-check"); info.u16(0); info.u8(2); info.u16(1); info.tlv_str(0x00D3, "check");
    outer.tlv(0x0004, info.data());
    room.payload = outer.take();
    ChatRoom where{};
    CHECK(parse_chat_room_reply(room, where) && where.cookie == "4-0-check" && where.name == "check" && where.exchange == 4);
    room.payload.resize(room.payload.size() - 12);
    CHECK(!parse_chat_room_reply(room, where));

    // List attributes this client does not use must survive an edit.
    FeedbagItem item{"Darkahn", 1, 10, ssi::kBuddy};
    item.attributes = {{0x0131, {'D'}}, {0x013C, {}}};
    std::vector<FeedbagItem> items;
    CHECK(parse_feedbag_items(encode_feedbag_items({item, {"Buddies", 1, 0, ssi::kGroup}}), items) && items.size() == 2);
    CHECK(items[0].attributes.size() == 2 && items[0].attributes[0].as_string() == "D" && items[1].name == "Buddies");
    auto cut = encode_feedbag_items({item});
    cut.pop_back();
    CHECK(!parse_feedbag_items(cut, items));

    HostPort hp{};
    CHECK(parse_host_port("aim.example.com", hp) && hp.host == "aim.example.com" && hp.port == 5190);
    CHECK(parse_host_port("10.0.0.5:9898", hp) && hp.host == "10.0.0.5" && hp.port == 9898);
    CHECK(parse_host_port("[::1]:5191", hp) && hp.host == "::1" && hp.port == 5191);
    CHECK(parse_host_port("::1", hp) && hp.host == "::1" && hp.port == 5190);
    for (const char *bad : {"", ":5190", "host:", "host:0", "host:70000", "host:12x", "host:-1", "[::1"}) CHECK(!parse_host_port(bad, hp));
    std::puts("[PASS] aim: addresses, chat, list items and server addresses");
}

void test_session() {
    uint16_t authPort = 0, bosPort = 0;
    int authSrv = bind_loopback(authPort), bosSrv = bind_loopback(bosPort);
    std::thread auth([&] { for (int i = 0; i < 4; ++i) serve_auth(authSrv, bosPort); });
    std::thread bos([&] {
        serve_bos(bosSrv, [](Peer &peer) {
            SnacPacket snac{};
            while (peer.receive(snac) && snac.family != fam::kIcbm) {}
            IcbmMessage sent{};
            CHECK(parse_icbm_incoming_im(snac, sent) && sent.screenName == "Darkahn" && sent.htmlText == "Hey \xE2\x98\x95");
            peer.snac(fam::kIcbm, sub::kIcbmChannelMsgCli, 0, incoming("Darkahn", kCharsetLatin1, {'o', 0xE9}));
            peer.receive(snac);
        });
    });

    OscarSession session;
    session.set_timeout(4000);
    BosLoginResult where{};
    std::string problem;
    CHECK(!session.login_bucp({"127.0.0.1", authPort}, "Unknown", kPass, where, problem) && problem == login_error_text(1));
    CHECK(!session.login_bucp({"127.0.0.1", authPort}, "Vespera", "wrong", where, problem) && problem == login_error_text(5));
    CHECK(session.login_bucp({"127.0.0.1", authPort}, "Vespera", kPass, where, problem, false));
    CHECK(session.login_bucp({"127.0.0.1", authPort}, "Vespera", kPass, where, problem));
    CHECK(where.screenName == "Ves pera" && where.bosPort == bosPort);
    std::vector<FeedbagItem> roster;
    CHECK(session.connect_bos(where, roster, problem));
    CHECK(roster.size() == 8 && roster[3].name == "darkahn");
    // The notices that arrived during the handshake were kept, in order.
    SnacPacket snac{};
    CHECK(session.poll_snac(snac, 1000) == PollResult::Packet && snac.subtype == sub::kGenMotd);
    CHECK(session.poll_snac(snac, 1000) == PollResult::Packet && snac.family == fam::kBuddy);
    CHECK(session.poll_snac(snac, 50) == PollResult::Idle);
    CHECK(session.send_im("Darkahn", "Hey \xE2\x98\x95"));
    IcbmMessage reply{};
    CHECK(session.recv_im(reply) && reply.screenName == "Darkahn" && reply.htmlText == "o\xC3\xA9");
    CHECK(reply.sender.warningPercent() == 13 && reply.sender.idleMinutes == 7 && !reply.sender.away());
    session.disconnect();
    auth.join();
    bos.join();
    close_socket(authSrv);
    close_socket(bosSrv);
    std::puts("[PASS] Sign-on, refusals, notices during the handshake and messages");
}

void test_roast() {
    uint16_t port = 0;
    int srv = bind_loopback(port);
    std::thread server([&] {
        Peer peer(srv);
        FlapFrame f{};
        CHECK(peer.receive(f) && f.channel == kFlapSignon);
        auto tlvs = parse_tlvs(f.payload.data() + 4, f.payload.size() - 4);
        CHECK(find_tlv(tlvs, tlv::kScreenName)->as_string() == "12345678");
        CHECK(oscar_unroast_password(find_tlv(tlvs, tlv::kRoastedPass)->value) == "icq99pass");
        ByteWriter reply;
        reply.tlv_str(tlv::kScreenName, "12345678");
        reply.tlv_str(tlv::kReconnectHost, "127.0.0.1:5191");
        reply.tlv_str(tlv::kAuthCookie, "ICQ_OSCAR_COOKIE");
        peer.flap(kFlapSignoff, reply.take());
    });
    OscarSession session;
    BosLoginResult where{};
    std::string problem;
    CHECK(session.login_roast({"127.0.0.1", port}, "12345678", "icq99pass", where, problem));
    CHECK(where.screenName == "12345678" && where.bosPort == 5191);
    server.join();
    close_socket(srv);
    std::puts("[PASS] ROAST sign-on for AIM 2.x and ICQ numbers");
}

void test_bad_servers() {
    OscarSession session;
    session.set_timeout(300);
    BosLoginResult where{};
    std::string problem;
    uint16_t port = 0;
    int srv = bind_loopback(port);
    close_socket(srv); // Nobody is listening here now.
    CHECK(!session.login_bucp({"127.0.0.1", port}, "a", "b", where, problem) && problem.find("connect") != std::string::npos);

    srv = bind_loopback(port);
    std::thread silent([&] { close_socket(accept_one(srv)); int fd = accept_one(srv);
                             rest(600); close_socket(fd); });
    CHECK(!session.login_bucp({"127.0.0.1", port}, "a", "b", where, problem)); // Hangs up at once
    CHECK(!session.login_bucp({"127.0.0.1", port}, "a", "b", where, problem) && problem.find("did not answer") != std::string::npos);
    silent.join();

    std::thread web([&] { int fd = accept_one(srv); const char text[] = "HTTP/1.1 400 Bad Request\r\n\r\n";
                          send_bytes(fd, text, sizeof(text) - 1); char b[64]; while (receive_bytes(fd, b, 64) > 0) {} close_socket(fd); });
    CHECK(!session.login_bucp({"127.0.0.1", port}, "a", "b", where, problem) && !session.is_connected());
    web.join();

    // Cancelling from another thread ends a wait early.
    std::atomic<bool> cancel{false};
    session.set_timeout(20000);
    session.set_cancel(&cancel);
    std::thread hold([&] { int fd = accept_one(srv); rest(200); cancel = true; char b[64]; while (receive_bytes(fd, b, 64) > 0) {} close_socket(fd); });
    CHECK(!session.login_bucp({"127.0.0.1", port}, "a", "b", where, problem) && problem == "Cancelled.");
    hold.join();
    close_socket(srv);
    std::puts("[PASS] Missing, silent and unrelated servers, and cancelling");
}

void test_live_client() {
    uint16_t authPort = 0, bosPort = 0;
    int authSrv = bind_loopback(authPort), bosSrv = bind_loopback(bosPort);
    std::thread auth([&] { serve_auth(authSrv, bosPort); });
    std::thread bos([&] {
        serve_bos(bosSrv, [](Peer &peer) {
            SnacPacket snac{};
            auto next = [&](uint16_t family, uint16_t subtype) {
                while (peer.receive(snac)) if (snac.family == family && snac.subtype == subtype) return;
                CHECK(!"the client hung up");
            };
            next(fam::kLocate, sub::kLocSetUserInfo); // Profile at sign-on
            next(fam::kLocate, sub::kLocSetUserInfo); // Away message
            CHECK(find_tlv(parse_tlvs(snac.payload.data(), snac.payload.size()), 0x0004)->as_string() == "brb");
            for (int i = 0; i < 2; ++i) peer.snac(fam::kIcbm, sub::kIcbmChannelMsgCli, 0, incoming("Wren", kCharsetAscii, {'y', 'o'}));
            next(fam::kIcbm, sub::kIcbmChannelMsgHost); // One automatic answer, marked as such
            IcbmMessage reply{};
            CHECK(parse_icbm_incoming_im(snac, reply) && reply.isAutoResponse && reply.htmlText == "brb" && reply.screenName == "Wren");
            next(fam::kIcbm, sub::kIcbmChannelMsgHost); // Then a message the server refuses
            CHECK(parse_icbm_incoming_im(snac, reply) && !reply.isAutoResponse && reply.screenName == "Lilitari");
            peer.snac(fam::kIcbm, sub::kError, snac.requestId, {0, 4});
            next(fam::kFeedbag, sub::kSsiInsert);
            std::vector<FeedbagItem> items;
            CHECK(parse_feedbag_items(snac.payload, items) && items.size() == 1 && items[0].name == "Muse" && items[0].groupId == 2);
            peer.snac(fam::kFeedbag, sub::kSsiStatus, snac.requestId, {0, 10}); // Refused
            next(fam::kFeedbag, sub::kSsiQuery);                                // so the client asks for the real list
            peer.snac(fam::kFeedbag, sub::kSsiReply, snac.requestId, encode_feedbag_reply_payload({{"Only", 3, 0, ssi::kGroup}}));
            ByteWriter why;
            why.tlv(0x0009, {1});
            peer.flap(kFlapSignoff, why.take());
        });
    });

    std::mutex mutex;
    std::condition_variable changed;
    std::deque<LiveEvent> events;
    LiveClient client;
    client.start({{"127.0.0.1", authPort}, "Vespera", kPass}, [&](LiveEvent event) {
        std::lock_guard<std::mutex> lock(mutex);
        events.push_back(std::move(event));
        changed.notify_all();
    });
    auto take = [&](LiveEvent::Kind kind) {
        std::unique_lock<std::mutex> lock(mutex);
        while (true) {
            CHECK(changed.wait_for(lock, std::chrono::seconds(5), [&] { return !events.empty(); }));
            auto event = std::move(events.front());
            events.pop_front();
            if (event.kind == kind) return event;
        }
    };
    using Kind = LiveEvent::Kind;
    auto event = take(Kind::SignedOn);
    // Groups and members follow the stored order. The rule and the block list come with them.
    CHECK(event.name == "Ves pera" && (event.roster.groups == std::vector<std::string>{"Family", "Buddies"}));
    CHECK(event.roster.buddies.size() == 3 && event.roster.buddies[1].name == "Lilitari" && event.roster.buddies[2].name == "darkahn");
    CHECK(event.roster.privacy == PrivacyMode::DenyListed && event.roster.denied == std::vector<std::string>{"Pest"});
    // The arrival that overtook the list is applied, with the person's own spelling.
    event = take(Kind::RosterChanged);
    CHECK(event.roster.buddies[2].name == "Darkahn" && event.roster.buddies[2].online && event.roster.buddies[2].info.away() &&
          event.roster.buddies[2].info.warningPercent() == 10);
    client.set_away("brb");
    CHECK(take(Kind::Message).text == "yo" && take(Kind::AutoReply).name == "Wren" && take(Kind::Message).name == "Wren");
    client.set_away("");
    client.send_im("Lilitari", "hello");
    CHECK(take(Kind::SendFailed).name == "Lilitari");
    client.add_buddies("family", {"Muse", "wren"});
    CHECK(take(Kind::RosterChanged).roster.buddies.size() == 4);
    take(Kind::ListFailed);
    CHECK(take(Kind::RosterChanged).roster.groups == std::vector<std::string>{"Only"});
    CHECK(take(Kind::Disconnected).text.find("somewhere else") != std::string::npos);
    client.stop();
    auth.join();
    bos.join();
    close_socket(authSrv);
    close_socket(bosSrv);
    std::puts("[PASS] Live client: list order, presence, one away reply, refused requests and sign-off reason");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
#ifdef _WIN32
    WSADATA wsa{};
    CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
#endif
    test_crypto();
    test_text();
    test_html();
    test_codecs();
    test_session();
    test_roast();
    test_bad_servers();
    test_live_client();
    std::puts("ALL OPENAIM OSCAR TESTS PASSED!");
    return 0;
}
