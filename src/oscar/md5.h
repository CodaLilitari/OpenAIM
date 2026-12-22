#pragma once
// Clean-room RFC 1321 MD5, BUCP MD5 auth hash (CoolBucky.DLL @ 0x401542D8),
// and legacy ROAST password XOR (AIM 2.x proto.ocm @ 0x11089120).

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace openaim::crypto {

std::array<uint8_t, 16> md5_bytes(const uint8_t *data, size_t len);
std::array<uint8_t, 16> md5_bytes(const std::string &s);
std::string md5_hex(const std::string &s);

// AIM 5.x BUCP MD5 hash (CoolBucky.DLL):
//   doubleMd5=true  (newer clients): MD5(authKey + MD5(password) + "AOL Instant Messenger (SM)"),
//                   announced to the server with an empty TLV 0x004C
//   doubleMd5=false (older clients): MD5(authKey + password + "AOL Instant Messenger (SM)")
std::array<uint8_t, 16> oscar_bucp_md5_hash(const std::string &authKey,
                                            const std::string &password,
                                            bool doubleMd5 = true);

// AIM 2.x / ICQ legacy ROAST XOR (proto.ocm @ 0x11089120)
std::vector<uint8_t> oscar_roast_password(const std::string &password);
std::string oscar_unroast_password(const std::vector<uint8_t> &roasted);

} // namespace openaim::crypto
