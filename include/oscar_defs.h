#pragma once
// Clean-room OSCAR (Open System for CommunicAtion in Realtime) protocol constants
// Binary-verified against unmodified retail AOL Instant Messenger 2.x, 4.8.2790, and 5.9.3861.

#include <array>
#include <cstdint>
#include <string>

namespace openaim::oscar {

// Retail defaults verified in AIM 5.9.3861 proto.ocm & oscore.dll
inline constexpr const char *kRetailLoginHost     = "login.oscar.aol.com";
inline constexpr const char *kOpenOscarDefaultHost = "127.0.0.1";
inline constexpr uint16_t    kDefaultOscarPort    = 5190;
inline constexpr const char *kClientVersionString = "AOL Instant Messenger, version 5.9.3861/WIN32";
inline constexpr uint16_t    kClientIdAim59       = 0x0109;
inline constexpr uint16_t    kClientMajor         = 5;
inline constexpr uint16_t    kClientMinor         = 9;
inline constexpr uint16_t    kClientPoint         = 0;
inline constexpr uint16_t    kClientBuild         = 3861;
inline constexpr uint32_t    kClientDistId        = 0x000000D2u;

// Verified in AIM 5.9.3861 CoolBucky.DLL @ 0x401542D8 & AIM 4.8.2790 proto.ocm @ 0x1108809C
inline constexpr const char *kBucpMd5AuthSalt = "AOL Instant Messenger (SM)";

// Verified in AIM 2.x proto.ocm @ 0x11089120 (used for legacy FLAP Ch1 ROAST & ICQ UIN login)
inline constexpr std::array<uint8_t, 16> kRoastXorTable = {
    0xF3, 0x26, 0x81, 0xC4, 0x39, 0x86, 0xDB, 0x92,
    0x71, 0xA3, 0xB9, 0xE6, 0x53, 0x7A, 0x95, 0x7C
};

// FLAP header constants (6 bytes big-endian: 0x2A, channel, seq, length)
inline constexpr uint8_t kFlapSentinel = 0x2Au;

enum FlapChannel : uint8_t {
    kFlapSignon    = 0x01,
    kFlapSnacData  = 0x02,
    kFlapError     = 0x03,
    kFlapSignoff   = 0x04,
    kFlapKeepAlive = 0x05,
};

// SNAC Foodgroup (Family) IDs
namespace fam {
inline constexpr uint16_t kGeneric  = 0x0001; // OService
inline constexpr uint16_t kLocate   = 0x0002; // Profiles, Away Messages, Capabilities
inline constexpr uint16_t kBuddy    = 0x0003; // Buddy Presence (Oncoming/Offgoing)
inline constexpr uint16_t kIcbm     = 0x0004; // Instant Messaging, Typing, Rendezvous
inline constexpr uint16_t kInvite   = 0x0006;
inline constexpr uint16_t kAdmin    = 0x0007;
inline constexpr uint16_t kPopup    = 0x0008;
inline constexpr uint16_t kPrivacy  = 0x0009; // BOS Permit/Deny
inline constexpr uint16_t kStats    = 0x000B;
inline constexpr uint16_t kChatNav  = 0x000D; // Chat Room Navigation
inline constexpr uint16_t kChat     = 0x000E; // Chat Rooms
inline constexpr uint16_t kBart     = 0x0010; // Buddy Icons & Expressions (BART)
inline constexpr uint16_t kFeedbag  = 0x0013; // Server-Side Buddy List (SSI / "@AOL Feedbag 1.1")
inline constexpr uint16_t kIcqMeta  = 0x0015; // ICQ UIN Offline / Meta extensions
inline constexpr uint16_t kBucp     = 0x0017; // BUCP MD5 Authentication
} // namespace fam

// Key SNAC Subtypes
namespace sub {
// Every family answers a refused request with subtype 0x0001 and a 16-bit code.
inline constexpr uint16_t kError              = 0x0001;

// Generic (0x0001)
inline constexpr uint16_t kGenClientReady     = 0x0002;
inline constexpr uint16_t kGenServerReady     = 0x0003;
inline constexpr uint16_t kGenServiceRequest  = 0x0004;
inline constexpr uint16_t kGenServiceResponse = 0x0005;
inline constexpr uint16_t kGenRateParamsReq   = 0x0006;
inline constexpr uint16_t kGenRateParamsReply = 0x0007;
inline constexpr uint16_t kGenRateParamsAck   = 0x0008;
inline constexpr uint16_t kGenHostVersions    = 0x0018;
inline constexpr uint16_t kGenClientVersions  = 0x0017;
inline constexpr uint16_t kGenMotd            = 0x0013;
inline constexpr uint16_t kGenSetIdle         = 0x0011;
inline constexpr uint16_t kGenUserInfoUpdate  = 0x000F;
inline constexpr uint16_t kGenEvilNotice      = 0x0010; // Someone warned this account

// Locate (0x0002)
inline constexpr uint16_t kLocSetUserInfo     = 0x0004;
inline constexpr uint16_t kLocUserInfoQuery   = 0x0005;
inline constexpr uint16_t kLocUserInfoReply   = 0x0006;

// Buddy (0x0003)
inline constexpr uint16_t kBuddyAdd           = 0x0004;
inline constexpr uint16_t kBuddyArrived       = 0x000B;
inline constexpr uint16_t kBuddyDeparted      = 0x000C;

// ICBM (0x0004)
inline constexpr uint16_t kIcbmSetParams      = 0x0002;
inline constexpr uint16_t kIcbmChannelMsgHost = 0x0006; // Client -> Server IM
inline constexpr uint16_t kIcbmChannelMsgCli  = 0x0007; // Server -> Client IM
inline constexpr uint16_t kIcbmEvilRequest    = 0x0008; // Warn a user
inline constexpr uint16_t kIcbmEvilReply      = 0x0009;
inline constexpr uint16_t kIcbmHostAck        = 0x000C;
inline constexpr uint16_t kIcbmClientEvent    = 0x0014; // Typing notification

// Chat Navigation (0x000D)
inline constexpr uint16_t kNavCreateRoom      = 0x0008;
inline constexpr uint16_t kNavInfo            = 0x0009;

// Chat (0x000E)
inline constexpr uint16_t kChatRoomInfo       = 0x0002;
inline constexpr uint16_t kChatUserJoined     = 0x0003;
inline constexpr uint16_t kChatUserLeft       = 0x0004;
inline constexpr uint16_t kChatMsgHost        = 0x0005;
inline constexpr uint16_t kChatMsgCli         = 0x0006;

// BART (0x0010)
inline constexpr uint16_t kBartUpload         = 0x0002;
inline constexpr uint16_t kBartDownloadReq    = 0x0004;
inline constexpr uint16_t kBartDownloadReply  = 0x0005;

// Feedbag / SSI (0x0013)
inline constexpr uint16_t kSsiRightsQuery     = 0x0002;
inline constexpr uint16_t kSsiQuery           = 0x0004;
inline constexpr uint16_t kSsiReply           = 0x0006;
inline constexpr uint16_t kSsiUse             = 0x0007;
inline constexpr uint16_t kSsiInsert          = 0x0008;
inline constexpr uint16_t kSsiUpdate          = 0x0009;
inline constexpr uint16_t kSsiDelete          = 0x000A;
inline constexpr uint16_t kSsiStatus          = 0x000E;
inline constexpr uint16_t kSsiStartCluster    = 0x0011;
inline constexpr uint16_t kSsiEndCluster      = 0x0012;

// BUCP Auth (0x0017)
inline constexpr uint16_t kBucpLoginReq       = 0x0002;
inline constexpr uint16_t kBucpLoginReply     = 0x0003;
inline constexpr uint16_t kBucpChallengeReq   = 0x0006;
inline constexpr uint16_t kBucpChallengeReply = 0x0007;
} // namespace sub

// Common TLV tags
namespace tlv {
inline constexpr uint16_t kScreenName      = 0x0001;
inline constexpr uint16_t kRoastedPass     = 0x0002;
inline constexpr uint16_t kClientIdStr     = 0x0003;
inline constexpr uint16_t kErrorUrl        = 0x0004;
inline constexpr uint16_t kReconnectHost   = 0x0005;
inline constexpr uint16_t kAuthCookie      = 0x0006;
inline constexpr uint16_t kErrorCode       = 0x0008;
inline constexpr uint16_t kLanguage        = 0x000F;
inline constexpr uint16_t kCountry         = 0x000E;
inline constexpr uint16_t kClientId        = 0x0016;
inline constexpr uint16_t kClientMajor     = 0x0017;
inline constexpr uint16_t kClientMinor     = 0x0018;
inline constexpr uint16_t kClientPoint     = 0x0019;
inline constexpr uint16_t kClientBuild     = 0x001A;
inline constexpr uint16_t kClientDistId    = 0x0014;
inline constexpr uint16_t kMd5Digest       = 0x0025;
inline constexpr uint16_t kMultiConnFlags  = 0x004A;
// Tells the server that TLV 0x0025 hashes MD5(password), not the password itself.
inline constexpr uint16_t kHashedPassword  = 0x004C;
inline constexpr uint16_t kServiceFamily   = 0x000D;
} // namespace tlv

// Value of tlv::kMultiConnFlags. This client keeps one session per screen name. Sending the flag also
// makes the server say why it ends a session.
inline constexpr uint8_t kOneSession = 0x03;

// Server-side Buddy List item classes and the attributes this client reads or writes.
namespace ssi {
inline constexpr uint16_t kBuddy  = 0x0000;
inline constexpr uint16_t kGroup  = 0x0001;
inline constexpr uint16_t kPermit = 0x0002;
inline constexpr uint16_t kDeny   = 0x0003;
inline constexpr uint16_t kPdInfo = 0x0004; // Which privacy rule is active

inline constexpr uint16_t kAttrPending = 0x0066; // Waiting for the buddy's authorization
inline constexpr uint16_t kAttrOrder   = 0x00C8; // Group members in display order
inline constexpr uint16_t kAttrPdMode  = 0x00CA;
} // namespace ssi

// Values of ssi::kAttrPdMode. They line up with the five choices on the Privacy page.
enum class PrivacyMode : uint8_t {
    PermitAll = 1,
    DenyAll = 2,
    PermitListed = 3,
    DenyListed = 4,
    PermitBuddies = 5,
};

// Charset values in an instant message fragment.
inline constexpr uint16_t kCharsetAscii  = 0x0000;
inline constexpr uint16_t kCharsetUtf16  = 0x0002; // Big-endian
inline constexpr uint16_t kCharsetLatin1 = 0x0003;

// User class bits carried with every presence update.
inline constexpr uint16_t kUserAway     = 0x0020;
inline constexpr uint16_t kUserIcq      = 0x0040;
inline constexpr uint16_t kUserWireless = 0x0080;

// Standard 16-byte OSCAR Capability UUIDs
inline constexpr std::array<uint8_t, 16> kCapBuddyIcon = {
    0x09,0x46,0x13,0x46,0x4C,0x7F,0x11,0xD1,0x82,0x22,0x44,0x45,0x53,0x54,0x00,0x00
};
inline constexpr std::array<uint8_t, 16> kCapDirectIm = {
    0x09,0x46,0x13,0x45,0x4C,0x7F,0x11,0xD1,0x82,0x22,0x44,0x45,0x53,0x54,0x00,0x00
};
inline constexpr std::array<uint8_t, 16> kCapSendFile = {
    0x09,0x46,0x13,0x43,0x4C,0x7F,0x11,0xD1,0x82,0x22,0x44,0x45,0x53,0x54,0x00,0x00
};
inline constexpr std::array<uint8_t, 16> kCapChat = {
    0x74,0x8F,0x24,0x20,0x62,0x87,0x11,0xD1,0x82,0x22,0x44,0x45,0x53,0x54,0x00,0x00
};
inline constexpr std::array<uint8_t, 16> kCapUtf8 = {
    0x09,0x46,0x13,0x4E,0x4C,0x7F,0x11,0xD1,0x82,0x22,0x44,0x45,0x53,0x54,0x00,0x00
};

} // namespace openaim::oscar
