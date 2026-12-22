#include "aim_html.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

namespace openaim::oscar {

namespace {
constexpr size_t kDeepest = 64;

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](char c) { return lower(c); });
    return s;
}

void put_utf8(std::string &out, unsigned long c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (c >> 18));
        out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

// Reads the entity at s[i], which is '&'. A bare ampersand stands for itself.
void read_entity(const std::string &s, size_t &i, std::string &out) {
    size_t end = s.find(';', i);
    if (end != std::string::npos && end - i >= 2 && end - i <= 10) {
        const auto name = s.substr(i + 1, end - i - 1);
        if (name[0] == '#' && name.size() > 1) {
            const bool hex = lower(name[1]) == 'x';
            const auto digits = name.substr(hex ? 2 : 1);
            if (!digits.empty() && digits.find_first_not_of(hex ? "0123456789abcdefABCDEF" : "0123456789") == std::string::npos) {
                auto c = std::strtoul(digits.c_str(), nullptr, hex ? 16 : 10);
                if (c >= 32 && c <= 0x10FFFF && !(c >= 0xD800 && c < 0xE000)) put_utf8(out, c);
                i = end + 1;
                return;
            }
        }
        static const std::map<std::string, unsigned long> known = {
            {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
            {"copy", 0xA9}, {"reg", 0xAE}, {"trade", 0x2122}};
        if (auto found = known.find(lower(name)); found != known.end()) {
            put_utf8(out, found->second);
            i = end + 1;
            return;
        }
    }
    out += '&';
    ++i;
}

std::string plain(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '&') read_entity(s, i, out);
        else out += s[i++];
    }
    return out;
}

// Attributes of the tag body between '<name' and '>'. Values may be quoted or bare.
std::map<std::string, std::string> attributes(const std::string &body) {
    std::map<std::string, std::string> out;
    size_t i = 0;
    const auto space = [&] { while (i < body.size() && std::isspace(static_cast<unsigned char>(body[i]))) ++i; };
    while (true) {
        space();
        size_t start = i;
        while (i < body.size() && body[i] != '=' && !std::isspace(static_cast<unsigned char>(body[i]))) ++i;
        if (i == start) {
            if (i >= body.size()) return out;
            ++i;
            continue;
        }
        auto name = lower(body.substr(start, i - start));
        space();
        std::string value;
        if (i < body.size() && body[i] == '=') {
            ++i;
            space();
            if (i < body.size() && (body[i] == '"' || body[i] == '\'')) {
                const char quote = body[i++];
                size_t end = std::min(body.find(quote, i), body.size());
                value = body.substr(i, end - i);
                i = std::min(end + 1, body.size());
            } else {
                start = i;
                while (i < body.size() && !std::isspace(static_cast<unsigned char>(body[i]))) ++i;
                value = body.substr(start, i - start);
            }
        }
        out.emplace(std::move(name), plain(value));
    }
}

int32_t read_color(const std::string &value, int32_t fallback) {
    if (value.size() != 7 || value[0] != '#' || value.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos)
        return fallback;
    return static_cast<int32_t>(std::strtoul(value.c_str() + 1, nullptr, 16));
}

std::string safe_link(const std::string &value) {
    const auto address = lower(value);
    for (const char *scheme : {"http://", "https://", "ftp://", "mailto:", "aim:"})
        if (address.rfind(scheme, 0) == 0 && std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 33; }))
            return value;
    return {};
}

// End of the tag that starts at s[i], honoring quoted attribute values.
size_t tag_end(const std::string &s, size_t i) {
    if (s.compare(i, 4, "<!--") == 0) {
        size_t end = s.find("-->", i + 4);
        return end == std::string::npos ? end : end + 2;
    }
    char quote = 0;
    for (; i < s.size(); ++i) {
        if (quote) quote = s[i] == quote ? '\0' : quote;
        else if (s[i] == '"' || s[i] == '\'') quote = s[i];
        else if (s[i] == '>') return i;
    }
    return std::string::npos;
}
} // namespace

std::vector<TextRun> parse_aim_html(const std::string &html) {
    std::vector<TextRun> runs;
    TextStyle style;
    std::vector<std::pair<std::string, TextStyle>> open; // Tag and the style to return to
    const bool document = lower(html.substr(0, 200)).find("<html") != std::string::npos;
    auto add = [&](const std::string &text) {
        if (text.empty()) return;
        if (!runs.empty() && runs.back().style == style) runs.back().text += text;
        else runs.push_back({text, style});
    };
    std::string text;
    auto flush = [&] {
        add(text);
        text.clear();
    };
    for (size_t i = 0; i < html.size();) {
        const char c = html[i];
        if (c == '&') {
            read_entity(html, i, text);
            continue;
        }
        if (c == '\r' || c == '\n') {
            // White space in a document. A real line break in plain text.
            i += c == '\r' && i + 1 < html.size() && html[i + 1] == '\n' ? 2 : 1;
            text += document ? ' ' : '\n';
            continue;
        }
        const char next = i + 1 < html.size() ? html[i + 1] : '\0';
        if (c != '<' || !(std::isalpha(static_cast<unsigned char>(next)) || next == '/' || next == '!')) {
            if (static_cast<unsigned char>(c) >= 32 || c == '\t') text += c;
            ++i;
            continue;
        }
        const size_t end = tag_end(html, i);
        if (end == std::string::npos) { // An unfinished tag is text, as in "a <b c"
            text += c;
            ++i;
            continue;
        }
        size_t start = i + 1;
        const bool closing = html[start] == '/';
        if (closing) ++start;
        size_t stop = start;
        while (stop < end && std::isalnum(static_cast<unsigned char>(html[stop]))) ++stop;
        const auto tag = lower(html.substr(start, stop - start));
        i = end + 1;
        if (tag == "br") {
            text += '\n';
            continue;
        }
        if (tag == "hr" || (tag == "p" && !closing)) {
            if (!runs.empty() || !text.empty()) text += '\n';
            continue;
        }
        if (tag != "b" && tag != "strong" && tag != "i" && tag != "em" && tag != "u" && tag != "font" && tag != "a" && tag != "body")
            continue;
        flush();
        if (closing) {
            auto at = std::find_if(open.rbegin(), open.rend(), [&](const auto &entry) { return entry.first == tag; });
            if (at == open.rend()) continue;
            style = at->second;
            open.erase(std::next(at).base(), open.end());
            continue;
        }
        if (open.size() >= kDeepest) continue;
        open.emplace_back(tag, style);
        auto with = attributes(html.substr(stop, end - stop));
        if (tag == "b" || tag == "strong") style.bold = true;
        else if (tag == "i" || tag == "em") style.italic = true;
        else if (tag == "u") style.underline = true;
        else if (tag == "a") style.link = safe_link(with["href"]);
        else if (tag == "font") {
            style.color = read_color(with["color"], style.color);
            style.background = read_color(with["back"], style.background);
            const auto &size = with["size"];
            if (size.size() == 1 && size[0] >= '1' && size[0] <= '7') style.size = size[0] - '0';
        }
    }
    flush();
    return runs;
}

std::string to_aim_html(const std::vector<TextRun> &runs) {
    static const char *hex = "0123456789abcdef";
    auto color = [&](int32_t value) {
        std::string s = "\"#";
        for (int shift = 20; shift >= 0; shift -= 4) s += hex[(value >> shift) & 15];
        return s + '"';
    };
    std::string out = "<HTML><BODY BGCOLOR=\"#ffffff\">";
    for (const auto &run : runs) {
        const auto &style = run.style;
        std::string font;
        if (style.color >= 0) font += " COLOR=" + color(style.color);
        if (style.background >= 0) font += " BACK=" + color(style.background);
        if (style.size) font += " SIZE=" + std::to_string(style.size);
        if (!font.empty()) out += "<FONT" + font + ">";
        const auto link = safe_link(style.link);
        if (!link.empty()) {
            out += "<A HREF=\"";
            for (char c : link) out += c == '"' ? std::string("%22") : c == '&' ? std::string("&amp;") : std::string(1, c);
            out += "\">";
        }
        if (style.bold) out += "<B>";
        if (style.italic) out += "<I>";
        if (style.underline) out += "<U>";
        for (size_t i = 0; i < run.text.size(); ++i) {
            const char c = run.text[i];
            if (c == '&') out += "&amp;";
            else if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else if (c == '\n' || c == '\r') {
                if (c == '\r' && i + 1 < run.text.size() && run.text[i + 1] == '\n') ++i;
                out += "<BR>";
            } else if (static_cast<unsigned char>(c) >= 32 || c == '\t') out += c;
        }
        if (style.underline) out += "</U>";
        if (style.italic) out += "</I>";
        if (style.bold) out += "</B>";
        if (!link.empty()) out += "</A>";
        if (!font.empty()) out += "</FONT>";
    }
    return out + "</BODY></HTML>";
}

std::string aim_html_to_text(const std::string &html) {
    std::string out;
    for (const auto &run : parse_aim_html(html)) out += run.text;
    return out;
}

} // namespace openaim::oscar
