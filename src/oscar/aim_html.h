#pragma once
// The small HTML dialect AIM uses for messages, away messages and profiles. Text is UTF-8.

#include <cstdint>
#include <string>
#include <vector>

namespace openaim::oscar {

struct TextStyle {
    bool bold = false, italic = false, underline = false;
    int32_t color = -1, background = -1; // 0xRRGGBB, or -1 for the reader's own colors
    int size = 0;                        // 1 to 7 as in <FONT SIZE>, or 0 when not given
    std::string link{};                  // Web, mail and aim: addresses only

    bool operator==(const TextStyle &o) const {
        return bold == o.bold && italic == o.italic && underline == o.underline && color == o.color &&
               background == o.background && size == o.size && link == o.link;
    }
};

struct TextRun {
    std::string text;
    TextStyle style{};
};

// Accepts anything a stranger sends. Unknown tags disappear and their text stays. Line breaks are '\n'.
std::vector<TextRun> parse_aim_html(const std::string &html);
std::string to_aim_html(const std::vector<TextRun> &runs);
std::string aim_html_to_text(const std::string &html);

} // namespace openaim::oscar
