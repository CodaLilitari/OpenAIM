#include "md5.h"
#include "oscar_defs.h"

#include <cstring>

namespace openaim::crypto {

namespace {

constexpr uint32_t kS[64] = {
    7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
    5, 9,14,20, 5, 9,14,20, 5, 9,14,20, 5, 9,14,20,
    4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
    6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
};

constexpr uint32_t kK[64] = {
    0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
    0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
    0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
    0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
    0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
    0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
    0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
    0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u
};

inline uint32_t rotl32(uint32_t x, uint32_t c) { return (x << c) | (x >> (32 - c)); }

} // namespace

std::array<uint8_t, 16> md5_bytes(const uint8_t *data, size_t len) {
    uint32_t a0 = 0x67452301u, b0 = 0xefcdab89u, c0 = 0x98badcfeu, d0 = 0x10325476u;
    std::vector<uint8_t> msg(data, data + len);
    uint64_t bitLen = static_cast<uint64_t>(len) * 8ULL;
    msg.push_back(0x80u);
    while ((msg.size() % 64) != 56) msg.push_back(0x00u);
    for (int i = 0; i < 8; ++i) msg.push_back(static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFu));

    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t M[16];
        for (int i = 0; i < 16; ++i) {
            M[i] = static_cast<uint32_t>(msg[off + i * 4]) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 1]) << 8) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 2]) << 16) |
                   (static_cast<uint32_t>(msg[off + i * 4 + 3]) << 24);
        }
        uint32_t A = a0, B = b0, C = c0, D = d0;
        for (uint32_t i = 0; i < 64; ++i) {
            uint32_t F = 0, g = 0;
            if (i < 16)      { F = (B & C) | ((~B) & D); g = i; }
            else if (i < 32) { F = (D & B) | ((~D) & C); g = (5 * i + 1) % 16; }
            else if (i < 48) { F = B ^ C ^ D;            g = (3 * i + 5) % 16; }
            else             { F = C ^ (B | (~D));       g = (7 * i) % 16; }
            F += A + kK[i] + M[g];
            A = D; D = C; C = B; B += rotl32(F, kS[i]);
        }
        a0 += A; b0 += B; c0 += C; d0 += D;
    }

    std::array<uint8_t, 16> out{};
    uint32_t st[4] = {a0, b0, c0, d0};
    for (int i = 0; i < 4; ++i) {
        out[i * 4]     = static_cast<uint8_t>(st[i] & 0xFFu);
        out[i * 4 + 1] = static_cast<uint8_t>((st[i] >> 8) & 0xFFu);
        out[i * 4 + 2] = static_cast<uint8_t>((st[i] >> 16) & 0xFFu);
        out[i * 4 + 3] = static_cast<uint8_t>((st[i] >> 24) & 0xFFu);
    }
    return out;
}

std::array<uint8_t, 16> md5_bytes(const std::string &s) {
    return md5_bytes(reinterpret_cast<const uint8_t *>(s.data()), s.size());
}

std::string md5_hex(const std::string &s) {
    static constexpr char kHex[] = "0123456789abcdef";
    auto d = md5_bytes(s);
    std::string out;
    out.reserve(32);
    for (uint8_t b : d) {
        out.push_back(kHex[(b >> 4) & 0x0Fu]);
        out.push_back(kHex[b & 0x0Fu]);
    }
    return out;
}

std::array<uint8_t, 16> oscar_bucp_md5_hash(const std::string &authKey,
                                            const std::string &password,
                                            bool doubleMd5) {
    std::vector<uint8_t> buf;
    buf.insert(buf.end(), authKey.begin(), authKey.end());
    if (doubleMd5) {
        auto pwHash = md5_bytes(password);
        buf.insert(buf.end(), pwHash.begin(), pwHash.end());
    } else {
        buf.insert(buf.end(), password.begin(), password.end());
    }
    const char *salt = openaim::oscar::kBucpMd5AuthSalt;
    buf.insert(buf.end(), salt, salt + std::strlen(salt));
    return md5_bytes(buf.data(), buf.size());
}

std::vector<uint8_t> oscar_roast_password(const std::string &password) {
    std::vector<uint8_t> out(password.size());
    for (size_t i = 0; i < password.size(); ++i) {
        out[i] = static_cast<uint8_t>(password[i]) ^
                 openaim::oscar::kRoastXorTable[i % openaim::oscar::kRoastXorTable.size()];
    }
    return out;
}

std::string oscar_unroast_password(const std::vector<uint8_t> &roasted) {
    std::string out(roasted.size(), '\0');
    for (size_t i = 0; i < roasted.size(); ++i) {
        out[i] = static_cast<char>(
            roasted[i] ^ openaim::oscar::kRoastXorTable[i % openaim::oscar::kRoastXorTable.size()]);
    }
    return out;
}

} // namespace openaim::crypto
