#include <cassert>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "md5.h"
#include "oscar_defs.h"
#include "oscar_session.h"
#include "oscar_wire.h"

namespace {

int bind_loopback(uint16_t &portOut) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    assert(fd >= 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = 0;
    assert(::bind(fd, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0);
    assert(::listen(fd, 2) == 0);
    socklen_t len = sizeof(a);
    assert(::getsockname(fd, reinterpret_cast<sockaddr *>(&a), &len) == 0);
    portOut = ntohs(a.sin_port);
    return fd;
}

void send_flap_raw(int fd, uint8_t ch, uint16_t &seq, const std::vector<uint8_t> &payload) {
    auto wire = openaim::oscar::encode_flap({ch, seq++, payload});
    size_t off = 0;
    while (off < wire.size()) {
        ssize_t n = ::send(fd, wire.data() + off, wire.size() - off, 0);
        assert(n > 0);
        off += static_cast<size_t>(n);
    }
}

bool recv_flap_raw(int fd, std::vector<uint8_t> &buf, openaim::oscar::FlapFrame &out) {
    uint8_t tmp[4096];
    while (true) {
        size_t n = openaim::oscar::decode_flap(buf.data(), buf.size(), out);
        if (n > 0) {
            buf.erase(buf.begin(), buf.begin() + static_cast<ptrdiff_t>(n));
            return true;
        }
        ssize_t r = ::recv(fd, tmp, sizeof(tmp), 0);
        if (r <= 0) return false;
        buf.insert(buf.end(), tmp, tmp + r);
    }
}

void test_crypto_and_codecs() {
    using namespace openaim::crypto;
    using namespace openaim::oscar;

    // 1. RFC 1321 MD5
    assert(md5_hex("abc") == "900150983cd24fb0d6963f7d28e17f72");

    // 2. Binary-verified ROAST XOR table (AIM 2.x proto.ocm @ 0x11089120)
    auto roasted = oscar_roast_password("RetroAIM59!");
    assert(roasted.size() == 11);
    assert(roasted[0] == (static_cast<uint8_t>('R') ^ 0xF3));
    assert(oscar_unroast_password(roasted) == "RetroAIM59!");

    // 3. Binary-verified BUCP MD5 hash (CoolBucky.DLL @ 0x401542D8)
    auto h1 = oscar_bucp_md5_hash("2948105921", "hunter2", true);
    auto h2 = oscar_bucp_md5_hash("2948105921", "hunter2", false);
    assert(h1 != h2);

    // 4. aim: URI & screen name normalization
    AimUri uri{};
    assert(parse_aim_uri("aim:goim?screenname=Darkahn&message=Hello+AIM+5.9%21", uri));
    assert(uri.action == "goim" && uri.screenName == "Darkahn" && uri.message == "Hello AIM 5.9!");
    assert(normalize_screen_name("  Dark ahn  ") == "darkahn");

    // 5. Chat Room SNAC 0x000E round-trip
    auto chatSnac = build_chat_send_msg(42, 0x1122334455667788ULL, "<HTML>Welcome to RetroAIM!</HTML>");
    std::string sender, text;
    assert(parse_chat_incoming_msg(chatSnac, sender, text));
    assert(text == "<HTML>Welcome to RetroAIM!</HTML>");

    std::cout << "[PASS] OSCAR crypto (MD5/BUCP/ROAST), aim: URI, and Chat 0x000E codecs\n";
}

void test_live_bucp_and_bos_tcp_session() {
    using namespace openaim::oscar;
    using namespace openaim::crypto;

    uint16_t authPort = 0, bosPort = 0;
    int authSrv = bind_loopback(authPort);
    int bosSrv  = bind_loopback(bosPort);

    const std::string kAuthKey = "9938615190";
    const std::string kPass    = "OpenAIMSecret!";
    const std::vector<uint8_t> kCookie = {'O','S','C','A','R','_','C','O','O','K','I','E','_','5','9'};

    // Auth Server Thread (BUCP MD5 -> BOS redirect)
    std::thread authThread([&]() {
        int c = ::accept(authSrv, nullptr, nullptr);
        assert(c >= 0);
        uint16_t seq = 1;
        std::vector<uint8_t> rx;
        FlapFrame f{};

        // Send FLAP Ch1 hello, receive client Ch1 hello
        ByteWriter hello; hello.u32(1);
        send_flap_raw(c, kFlapSignon, seq, hello.data());
        assert(recv_flap_raw(c, rx, f) && f.channel == kFlapSignon);

        // Receive 0x0017/0x0006 challenge req -> send 0x0017/0x0007 authKey
        assert(recv_flap_raw(c, rx, f) && f.channel == kFlapSnacData);
        SnacPacket snac{};
        assert(decode_snac(f.payload, snac) && snac.family == fam::kBucp && snac.subtype == sub::kBucpChallengeReq);
        ByteWriter chRep; chRep.len16_str(kAuthKey);
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kBucp, sub::kBucpChallengeReply, 0, snac.requestId, chRep.take()}));

        // Receive 0x0017/0x0002 login req, verify exact CoolBucky MD5 digest!
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac));
        assert(snac.family == fam::kBucp && snac.subtype == sub::kBucpLoginReq);
        auto tlvs = parse_tlvs(snac.payload.data(), snac.payload.size());
        auto md5Tlv = find_tlv(tlvs, tlv::kMd5Digest);
        auto expected = oscar_bucp_md5_hash(kAuthKey, kPass, true);
        assert(md5Tlv && md5Tlv->value.size() == 16 && std::memcmp(md5Tlv->value.data(), expected.data(), 16) == 0);

        // Send 0x0017/0x0003 BOS redirect + cookie
        ByteWriter lrep;
        lrep.tlv_str(tlv::kScreenName, "Vespera");
        lrep.tlv_str(tlv::kReconnectHost, "127.0.0.1:" + std::to_string(bosPort));
        lrep.tlv(tlv::kAuthCookie, kCookie);
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kBucp, sub::kBucpLoginReply, 0, snac.requestId, lrep.take()}));
        ::close(c);
    });

    // BOS Server Thread (Ready -> SSI Feedbag -> Away -> Bidirectional ICBM HTML IM)
    std::thread bosThread([&]() {
        int c = ::accept(bosSrv, nullptr, nullptr);
        assert(c >= 0);
        uint16_t seq = 1;
        std::vector<uint8_t> rx;
        FlapFrame f{};
        SnacPacket snac{};

        ByteWriter hello; hello.u32(1);
        send_flap_raw(c, kFlapSignon, seq, hello.data());
        assert(recv_flap_raw(c, rx, f) && f.channel == kFlapSignon);
        auto tlvs = parse_tlvs(f.payload.data() + 4, f.payload.size() - 4);
        auto ck = find_tlv(tlvs, tlv::kAuthCookie);
        assert(ck && ck->value == kCookie);

        // Server Ready (0x0001/0x0003)
        ByteWriter sr; sr.u16(1); sr.u16(2); sr.u16(3); sr.u16(4); sr.u16(0x13);
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kGeneric, sub::kGenServerReady, 0, 1, sr.take()}));

        // Client Versions -> Host Versions
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.subtype == sub::kGenClientVersions);
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kGeneric, sub::kGenHostVersions, 0, snac.requestId, snac.payload}));

        // Rate Params Req -> Reply -> Ack
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.subtype == sub::kGenRateParamsReq);
        ByteWriter rp; rp.u16(0);
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kGeneric, sub::kGenRateParamsReply, 0, snac.requestId, rp.take()}));
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.subtype == sub::kGenRateParamsAck);

        // SSI Feedbag Query -> Roster Reply (0x0013/0x0006) -> Use
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.family == fam::kFeedbag);
        std::vector<FeedbagItem> items = {
            {"Buddies", 1, 0, 1},
            {"Darkahn", 1, 10, 0},
            {"Lilitari", 1, 11, 0},
            {"Wren", 1, 12, 0},
        };
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kFeedbag, sub::kSsiReply, 0, snac.requestId, encode_feedbag_reply_payload(items)}));
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.subtype == sub::kSsiUse);
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.subtype == sub::kGenClientReady);

        // Receive Away Message (0x0002/0x0004)
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.family == fam::kLocate);

        // Receive Outgoing ICBM IM (0x0004/0x0006), send Incoming ICBM IM (0x0004/0x0007)
        assert(recv_flap_raw(c, rx, f) && decode_snac(f.payload, snac) && snac.family == fam::kIcbm);
        IcbmMessage sent{};
        assert(parse_icbm_incoming_im(snac, sent) && sent.htmlText.find("OpenAIM") != std::string::npos);

        ByteWriter incMsgBlob;
        std::string replyHtml = "<HTML><BODY>Copy that Vespera! OSCAR BUCP + Feedbag verified :-)</BODY></HTML>";
        incMsgBlob.u8(0x05); incMsgBlob.u8(0x01); incMsgBlob.u16(1); incMsgBlob.u8(0x01);
        incMsgBlob.u8(0x01); incMsgBlob.u8(0x01); incMsgBlob.u16(static_cast<uint16_t>(4 + replyHtml.size()));
        incMsgBlob.u16(0); incMsgBlob.u16(0); incMsgBlob.str(replyHtml);
        ByteWriter inc;
        inc.u64(sent.cookie); inc.u16(1); inc.len8_str("Darkahn");
        inc.u16(0); inc.u16(0); // warn=0, userInfoTlvs=0
        inc.tlv(0x0002, incMsgBlob.data());
        send_flap_raw(c, kFlapSnacData, seq, encode_snac({fam::kIcbm, sub::kIcbmChannelMsgCli, 0, 99, inc.take()}));

        // Receive signoff
        recv_flap_raw(c, rx, f);
        ::close(c);
    });

    OscarSession sess;
    BosLoginResult bos{};
    std::string err;
    assert(sess.login_bucp({"127.0.0.1", authPort}, "Vespera", kPass, bos, err, true));
    assert(bos.screenName == "Vespera" && bos.bosPort == bosPort);

    std::vector<FeedbagItem> roster;
    assert(sess.connect_bos(bos, roster, err));
    assert(roster.size() == 4 && roster[1].name == "Darkahn");

    assert(sess.set_profile_and_away("<HTML>OpenAIM 5.9.3861 Clean-Room</HTML>", "<HTML>In the decomp trenches</HTML>"));
    assert(sess.send_im("Darkahn", "<HTML><BODY>Hey Darkahn! OpenAIM 5.9 is online!</BODY></HTML>"));

    IcbmMessage reply{};
    assert(sess.recv_im(reply));
    assert(reply.screenName == "Darkahn" && reply.htmlText.find("OSCAR BUCP + Feedbag verified") != std::string::npos);
    sess.disconnect();

    authThread.join();
    bosThread.join();
    ::close(authSrv);
    ::close(bosSrv);
    std::cout << "[PASS] Live multi-server OSCAR TCP session (BUCP MD5 -> BOS -> Feedbag -> Away -> HTML ICBM)\n";
}

void test_live_roast_icq_uin_login() {
    using namespace openaim::oscar;
    using namespace openaim::crypto;

    uint16_t authPort = 0;
    int srv = bind_loopback(authPort);
    std::thread t([&]() {
        int c = ::accept(srv, nullptr, nullptr);
        assert(c >= 0);
        uint16_t seq = 1;
        std::vector<uint8_t> rx;
        FlapFrame f{};
        ByteWriter hello; hello.u32(1);
        send_flap_raw(c, kFlapSignon, seq, hello.data());
        assert(recv_flap_raw(c, rx, f) && f.channel == kFlapSignon);
        auto tlvs = parse_tlvs(f.payload.data() + 4, f.payload.size() - 4);
        assert(find_tlv(tlvs, tlv::kScreenName)->as_string() == "12345678");
        assert(oscar_unroast_password(find_tlv(tlvs, tlv::kRoastedPass)->value) == "icq99pass");

        ByteWriter redir;
        redir.tlv_str(tlv::kScreenName, "12345678");
        redir.tlv_str(tlv::kReconnectHost, "127.0.0.1:5191");
        redir.tlv_str(tlv::kAuthCookie, "ICQ_OSCAR_COOKIE");
        send_flap_raw(c, kFlapSignoff, seq, redir.take());
        ::close(c);
    });

    OscarSession sess;
    BosLoginResult bos{};
    std::string err;
    assert(sess.login_roast({"127.0.0.1", authPort}, "12345678", "icq99pass", bos, err));
    assert(bos.screenName == "12345678" && bos.bosPort == 5191);
    t.join();
    ::close(srv);
    std::cout << "[PASS] Live TCP legacy ROAST login (AIM 2.x / ICQ UIN compatibility)\n";
}

} // namespace

int main() {
    test_crypto_and_codecs();
    test_live_bucp_and_bos_tcp_session();
    test_live_roast_icq_uin_login();
    std::cout << "ALL OPENAIM OSCAR TESTS PASSED!\n";
    return 0;
}
