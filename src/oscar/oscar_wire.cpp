#include "oscar_wire.h"
#include "md5.h"

#include <algorithm>
#include <cctype>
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
    w.tlv_str(tlv::kClientIdStr, kClientVersionString);
    w.tlv_u16(tlv::kClientId, kClientIdAim59);
    w.tlv_u16(tlv::kClientMajor, kClientMajor);
    w.tlv_u16(tlv::kClientMinor, kClientMinor);
    w.tlv_u16(tlv::kClientPoint, kClientPoint);
    w.tlv_u16(tlv::kClientBuild, kClientBuild);
    w.tlv_u32(tlv::kClientDistId, kClientDistId);
    w.tlv_str(tlv::kLanguage, "en");
    w.tlv_str(tlv::kCountry, "us");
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
    return {kFlapSignon, seq, w.take()};
}

// --- ICBM ---

SnacPacket build_icbm_send_im(uint32_t reqId, uint64_t cookie, const std::string &destScreenName, const std::string &htmlText) {
    // Fragment 0x0501 (capabilities) + Fragment 0x0101 (charset=0, subcharset=0, text)
    ByteWriter msgBlob;
    msgBlob.u8(0x05); msgBlob.u8(0x01); msgBlob.u16(1); msgBlob.u8(0x01);
    msgBlob.u8(0x01); msgBlob.u8(0x01); msgBlob.u16(static_cast<uint16_t>(4 + htmlText.size()));
    msgBlob.u16(0x0000); // ASCII/UTF-8 charset
    msgBlob.u16(0x0000); // default subset
    msgBlob.str(htmlText);

    ByteWriter w;
    w.u64(cookie);
    w.u16(1); // Channel 1: standard instant message
    w.len8_str(destScreenName);
    w.tlv(0x0002, msgBlob.data());
    w.tlv(0x0003, {}); // Request server ACK
    return {fam::kIcbm, sub::kIcbmChannelMsgHost, 0, reqId, w.take()};
}

bool parse_icbm_incoming_im(const SnacPacket &snac, IcbmMessage &out) {
    if (snac.family != fam::kIcbm ||
        (snac.subtype != sub::kIcbmChannelMsgCli && snac.subtype != sub::kIcbmChannelMsgHost)) {
        return false;
    }
    ByteReader r(snac.payload);
    if (!r.u64(out.cookie) || !r.u16(out.channel) || !r.len8_str(out.screenName)) return false;

    std::vector<Tlv> tlvs;
    if (snac.subtype == sub::kIcbmChannelMsgCli) {
        // Incoming includes warnLevel (u16) + numUserInfoTlvs (u16) + userInfoTlvs before message TLVs
        uint16_t warn = 0, userTlvCount = 0;
        if (!r.u16(warn) || !r.u16(userTlvCount)) return false;
        for (uint16_t i = 0; i < userTlvCount; ++i) {
            uint16_t tag = 0, len = 0;
            if (!r.u16(tag) || !r.u16(len) || !r.skip(len)) return false;
        }
    }
    std::vector<uint8_t> rest;
    r.bytes(r.remaining(), rest);
    tlvs = parse_tlvs(rest.data(), rest.size());

    out.isAutoResponse = find_tlv(tlvs, 0x0004).has_value();
    auto msgTlv = find_tlv(tlvs, 0x0002);
    if (!msgTlv) return false;

    ByteReader mr(msgTlv->value);
    while (mr.remaining() >= 4) {
        uint8_t ftype = 0, fver = 0;
        uint16_t flen = 0;
        if (!mr.u8(ftype) || !mr.u8(fver) || !mr.u16(flen)) break;
        if (ftype == 0x01 && fver == 0x01 && flen >= 4) {
            uint16_t cs = 0, subCs = 0;
            if (!mr.u16(cs) || !mr.u16(subCs)) return false;
            return mr.str(flen - 4, out.htmlText);
        } else {
            if (!mr.skip(flen)) break;
        }
    }
    return false;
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

std::vector<uint8_t> encode_feedbag_reply_payload(const std::vector<FeedbagItem> &items) {
    ByteWriter w;
    w.u8(0x00); // SSI version 0
    w.u16(static_cast<uint16_t>(items.size()));
    for (const auto &it : items) {
        w.len16_str(it.name);
        w.u16(it.groupId);
        w.u16(it.itemId);
        w.u16(it.type);
        w.u16(0); // extra TLV bytes = 0
    }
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
        uint16_t extraLen = 0;
        if (!r.len16_str(it.name) || !r.u16(it.groupId) || !r.u16(it.itemId) ||
            !r.u16(it.type) || !r.u16(extraLen) || !r.skip(extraLen)) {
            return false;
        }
        out.push_back(std::move(it));
    }
    return true;
}

// --- Chat Room (0x000E) ---

SnacPacket build_chat_send_msg(uint32_t reqId, uint64_t cookie, const std::string &text) {
    ByteWriter msgTlv;
    msgTlv.tlv_str(0x0001, text);
    msgTlv.tlv_str(0x0002, "us-ascii");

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
    text = txt->as_string();
    return true;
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
