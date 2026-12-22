#pragma once
// Clean-room OSCAR binary framing: FLAP, SNAC, TLV, ICBM (Ch1 HTML + Ch2 Rendezvous),
// SSI Feedbag roster, Chat Room (0x000E), BART Buddy Icons (0x0010), and aim: URIs.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "oscar_defs.h"

namespace openaim::oscar {

class ByteWriter {
public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void u16(uint16_t v) { buf_.push_back(static_cast<uint8_t>(v >> 8)); buf_.push_back(static_cast<uint8_t>(v & 0xFF)); }
    void u32(uint32_t v) {
        buf_.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
        buf_.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
        buf_.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
        buf_.push_back(static_cast<uint8_t>(v & 0xFF));
    }
    void u64(uint64_t v) { u32(static_cast<uint32_t>(v >> 32)); u32(static_cast<uint32_t>(v & 0xFFFFFFFFu)); }
    void bytes(const uint8_t *p, size_t n) { buf_.insert(buf_.end(), p, p + n); }
    void bytes(const std::vector<uint8_t> &v) { buf_.insert(buf_.end(), v.begin(), v.end()); }
    void str(const std::string &s) { buf_.insert(buf_.end(), s.begin(), s.end()); }
    void len8_str(const std::string &s) { u8(static_cast<uint8_t>(s.size())); str(s); }
    void len16_str(const std::string &s) { u16(static_cast<uint16_t>(s.size())); str(s); }
    void tlv(uint16_t tag, const std::vector<uint8_t> &val) { u16(tag); u16(static_cast<uint16_t>(val.size())); bytes(val); }
    void tlv_str(uint16_t tag, const std::string &val) { u16(tag); u16(static_cast<uint16_t>(val.size())); str(val); }
    void tlv_u16(uint16_t tag, uint16_t v) { u16(tag); u16(2); u16(v); }
    void tlv_u32(uint16_t tag, uint32_t v) { u16(tag); u16(4); u32(v); }
    const std::vector<uint8_t> &data() const { return buf_; }
    std::vector<uint8_t> take() { return std::move(buf_); }

private:
    std::vector<uint8_t> buf_;
};

class ByteReader {
public:
    ByteReader(const uint8_t *data, size_t len) : data_(data), len_(len) {}
    explicit ByteReader(const std::vector<uint8_t> &v) : data_(v.data()), len_(v.size()) {}

    size_t remaining() const { return (pos_ <= len_) ? (len_ - pos_) : 0; }
    bool u8(uint8_t &out);
    bool u16(uint16_t &out);
    bool u32(uint32_t &out);
    bool u64(uint64_t &out);
    bool bytes(size_t n, std::vector<uint8_t> &out);
    bool str(size_t n, std::string &out);
    bool len8_str(std::string &out);
    bool len16_str(std::string &out);
    bool skip(size_t n);

private:
    const uint8_t *data_;
    size_t len_;
    size_t pos_ = 0;
};

struct FlapFrame {
    uint8_t channel = kFlapSnacData;
    uint16_t seq = 0;
    std::vector<uint8_t> payload;
};

struct SnacPacket {
    uint16_t family = 0;
    uint16_t subtype = 0;
    uint16_t flags = 0;
    uint32_t requestId = 0;
    std::vector<uint8_t> payload;
};

struct Tlv {
    uint16_t tag = 0;
    std::vector<uint8_t> value;
    std::string as_string() const { return std::string(value.begin(), value.end()); }
    uint16_t as_u16() const;
    uint32_t as_u32() const;
};

// FLAP & SNAC framing
std::vector<uint8_t> encode_flap(const FlapFrame &frame);
// Returns bytes consumed or 0 if incomplete
size_t decode_flap(const uint8_t *buf, size_t len, FlapFrame &out);

std::vector<uint8_t> encode_snac(const SnacPacket &snac);
bool decode_snac(const std::vector<uint8_t> &flapPayload, SnacPacket &out);

std::vector<Tlv> parse_tlvs(const uint8_t *data, size_t len);
std::optional<Tlv> find_tlv(const std::vector<Tlv> &tlvs, uint16_t tag);

// BUCP Auth builders
SnacPacket build_bucp_challenge_request(uint32_t reqId, const std::string &screenName);
SnacPacket build_bucp_login_request(uint32_t reqId,
                                    const std::string &screenName,
                                    const std::string &authKey,
                                    const std::string &password,
                                    bool doubleMd5 = true);

// Legacy FLAP Ch1 ROAST login frame (AIM 2.x / ICQ UIN)
FlapFrame build_roast_signon_flap(uint16_t seq, const std::string &screenNameOrUin, const std::string &password);

// Message text is UTF-8 everywhere in OpenAIM. On the wire each fragment names its own charset.
struct WireText {
    uint16_t charset = kCharsetAscii;
    std::vector<uint8_t> bytes;
};
WireText encode_text(const std::string &utf8);
std::string decode_text(uint16_t charset, const uint8_t *data, size_t len);

// The block that describes a person in presence updates, messages and chat rooms.
struct UserInfo {
    std::string screenName;
    uint16_t warning = 0; // Tenths of a percent
    uint16_t flags = 0;
    uint16_t idleMinutes = 0;
    uint32_t onlineSince = 0; // Seconds since 1970 by the server's clock, or 0 when not given

    bool away() const { return (flags & kUserAway) != 0; }
    int warningPercent() const { return (warning + 5) / 10; }
};
bool read_user_info(ByteReader &reader, UserInfo &out);
// Presence, room arrivals and room departures all carry one or more of these.
std::vector<UserInfo> parse_user_list(const std::vector<uint8_t> &payload);

// ICBM Channel 1 HTML IM (SNAC 0x0004/0x0006 & 0x0007)
struct IcbmMessage {
    uint64_t cookie = 0;
    uint16_t channel = 1;
    std::string screenName;
    std::string htmlText;
    bool isAutoResponse = false;
    UserInfo sender; // Incoming messages only
};

SnacPacket build_icbm_send_im(uint32_t reqId, uint64_t cookie, const std::string &destScreenName, const std::string &htmlText,
                              bool autoResponse = false);
bool parse_icbm_incoming_im(const SnacPacket &snac, IcbmMessage &out);
SnacPacket build_icbm_typing(uint32_t reqId, uint64_t cookie, const std::string &destScreenName, uint16_t eventType);

// Location Profile / Away Message (SNAC 0x0002/0x0004)
SnacPacket build_set_profile_and_away(uint32_t reqId, const std::string &profileHtml, const std::string &awayHtml);

// SSI / Feedbag Buddy List items (SNAC 0x0013/0x0006)
struct FeedbagItem {
    std::string name;
    uint16_t groupId = 0;
    uint16_t itemId = 0;
    uint16_t type = 0; // 0=Buddy, 1=Group, 2=Permit, 3=Deny, 4=PDInfo
    std::vector<Tlv> attributes{};
};

std::vector<uint8_t> encode_tlvs(const std::vector<Tlv> &tlvs);
// Insert, update and delete requests carry bare items. The reply adds a version, count and time.
std::vector<uint8_t> encode_feedbag_items(const std::vector<FeedbagItem> &items);
bool parse_feedbag_items(const std::vector<uint8_t> &payload, std::vector<FeedbagItem> &out);
std::vector<uint8_t> encode_feedbag_reply_payload(const std::vector<FeedbagItem> &items);
bool parse_feedbag_reply_payload(const std::vector<uint8_t> &payload, std::vector<FeedbagItem> &out);

// Chat Room messaging (SNAC 0x000E/0x0005 & 0x0006)
SnacPacket build_chat_send_msg(uint32_t reqId, uint64_t cookie, const std::string &text);
bool parse_chat_incoming_msg(const SnacPacket &snac, std::string &sender, std::string &text);

// A room is addressed by its exchange, cookie and instance. Navigation (0x000D) hands these out.
struct ChatRoom {
    uint16_t exchange = 4;
    std::string cookie;
    uint16_t instance = 0;
    std::string name;
};
SnacPacket build_chat_create_room(uint32_t reqId, uint16_t exchange, const std::string &name);
bool parse_chat_room_reply(const SnacPacket &snac, ChatRoom &out);
// Ask BOS for the address of another service. Chat needs the room, navigation does not.
SnacPacket build_service_request(uint32_t reqId, uint16_t family, const ChatRoom *room = nullptr);

// Words for the codes a server sends. Unknown codes keep their number so a report stays useful.
std::string login_error_text(uint16_t code);
bool is_error(const SnacPacket &snac, uint16_t *code = nullptr);
std::string snac_error_text(uint16_t code);

// aim: URI parser (aim:goim?screenname=X&message=Y, aim:gochat?roomname=Z)
struct AimUri {
    std::string action;
    std::string screenName;
    std::string message;
    std::string roomName;
};

bool parse_aim_uri(const std::string &uri, AimUri &out);

// Normalize AIM screen name (lowercase, strip spaces — canonical OSCAR comparison)
std::string normalize_screen_name(const std::string &sn);

} // namespace openaim::oscar
