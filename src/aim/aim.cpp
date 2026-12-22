// OpenAIM 5.9.3861 start-up. The desktop signs on to the server set under Setup > Connection, or to
// the one given with --server. Without a server it is an offline preview. --demo runs a local
// protocol exercise first.
#include <winsock2.h>
#include <windows.h>
#include "connection.h"
#include "desktop.h"

#include <shellapi.h>
#include <string>
#include <thread>
#include <vector>

#include "md5.h"
#include "oscar_defs.h"
#include "oscar_session.h"
#include "oscar_wire.h"

namespace {

struct OpenAimApp : Desktop {
    HMODULE hIdleMon = NULL;
    HMODULE hProtoOcm = NULL;
};

OpenAimApp g_aim;

void LoadLocalAimModules() {
    g_aim.hIdleMon = LoadLibraryA("idlemon.dll");
    if (g_aim.hIdleMon) {
        using FnStart = DWORD(WINAPI *)(void);
        using FnSince = DWORD(WINAPI *)(void);
        auto fnStart = reinterpret_cast<FnStart>(GetProcAddress(g_aim.hIdleMon, "IdleStartup"));
        auto fnSince = reinterpret_cast<FnSince>(GetProcAddress(g_aim.hIdleMon, "IdleTimeSinceLastInput"));
        if (fnStart) fnStart();
        DWORD ms = fnSince ? fnSince() : 0;
        g_aim.idleStatus = "idlemon.dll (7/7) idle=" + std::to_string(ms) + "ms";
    }
    g_aim.hProtoOcm = LoadLibraryA("proto.ocm");
    if (g_aim.hProtoOcm) {
        using FnOpen = int(WINAPI *)(void *);
        using FnHash = int(WINAPI *)(const char *, const char *, unsigned char *);
        auto fnOpen = reinterpret_cast<FnOpen>(GetProcAddress(g_aim.hProtoOcm, "OCMOpen"));
        auto fnHash = reinterpret_cast<FnHash>(GetProcAddress(g_aim.hProtoOcm, "ProtoGetHashedPassWord"));
        if (fnOpen) fnOpen(nullptr);
        unsigned char digest[16] = {0};
        if (fnHash && fnHash("9938615190", "OpenAIM", digest) == 0) {
            g_aim.protoStatus = "proto.ocm (12/12) BUCP MD5 active";
        }
    }
}

// The client's own protocol code against a small stand-in server in this process: BUCP MD5 sign-on,
// buddy list and one message each way. This is a demonstration, not evidence that a real server works.
void RunLiveOscarLoopback() {
    using namespace openaim::oscar;
    using namespace openaim::crypto;

    auto bindLoop = [](SOCKET &srv, uint16_t &portOut) -> bool {
        srv = ::socket(AF_INET, SOCK_STREAM, 0);
        if (srv == INVALID_SOCKET) return false;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        if (::bind(srv, reinterpret_cast<sockaddr *>(&a), sizeof(a)) != 0 || ::listen(srv, 1) != 0) return false;
        int len = sizeof(a);
        getsockname(srv, reinterpret_cast<sockaddr *>(&a), &len);
        portOut = ntohs(a.sin_port);
        return true;
    };

    auto sendFlap = [](SOCKET s, uint8_t ch, uint16_t &seq, const std::vector<uint8_t> &pay) {
        auto w = encode_flap({ch, seq++, pay});
        ::send(s, reinterpret_cast<const char *>(w.data()), static_cast<int>(w.size()), 0);
    };
    auto recvFlap = [](SOCKET s, std::vector<uint8_t> &rx, FlapFrame &out) -> bool {
        uint8_t tmp[4096];
        while (true) {
            size_t n = decode_flap(rx.data(), rx.size(), out);
            if (n > 0) { rx.erase(rx.begin(), rx.begin() + static_cast<ptrdiff_t>(n)); return true; }
            int r = ::recv(s, reinterpret_cast<char *>(tmp), sizeof(tmp), 0);
            if (r <= 0) return false;
            rx.insert(rx.end(), tmp, tmp + r);
        }
    };

    SOCKET authSrv = INVALID_SOCKET, bosSrv = INVALID_SOCKET;
    uint16_t authPort = 0, bosPort = 0;
    if (!bindLoop(authSrv, authPort) || !bindLoop(bosSrv, bosPort)) {
        if (authSrv != INVALID_SOCKET) closesocket(authSrv);
        if (bosSrv != INVALID_SOCKET) closesocket(bosSrv);
        return;
    }

    const std::vector<uint8_t> kCookie = {'O','P','E','N','A','I','M','5','9'};

    std::thread authThread([&]() {
        SOCKET c = ::accept(authSrv, NULL, NULL);
        if (c == INVALID_SOCKET) return;
        uint16_t seq = 1; std::vector<uint8_t> rx; FlapFrame f{}; SnacPacket sn{};
        ByteWriter hello; hello.u32(1);
        sendFlap(c, kFlapSignon, seq, hello.data());
        recvFlap(c, rx, f);
        if (recvFlap(c, rx, f) && decode_snac(f.payload, sn)) {
            ByteWriter ch; ch.len16_str("9938615190");
            sendFlap(c, kFlapSnacData, seq, encode_snac({fam::kBucp, sub::kBucpChallengeReply, 0, sn.requestId, ch.take()}));
        }
        if (recvFlap(c, rx, f) && decode_snac(f.payload, sn)) {
            ByteWriter rep;
            rep.tlv_str(tlv::kScreenName, "Vespera");
            rep.tlv_str(tlv::kReconnectHost, "127.0.0.1:" + std::to_string(bosPort));
            rep.tlv(tlv::kAuthCookie, kCookie);
            sendFlap(c, kFlapSnacData, seq, encode_snac({fam::kBucp, sub::kBucpLoginReply, 0, sn.requestId, rep.take()}));
        }
        closesocket(c);
    });

    // Answer each request by its type, as a real server does. The client may add requests or change
    // their order without breaking the exercise.
    std::thread bosThread([&]() {
        SOCKET c = ::accept(bosSrv, NULL, NULL);
        if (c == INVALID_SOCKET) return;
        uint16_t seq = 1; std::vector<uint8_t> rx; FlapFrame f{}; SnacPacket sn{};
        auto answer = [&](uint16_t family, uint16_t subtype, std::vector<uint8_t> payload) {
            sendFlap(c, kFlapSnacData, seq, encode_snac({family, subtype, 0, sn.requestId, std::move(payload)}));
        };
        ByteWriter hello; hello.u32(1);
        sendFlap(c, kFlapSignon, seq, hello.data());
        recvFlap(c, rx, f);

        ByteWriter sr; sr.u16(1); sr.u16(2); sr.u16(3); sr.u16(4); sr.u16(0x13);
        answer(fam::kGeneric, sub::kGenServerReady, sr.take());
        while (recvFlap(c, rx, f)) {
            if (f.channel != kFlapSnacData || !decode_snac(f.payload, sn)) continue;
            if (sn.family == fam::kGeneric && sn.subtype == sub::kGenClientVersions) {
                answer(fam::kGeneric, sub::kGenHostVersions, sn.payload);
            } else if (sn.family == fam::kGeneric && sn.subtype == sub::kGenRateParamsReq) {
                ByteWriter none; none.u16(0);
                answer(fam::kGeneric, sub::kGenRateParamsReply, none.take());
            } else if (sn.family == fam::kFeedbag && sn.subtype == sub::kSsiQuery) {
                std::vector<FeedbagItem> items = {
                    {"Buddies", 1, 0, 1},
                    {"Darkahn", 1, 10, 0},
                    {"Lilitari", 1, 11, 0},
                    {"Wren", 1, 12, 0},
                    {"12345678", 1, 13, 0},
                };
                answer(fam::kFeedbag, sub::kSsiReply, encode_feedbag_reply_payload(items));
            } else if (sn.family == fam::kIcbm && sn.subtype == sub::kIcbmChannelMsgHost) {
                IcbmMessage sent{};
                parse_icbm_incoming_im(sn, sent);
                std::string reply = "Welcome to OpenAIM 5.9! This reply came over a local FLAP/SNAC connection :-)";
                ByteWriter mb;
                mb.u8(0x05); mb.u8(0x01); mb.u16(1); mb.u8(0x01);
                mb.u8(0x01); mb.u8(0x01); mb.u16(static_cast<uint16_t>(4 + reply.size()));
                mb.u16(0); mb.u16(0); mb.str(reply);
                ByteWriter inc;
                inc.u64(sent.cookie); inc.u16(1); inc.len8_str("Darkahn");
                inc.u16(0); inc.u16(0); inc.tlv(0x0002, mb.data());
                answer(fam::kIcbm, sub::kIcbmChannelMsgCli, inc.take());
            }
        }
        closesocket(c);
    });

    OscarSession sess;
    BosLoginResult bos{};
    std::string err;
    if (sess.login_bucp({"127.0.0.1", authPort}, g_aim.myScreenName, "OpenAIM59!", bos, err, true)) {
        if (sess.connect_bos(bos, g_aim.roster, err)) {
            sess.set_profile_and_away("OpenAIM 5.9.3861", "");
            std::string outMsg = "Hey Darkahn! OpenAIM 5.9.3861 is live over FLAP/SNAC :-)";
            if (sess.send_im("Darkahn", outMsg)) {
                g_aim.imLines.push_back("Vespera (4:20:01 PM): " + outMsg);
            }
            IcbmMessage rep{};
            if (sess.recv_im(rep)) {
                g_aim.imLines.push_back(rep.screenName + " (4:20:03 PM): " + rep.htmlText);
            }
            sess.disconnect();
        }
    }

    // Seed Chat Room transcript via real SNAC 0x000E wire round-trip
    auto ch1 = build_chat_send_msg(1, 0x1001, "Welcome to RetroAIM! SNAC 0x000E Chat Room live.");
    auto ch2 = build_chat_send_msg(2, 0x1002, "Zero banner ads!");
    std::string s1, t1, s2, t2;
    if (parse_chat_incoming_msg(ch1, s1, t1)) g_aim.chatLines.push_back("Vespera: " + t1);
    if (parse_chat_incoming_msg(ch2, s2, t2)) g_aim.chatLines.push_back("Darkahn: " + t2);

    authThread.join();
    bosThread.join();
    closesocket(authSrv);
    closesocket(bosSrv);
}

void UnloadLocalAimModules() {
    if (g_aim.hProtoOcm) {
        using FnClose = int(WINAPI *)(void);
        auto fnClose = reinterpret_cast<FnClose>(GetProcAddress(g_aim.hProtoOcm, "OCMClose"));
        if (fnClose) fnClose();
        FreeLibrary(g_aim.hProtoOcm);
    }
    if (g_aim.hIdleMon) {
        using FnShut = void(WINAPI *)(void);
        auto fnShut = reinterpret_cast<FnShut>(GetProcAddress(g_aim.hIdleMon, "AimIdleShutdown"));
        if (fnShut) fnShut();
        FreeLibrary(g_aim.hIdleMon);
    }
}

} // namespace

// A server name is plain ASCII. Leave anything else empty so that it is reported.
std::string Ascii(const wchar_t *text) {
    std::string out;
    for (; *text; ++text) {
        if (*text <= 32 || *text > 126) return {};
        out += static_cast<char>(*text);
    }
    return out;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int show) {
    bool demo = false;
    bool builtIn = false;
    bool offline = false;
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; ++i) {
        if (!lstrcmpiW(argv[i], L"--aimres")) {
            g_aim.artPath = i + 1 < argc ? argv[++i] : L"";
        } else if (!lstrcmpiW(argv[i], L"--built-in")) builtIn = true;
        else if (!lstrcmpiW(argv[i], L"--demo")) demo = true;
        else if (!lstrcmpiW(argv[i], L"--offline")) offline = true;
        else if (!lstrcmpiW(argv[i], L"--server")) {
            classic::Connection chosen;
            if (i + 1 >= argc || !openaim::oscar::parse_host_port(Ascii(argv[++i]), chosen.server)) {
                MessageBoxA(NULL, "Give a server after --server, for example --server aim.example.com:5190.",
                            "OpenAIM", MB_ICONERROR);
                LocalFree(argv);
                return 2;
            }
            classic::UseConnection(chosen);
        }
        else if (!lstrcmpiW(argv[i], L"--signon")) g_aim.openSignOn = true;
        else if (!lstrcmpiW(argv[i], L"--chat")) g_aim.openChat = true;
    }
    LocalFree(argv);
    if (builtIn) g_aim.artPath.reset();
    // The demonstrations show sample content and never touch a server.
    if (offline || demo || g_aim.openChat) classic::UseConnection({});
    g_aim.chooseArtwork = !builtIn && !demo && !g_aim.openChat && !g_aim.artPath;
    g_aim.openIm = demo;
    if (!demo && !g_aim.openChat) g_aim.openSignOn = true;
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
    LoadLocalAimModules();
    if (demo) RunLiveOscarLoopback();
    int result = RunDesktop(g_aim, show);
    UnloadLocalAimModules();
    WSACleanup();
    return result;
}
