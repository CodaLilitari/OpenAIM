// Feeds arbitrary bytes to everything that reads network data. Optional, needs Clang:
//   cmake -S . -B build-fuzz -DOPENAIM_FUZZ=ON -DCMAKE_CXX_COMPILER=clang++ && cmake --build build-fuzz --target fuzz_oscar
//   build-fuzz/fuzz_oscar -max_total_time=60
#include <cstddef>
#include <cstdint>
#include <cstdlib>

#include "aim_html.h"
#include "oscar_wire.h"

using namespace openaim::oscar;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    FlapFrame frame{};
    decode_flap(data, size, frame);
    std::vector<uint8_t> bytes(data, data + size);
    SnacPacket snac{};
    if (decode_snac(bytes, snac)) {
        for (uint16_t subtype : {sub::kIcbmChannelMsgCli, sub::kIcbmChannelMsgHost}) {
            IcbmMessage message{};
            snac.family = fam::kIcbm;
            snac.subtype = subtype;
            parse_icbm_incoming_im(snac, message);
        }
        std::string sender, text;
        snac.family = fam::kChat;
        snac.subtype = sub::kChatMsgCli;
        parse_chat_incoming_msg(snac, sender, text);
        ChatRoom room{};
        snac.family = fam::kChatNav;
        snac.subtype = sub::kNavInfo;
        parse_chat_room_reply(snac, room);
    }
    parse_user_list(bytes);
    std::vector<FeedbagItem> items;
    parse_feedbag_reply_payload(bytes, items);
    if (parse_feedbag_items(bytes, items)) {
        std::vector<FeedbagItem> again;
        if (!parse_feedbag_items(encode_feedbag_items(items), again) || again.size() != items.size()) std::abort();
    }
    for (uint16_t charset = 0; charset < 4; ++charset) {
        // Whatever comes in must leave as text this client can send again unchanged.
        auto text = decode_text(charset, data, size);
        auto wire = encode_text(text);
        if (decode_text(wire.charset, wire.bytes.data(), wire.bytes.size()) != text) std::abort();
    }
    const std::string html(bytes.begin(), bytes.end());
    auto runs = parse_aim_html(html);
    auto once = to_aim_html(runs);
    if (to_aim_html(parse_aim_html(once)) != once) std::abort();
    AimUri uri{};
    parse_aim_uri(html, uri);
    return 0;
}
