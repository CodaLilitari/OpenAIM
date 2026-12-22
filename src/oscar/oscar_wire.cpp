#include "oscar_wire.h"
#include "md5.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace openaim::oscar {

// --- ByteReader ---

bool ByteReader::u8(uint8_t &out) {
    if (remaining() < 1) return false;
    out = data_[pos_++];
    return true;
}

bool ByteReader::u16(uint16_t &out) {
    if (remaining() < 2) return false;
    out = static_cast<uint16_t>((static_cast<uint16_t>(data_[pos_]) << 8) | data_[pos_ + 1]);
    pos_ += 2;
    return true;
}

bool ByteReader::u32(uint32_t &out) {
    if (remaining() < 4) return false;
    out = (static_cast<uint32_t>(data_[pos_]) << 24) |
          (static_cast<uint32_t>(data_[pos_ + 1]) << 16) |
          (static_cast<uint32_t>(data_[pos_ + 2]) << 8) |
          static_cast<uint32_t>(data_[pos_ + 3]);
    pos_ += 4;
    return true;
}

bool ByteReader::u64(uint64_t &out) {
    uint32_t hi = 0, lo = 0;
    if (!u32(hi) || !u32(lo)) return false;
    out = (static_cast<uint64_t>(hi) << 32) | lo;
    return true;
}

bool ByteReader::bytes(size_t n, std::vector<uint8_t> &out) {
    if (remaining() < n) return false;
    out.assign(data_ + pos_, data_ + pos_ + n);
    pos_ += n;
    return true;
}

bool ByteReader::str(size_t n, std::string &out) {
    if (remaining() < n) return false;
    out.assign(reinterpret_cast<const char *>(data_ + pos_), n);
    pos_ += n;
    return true;
}

bool ByteReader::len8_str(std::string &out) {
    uint8_t n = 0;
    return u8(n) && str(n, out);
}

bool ByteReader::len16_str(std::string &out) {
    uint16_t n = 0;
    return u16(n) && str(n, out);
}

bool ByteReader::skip(size_t n) {
    if (remaining() < n) return false;
    pos_ += n;
    return true;
}

// --- Tlv ---

uint16_t Tlv::as_u16() const {
    if (value.size() < 2) return 0;
    return static_cast<uint16_t>((static_cast<uint16_t>(value[0]) << 8) | value[1]);
}

uint32_t Tlv::as_u32() const {
    if (value.size() < 4) return 0;
    return (static_cast<uint32_t>(value[0]) << 24) |
           (static_cast<uint32_t>(value[1]) << 16) |
           (static_cast<uint32_t>(value[2]) << 8) |
           static_cast<uint32_t>(value[3]);
}

// --- FLAP & SNAC ---

std::vector<uint8_t> encode_flap(const FlapFrame &frame) {
    ByteWriter w;
    w.u8(kFlapSentinel);
    w.u8(frame.channel);
    w.u16(frame.seq);
    w.u16(static_cast<uint16_t>(frame.payload.size()));
    w.bytes(frame.payload);
    return w.take();
}

size_t decode_flap(const uint8_t *buf, size_t len, FlapFrame &out) {
    if (!buf || len < 6) return 0;
    if (buf[0] != kFlapSentinel) return 0;
    uint16_t payLen = static_cast<uint16_t>((static_cast<uint16_t>(buf[4]) << 8) | buf[5]);
    if (len < 6u + payLen) return 0;
    out.channel = buf[1];
    out.seq     = static_cast<uint16_t>((static_cast<uint16_t>(buf[2]) << 8) | buf[3]);
    out.payload.assign(buf + 6, buf + 6 + payLen);
    return 6u + payLen;
}

std::vector<uint8_t> encode_snac(const SnacPacket &snac) {
    ByteWriter w;
    w.u16(snac.family);
    w.u16(snac.subtype);
    w.u16(snac.flags);
    w.u32(snac.requestId);
    w.bytes(snac.payload);
    return w.take();
}

bool decode_snac(const std::vector<uint8_t> &flapPayload, SnacPacket &out) {
    ByteReader r(flapPayload);
    if (!r.u16(out.family) || !r.u16(out.subtype) || !r.u16(out.flags) || !r.u32(out.requestId)) {
        return false;
    }
    // If flags bit 15 (0x8000) is set, an optional length-prefixed sub-header precedes the payload
    if (out.flags & 0x8000u) {
        uint16_t extraLen = 0;
        if (!r.u16(extraLen) || !r.skip(extraLen)) return false;
    }
    return r.bytes(r.remaining(), out.payload);
}

std::vector<Tlv> parse_tlvs(const uint8_t *data, size_t len) {
    std::vector<Tlv> out;
    ByteReader r(data, len);
    while (r.remaining() >= 4) {
        uint16_t tag = 0, tlen = 0;
        if (!r.u16(tag) || !r.u16(tlen)) break;
        std::vector<uint8_t> val;
        if (!r.bytes(tlen, val)) break;
        out.push_back({tag, std::move(val)});
    }
    return out;
}

std::optional<Tlv> find_tlv(const std::vector<Tlv> &tlvs, uint16_t tag) {
    for (const auto &t : tlvs) {
        if (t.tag == tag) return t;
    }
    return std::nullopt;
}

// --- BUCP & ROAST Auth ---

SnacPacket build_bucp_challenge_request(uint32_t reqId, const std::string &screenName) {
    ByteWriter w;
    w.tlv_str(tlv::kScreenName, screenName);
    w.tlv(0x004B, {}); // Request secure/weak MD5 flag
    w.tlv(0x005A, {});
    return {fam::kBucp, sub::kBucpChallengeReq, 0, reqId, w.take()};
}

SnacPacket build_bucp_login_request(uint32_t reqId,
                                    const std::string &screenName,
                                    const std::string &authKey,
                                    const std::string &password,
                                    bool doubleMd5) {
    auto digest = openaim::crypto::oscar_bucp_md5_hash(authKey, password, doubleMd5);
    ByteWriter w;
    w.tlv_str(tlv::kScreenName, screenName);
    w.tlv(tlv::kMd5Digest, std::vector<uint8_t>(digest.begin(), digest.end()));
    if (doubleMd5) w.tlv(tlv::kHashedPassword, {});
    w.tlv_str(tlv::kClientIdStr, kClientVersionString);
    w.tlv_u16(tlv::kClientId, kClientIdAim59);
    w.tlv_u16(tlv::kClientMajor, kClientMajor);
    w.tlv_u16(tlv::kClientMinor, kClientMinor);
    w.tlv_u16(tlv::kClientPoint, kClientPoint);
    w.tlv_u16(tlv::kClientBuild, kClientBuild);
    w.tlv_u32(tlv::kClientDistId, kClientDistId);
    w.tlv_str(tlv::kLanguage, "en");
    w.tlv_str(tlv::kCountry, "us");
    w.tlv(tlv::kMultiConnFlags, {kOneSession});
    return {fam::kBucp, sub::kBucpLoginReq, 0, reqId, w.take()};
}

FlapFrame build_roast_signon_flap(uint16_t seq, const std::string &screenNameOrUin, const std::string &password) {
    ByteWriter w;
    w.u32(0x00000001u); // FLAP version 1
    w.tlv_str(tlv::kScreenName, screenNameOrUin);
    w.tlv(tlv::kRoastedPass, openaim::crypto::oscar_roast_password(password));
    w.tlv_str(tlv::kClientIdStr, kClientVersionString);
    w.tlv_u16(tlv::kClientId, kClientIdAim59);
    w.tlv_u16(tlv::kClientMajor, kClientMajor);
    w.tlv_u16(tlv::kClientMinor, kClientMinor);
    w.tlv_u16(tlv::kClientPoint, kClientPoint);
    w.tlv_u16(tlv::kClientBuild, kClientBuild);
    w.tlv_str(tlv::kLanguage, "en");
    w.tlv_str(tlv::kCountry, "us");
    w.tlv(tlv::kMultiConnFlags, {kOneSession});
    return {kFlapSignon, seq, w.take()};
}

// --- Text ---

namespace {
void append_utf8(std::string &out, uint32_t c) {
    if (c < 0x80) {
        out.push_back(static_cast<char>(c));
    } else if (c < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (c >> 6)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else if (c < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (c >> 12)));
        out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (c >> 18)));
        out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
    }
}

// Reads one code point and advances. Malformed input yields U+FFFD and moves on by one byte.
uint32_t next_utf8(const std::string &s, size_t &i) {
    const auto lead = static_cast<uint8_t>(s[i++]);
    if (lead < 0x80) return lead;
    const size_t extra = lead >= 0xC2 && lead < 0xE0 ? 1 : lead >= 0xE0 && lead < 0xF0 ? 2
                       : lead >= 0xF0 && lead < 0xF5 ? 3 : 0;
    if (!extra || s.size() - i < extra) return 0xFFFD;
    uint32_t c = lead & (0x3Fu >> extra);
    for (size_t n = 0; n < extra; ++n) {
        const auto next = static_cast<uint8_t>(s[i + n]);
        if ((next & 0xC0) != 0x80) return 0xFFFD;
        c = (c << 6) | (next & 0x3Fu);
    }
    static constexpr uint32_t least[] = {0, 0x80, 0x800, 0x10000};
    if (c < least[extra] || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return 0xFFFD;
    i += extra;
    return c;
}

bool plain_ascii(const std::string &s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return c < 0x80; });
}

std::vector<uint8_t> to_utf16be(const std::string &utf8) {
    ByteWriter w;
    for (size_t i = 0; i < utf8.size();) {
        uint32_t c = next_utf8(utf8, i);
        if (c >= 0x10000) {
            c -= 0x10000;
            w.u16(static_cast<uint16_t>(0xD800 | (c >> 10)));
            c = 0xDC00 | (c & 0x3FF);
        }
        w.u16(static_cast<uint16_t>(c));
    }
    return w.take();
}
} // namespace

WireText encode_text(const std::string &utf8) {
    if (plain_ascii(utf8)) return {kCharsetAscii, std::vector<uint8_t>(utf8.begin(), utf8.end())};
    return {kCharsetUtf16, to_utf16be(utf8)};
}

std::string decode_text(uint16_t charset, const uint8_t *data, size_t len) {
    std::string out;
    if (charset == kCharsetUtf16) {
        for (size_t i = 0; i + 1 < len; i += 2) {
            uint32_t c = static_cast<uint32_t>(data[i] << 8 | data[i + 1]);
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < len) {
                uint32_t low = static_cast<uint32_t>(data[i + 2] << 8 | data[i + 3]);
                if (low >= 0xDC00 && low < 0xE000) {
                    c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                    i += 2;
                }
            }
            append_utf8(out, c >= 0xD800 && c < 0xE000 ? 0xFFFD : c);
        }
        return out;
    }
    // Some clients label UTF-8 as ASCII. Accept it when it is valid, otherwise treat bytes as Latin-1.
    if (charset != kCharsetLatin1 && len) {
        std::string raw(reinterpret_cast<const char *>(data), len);
        bool valid = true;
        for (size_t i = 0; valid && i < raw.size();) {
            size_t before = i;
            valid = next_utf8(raw, i) != 0xFFFD || raw.compare(before, 3, "\xEF\xBF\xBD") == 0;
        }
        if (valid) return raw;
    }
    for (size_t i = 0; i < len; ++i) append_utf8(out, data[i]);
    return out;
}

// --- People ---

bool read_user_info(ByteReader &r, UserInfo &out) {
    out = {};
    uint16_t count = 0;
    if (!r.len8_str(out.screenName) || !r.u16(out.warning) || !r.u16(count)) return false;
    for (uint16_t i = 0; i < count; ++i) {
        Tlv t{};
        uint16_t len = 0;
        if (!r.u16(t.tag) || !r.u16(len) || !r.bytes(len, t.value)) return false;
        if (t.tag == 0x0001) {
            // Newer servers widen the class to 32 bits. The bits used here stay in the low half.
            out.flags = t.value.size() >= 4 ? static_cast<uint16_t>(t.as_u32()) : t.as_u16();
        } else if (t.tag == 0x0003) {
            out.onlineSince = t.as_u32();
        } else if (t.tag == 0x0004) {
            out.idleMinutes = t.as_u16();
        }
    }
    return true;
}

std::vector<UserInfo> parse_user_list(const std::vector<uint8_t> &payload) {
    std::vector<UserInfo> people;
    ByteReader r(payload);
    UserInfo one;
    while (r.remaining() && read_user_info(r, one)) people.push_back(one);
    return people;
}

// --- ICBM ---

SnacPacket build_icbm_send_im(uint32_t reqId, uint64_t cookie, const std::string &destScreenName, const std::string &htmlText,
                              bool autoResponse) {
    // Fragment 0x0501 (features) then fragment 0x0101 (charset, language, text)
    auto text = encode_text(htmlText);
    ByteWriter msgBlob;
    msgBlob.u8(0x05); msgBlob.u8(0x01); msgBlob.u16(1); msgBlob.u8(0x01);
    msgBlob.u8(0x01); msgBlob.u8(0x01); msgBlob.u16(static_cast<uint16_t>(4 + text.bytes.size()));
    msgBlob.u16(text.charset);
    msgBlob.u16(0x0000);
    msgBlob.bytes(text.bytes);

    ByteWriter w;
    w.u64(cookie);
    w.u16(1); // Channel 1: standard instant message
    w.len8_str(destScreenName);
    w.tlv(0x0002, msgBlob.data());
    if (autoResponse) w.tlv(0x0004, {}); // An away reply. The server sends no ACK for these.
    else w.tlv(0x0003, {}); // Request server ACK
    return {fam::kIcbm, sub::kIcbmChannelMsgHost, 0, reqId, w.take()};
}

bool parse_icbm_incoming_im(const SnacPacket &snac, IcbmMessage &out) {
    if (snac.family != fam::kIcbm ||
        (snac.subtype != sub::kIcbmChannelMsgCli && snac.subtype != sub::kIcbmChannelMsgHost)) {
        return false;
    }
    out = {};
    ByteReader r(snac.payload);
    if (!r.u64(out.cookie) || !r.u16(out.channel)) return false;
    if (snac.subtype == sub::kIcbmChannelMsgCli) {
        // An incoming message describes its sender before the message TLVs.
        if (!read_user_info(r, out.sender)) return false;
        out.screenName = out.sender.screenName;
    } else if (!r.len8_str(out.screenName)) {
        return false;
    }
    std::vector<uint8_t> rest;
    r.bytes(r.remaining(), rest);
    auto tlvs = parse_tlvs(rest.data(), rest.size());

    out.isAutoResponse = find_tlv(tlvs, 0x0004).has_value();
    auto msgTlv = find_tlv(tlvs, 0x0002);
    if (!msgTlv) return false;

    // A message can arrive in several fragments, each with its own charset.
    bool found = false;
    ByteReader mr(msgTlv->value);
    while (mr.remaining() >= 4) {
        uint8_t ftype = 0, fver = 0;
        uint16_t flen = 0;
        std::vector<uint8_t> body;
        if (!mr.u8(ftype) || !mr.u8(fver) || !mr.u16(flen) || !mr.bytes(flen, body)) break;
        if (ftype != 0x01 || body.size() < 4) continue;
        auto charset = static_cast<uint16_t>(body[0] << 8 | body[1]);
        out.htmlText += decode_text(charset, body.data() + 4, body.size() - 4);
        found = true;
    }
    return found;
}

SnacPacket build_icbm_typing(uint32_t reqId, uint64_t cookie, const std::string &destScreenName, uint16_t eventType) {
    ByteWriter w;
    w.u64(cookie);
    w.u16(1);
    w.len8_str(destScreenName);
    w.u16(eventType); // 0=finished, 1=typed, 2=typing
    return {fam::kIcbm, sub::kIcbmClientEvent, 0, reqId, w.take()};
}

// --- Location Profile / Away Message ---

SnacPacket build_set_profile_and_away(uint32_t reqId, const std::string &profileHtml, const std::string &awayHtml) {
    ByteWriter caps;
    caps.bytes(kCapBuddyIcon.data(), 16);
    caps.bytes(kCapDirectIm.data(), 16);
    caps.bytes(kCapSendFile.data(), 16);
    caps.bytes(kCapChat.data(), 16);
    caps.bytes(kCapUtf8.data(), 16);

    ByteWriter w;
    w.tlv_str(0x0001, "text/aolrtf; charset=\"us-ascii\"");
    w.tlv_str(0x0002, profileHtml);
    w.tlv_str(0x0003, "text/aolrtf; charset=\"us-ascii\"");
    w.tlv_str(0x0004, awayHtml);
    w.tlv(0x0005, caps.data());
    return {fam::kLocate, sub::kLocSetUserInfo, 0, reqId, w.take()};
}

// --- SSI / Feedbag ---

std::vector<uint8_t> encode_tlvs(const std::vector<Tlv> &tlvs) {
    ByteWriter w;
    for (const auto &t : tlvs) w.tlv(t.tag, t.value);
    return w.take();
}

std::vector<uint8_t> encode_feedbag_items(const std::vector<FeedbagItem> &items) {
    ByteWriter w;
    for (const auto &it : items) {
        w.len16_str(it.name);
        w.u16(it.groupId);
        w.u16(it.itemId);
        w.u16(it.type);
        auto extra = encode_tlvs(it.attributes);
        w.u16(static_cast<uint16_t>(extra.size()));
        w.bytes(extra);
    }
    return w.take();
}

namespace {
bool read_feedbag_item(ByteReader &r, FeedbagItem &it) {
    uint16_t extraLen = 0;
    std::vector<uint8_t> extra;
    if (!r.len16_str(it.name) || !r.u16(it.groupId) || !r.u16(it.itemId) || !r.u16(it.type) ||
        !r.u16(extraLen) || !r.bytes(extraLen, extra)) {
        return false;
    }
    it.attributes = parse_tlvs(extra.data(), extra.size());
    return true;
}
} // namespace

bool parse_feedbag_items(const std::vector<uint8_t> &payload, std::vector<FeedbagItem> &out) {
    out.clear();
    ByteReader r(payload);
    while (r.remaining()) {
        FeedbagItem it{};
        if (!read_feedbag_item(r, it)) return false;
        out.push_back(std::move(it));
    }
    return true;
}

std::vector<uint8_t> encode_feedbag_reply_payload(const std::vector<FeedbagItem> &items) {
    ByteWriter w;
    w.u8(0x00); // SSI version 0
    w.u16(static_cast<uint16_t>(items.size()));
    w.bytes(encode_feedbag_items(items));
    w.u32(0x69420000u); // last-modified unix timestamp
    return w.take();
}

bool parse_feedbag_reply_payload(const std::vector<uint8_t> &payload, std::vector<FeedbagItem> &out) {
    out.clear();
    ByteReader r(payload);
    uint8_t ver = 0;
    uint16_t count = 0;
    if (!r.u8(ver) || !r.u16(count)) return false;
    for (uint16_t i = 0; i < count; ++i) {
        FeedbagItem it{};
        if (!read_feedbag_item(r, it)) return false;
        out.push_back(std::move(it));
    }
    return true;
}

// --- Chat Room (0x000E) ---

SnacPacket build_chat_send_msg(uint32_t reqId, uint64_t cookie, const std::string &text) {
    auto wire = encode_text(text);
    ByteWriter msgTlv;
    msgTlv.tlv(0x0001, wire.bytes);
    msgTlv.tlv_str(0x0002, wire.charset == kCharsetUtf16 ? "unicode-2-0" : "us-ascii");
    msgTlv.tlv_str(0x0003, "en");

    ByteWriter w;
    w.u64(cookie);
    w.u16(3); // Chat channel 3
    w.tlv(0x0001, {}); // Public chat room message
    w.tlv(0x0005, msgTlv.data());
    return {fam::kChat, sub::kChatMsgHost, 0, reqId, w.take()};
}

bool parse_chat_incoming_msg(const SnacPacket &snac, std::string &sender, std::string &text) {
    if (snac.family != fam::kChat || (snac.subtype != sub::kChatMsgCli && snac.subtype != sub::kChatMsgHost)) {
        return false;
    }
    ByteReader r(snac.payload);
    uint64_t cookie = 0;
    uint16_t ch = 0;
    if (!r.u64(cookie) || !r.u16(ch)) return false;
    std::vector<uint8_t> rest;
    r.bytes(r.remaining(), rest);
    auto tlvs = parse_tlvs(rest.data(), rest.size());

    sender.clear();
    if (auto sTlv = find_tlv(tlvs, 0x0003)) {
        ByteReader sr(sTlv->value);
        sr.len8_str(sender);
    }
    auto mTlv = find_tlv(tlvs, 0x0005);
    if (!mTlv) return false;
    auto inner = parse_tlvs(mTlv->value.data(), mTlv->value.size());
    auto txt = find_tlv(inner, 0x0001);
    if (!txt) return false;
    auto encoding = find_tlv(inner, 0x0002);
    auto label = encoding ? encoding->as_string() : std::string();
    std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    auto charset = label.rfind("unicode", 0) == 0 ? kCharsetUtf16
                 : label.rfind("iso-8859", 0) == 0 ? kCharsetLatin1 : kCharsetAscii;
    text = decode_text(charset, txt->value.data(), txt->value.size());
    return true;
}

SnacPacket build_chat_create_room(uint32_t reqId, uint16_t exchange, const std::string &name) {
    ByteWriter w;
    w.u16(exchange);
    w.len8_str("create"); // Joins the room of this name, or makes it on a private exchange
    w.u16(0xFFFF);        // Newest instance
    w.u8(0x01);           // Detail level
    w.u16(3);
    w.tlv_str(0x00D3, name);
    w.tlv_str(0x00D6, "us-ascii");
    w.tlv_str(0x00D7, "en");
    return {fam::kChatNav, sub::kNavCreateRoom, 0, reqId, w.take()};
}

bool parse_chat_room_reply(const SnacPacket &snac, ChatRoom &out) {
    if (snac.family != fam::kChatNav || snac.subtype != sub::kNavInfo) return false;
    auto tlvs = parse_tlvs(snac.payload.data(), snac.payload.size());
    auto info = find_tlv(tlvs, 0x0004);
    if (!info) return false;
    ByteReader r(info->value);
    uint8_t detail = 0;
    uint16_t count = 0;
    if (!r.u16(out.exchange) || !r.len8_str(out.cookie) || !r.u16(out.instance) || !r.u8(detail) ||
        !r.u16(count)) {
        return false;
    }
    std::vector<uint8_t> rest;
    r.bytes(r.remaining(), rest);
    if (auto name = find_tlv(parse_tlvs(rest.data(), rest.size()), 0x00D3)) out.name = name->as_string();
    return !out.cookie.empty();
}

SnacPacket build_service_request(uint32_t reqId, uint16_t family, const ChatRoom *room) {
    ByteWriter w;
    w.u16(family);
    if (room) {
        ByteWriter where;
        where.u16(room->exchange);
        where.len8_str(room->cookie);
        where.u16(room->instance);
        w.tlv(0x0001, where.data());
    }
    return {fam::kGeneric, sub::kGenServiceRequest, 0, reqId, w.take()};
}

// --- Errors ---

bool is_error(const SnacPacket &snac, uint16_t *code) {
    if (snac.subtype != sub::kError) return false;
    ByteReader r(snac.payload);
    uint16_t value = 0;
    r.u16(value);
    if (code) *code = value;
    return true;
}

std::string login_error_text(uint16_t code) {
    switch (code) {
        case 0x0001: return "That screen name is not registered on this server.";
        case 0x0004:
        case 0x0005: return "The screen name or password is incorrect.";
        case 0x0006: return "The server could not read the sign-on request.";
        case 0x0007: return "That account is not valid.";
        case 0x0008: return "That account has been deleted.";
        case 0x0009: return "That account has expired.";
        case 0x0011: return "That account is suspended.";
        case 0x0018:
        case 0x001D: return "You are signing on too often. Wait a few minutes, then try again.";
        case 0x0019: return "Your warning level is too high to sign on. Try again later.";
        case 0x001C: return "The server does not accept this client version.";
        default: return "The server refused the sign-on (code " + std::to_string(code) + ").";
    }
}

std::string snac_error_text(uint16_t code) {
    switch (code) {
        case 0x0002:
        case 0x0003: return "You are sending too quickly. Wait a moment, then try again.";
        case 0x0004: return "That person is not signed on.";
        case 0x0005:
        case 0x0006:
        case 0x0008: return "This server does not offer that service.";
        case 0x000A: return "The other person's client refused the request.";
        case 0x000B: return "The message is too long.";
        case 0x000D: return "The server declined the request.";
        case 0x000F: return "Your account does not allow that.";
        case 0x0010: return "That person is on your block list.";
        case 0x0011: return "Your warning level is too high.";
        case 0x0012: return "That person's warning level is too high.";
        case 0x0013: return "That person is temporarily unavailable.";
        case 0x0014: return "Nothing on the server matches that name.";
        case 0x0015: return "Your list on the server is full.";
        default: return "The server refused the request (code " + std::to_string(code) + ").";
    }
}

// --- aim: URI parser ---

namespace {
std::string url_decode(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') { out.push_back(' '); }
        else if (s[i] == '%' && i + 2 < s.size()) {
            char hex[3] = {s[i+1], s[i+2], 0};
            out.push_back(static_cast<char>(std::strtoul(hex, nullptr, 16)));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}
} // namespace

bool parse_aim_uri(const std::string &uri, AimUri &out) {
    out = {};
    if (uri.size() < 5) return false;
    std::string lower = uri.substr(0, 4);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower != "aim:") return false;

    size_t q = uri.find('?', 4);
    out.action = (q == std::string::npos) ? uri.substr(4) : uri.substr(4, q - 4);
    std::transform(out.action.begin(), out.action.end(), out.action.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (q == std::string::npos) return !out.action.empty();

    size_t pos = q + 1;
    while (pos < uri.size()) {
        size_t amp = uri.find('&', pos);
        std::string kv = (amp == std::string::npos) ? uri.substr(pos) : uri.substr(pos, amp - pos);
        size_t eq = kv.find('=');
        if (eq != std::string::npos) {
            std::string k = kv.substr(0, eq);
            std::string v = url_decode(kv.substr(eq + 1));
            std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (k == "screenname") out.screenName = v;
            else if (k == "message") out.message = v;
            else if (k == "roomname") out.roomName = v;
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return !out.action.empty();
}

std::string normalize_screen_name(const std::string &sn) {
    std::string out;
    for (unsigned char c : sn) {
        if (c != ' ') out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

} // namespace openaim::oscar
