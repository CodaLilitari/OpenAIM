// What people type must reach the wire with its formatting, and what arrives must look the same.
// Runs on Windows or Wine without a visible window.
#include "../src/aim/rich_text.h"
#include <richedit.h>
#include <cstdio>

using namespace classic;
using openaim::oscar::TextRun;
using openaim::oscar::TextStyle;

namespace {
int failures = 0;
#define CHECK(condition)                                                                      \
    do {                                                                                      \
        if (!(condition)) {                                                                   \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition);                          \
            ++failures;                                                                       \
        }                                                                                     \
    } while (0)

HWND Box() {
    return CreateWindowExW(0, L"RichEdit20W", L"", WS_POPUP | ES_MULTILINE, 0, 0, 400, 200, nullptr, nullptr,
                           GetModuleHandleW(nullptr), nullptr);
}

void Set(HWND box, DWORD mask, DWORD effects, COLORREF color, LONG height, WPARAM scope) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = mask;
    cf.dwEffects = effects;
    cf.crTextColor = cf.crBackColor = color;
    cf.yHeight = height;
    SendMessageW(box, EM_SETCHARFORMAT, scope, reinterpret_cast<LPARAM>(&cf));
}

void Type(HWND box, const wchar_t *text) {
    GoToEnd(box);
    SendMessageW(box, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text));
}

std::string Html(HWND box) { return openaim::oscar::to_aim_html(ReadRuns(box)); }

void Same(const std::vector<TextRun> &a, const std::vector<TextRun> &b, int line) {
    bool ok = a.size() == b.size();
    for (size_t i = 0; ok && i < a.size(); ++i) ok = a[i].text == b[i].text && a[i].style == b[i].style;
    if (ok) return;
    std::printf("FAIL line %d: runs differ\n  %s\n  %s\n", line, openaim::oscar::to_aim_html(a).c_str(),
                openaim::oscar::to_aim_html(b).c_str());
    ++failures;
}
} // namespace

int main() {
    if (!LoadLibraryA("riched20.dll")) {
        std::puts("Rich Edit 2.0 is required.");
        return 2;
    }
    HWND box = Box();
    CHECK(box && ReadRuns(box).empty());
    MakePlain(box);

    // Ordinary typing carries no formatting at all, whatever the alphabet.
    Type(box, L"caf\u00E9 \u041F\u0440\u0438 \u2615 \U0001F600");
    Same(ReadRuns(box), {{"caf\xC3\xA9 \xD0\x9F\xD1\x80\xD0\xB8 \xE2\x98\x95 \xF0\x9F\x98\x80"}}, __LINE__);

    SetWindowTextW(box, L"");
    Type(box, L"one ");
    GoToEnd(box);
    Set(box, CFM_BOLD | CFM_COLOR, CFE_BOLD, RGB(209, 0, 0), 0, SCF_SELECTION);
    SendMessageW(box, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L"two"));
    GoToEnd(box);
    Set(box, CFM_BOLD | CFM_COLOR | CFM_SIZE | CFM_ITALIC, CFE_ITALIC, 0, NextHeight(kPlainHeight, true), SCF_SELECTION);
    SendMessageW(box, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L"\rthree\vfour"));
    TextStyle red, large;
    red.bold = true;
    red.color = 0xD10000;
    large.italic = true;
    large.size = 4;
    CHARRANGE some{1, 5}, after{};
    SendMessageW(box, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&some));
    const std::vector<TextRun> typed = {{"one "}, {"two", red}, {"\nthree\nfour", large}};
    Same(ReadRuns(box), typed, __LINE__);
    SendMessageW(box, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&after));
    CHECK(after.cpMin == 1 && after.cpMax == 5);

    // Over the wire and into another window, twice, to be sure the end of the text is found.
    HWND other = Box();
    const auto received = openaim::oscar::parse_aim_html(Html(box));
    AppendRuns(other, received);
    Same(ReadRuns(other), typed, __LINE__);
    AppendRuns(other, {{" more"}});
    auto runs = ReadRuns(other);
    CHECK(runs.size() == 4 && runs.back().text == " more" && runs.back().style == TextStyle{});

    // The A+ and A- buttons walk through the seven sizes and stop at either end.
    LONG height = kPlainHeight;
    int steps = 0;
    for (LONG next; (next = NextHeight(height, true)) != height; height = next) ++steps;
    CHECK(steps == 4 && height == 720);
    for (steps = 0; NextHeight(height, false) != height; height = NextHeight(height, false)) ++steps;
    CHECK(steps == 6 && height == 160);
    for (int size = 1; size <= 7; ++size) {
        SetWindowTextW(other, L"");
        TextStyle style;
        style.size = size == 3 ? 0 : size;
        AppendRuns(other, {{"x", style}});
        Same(ReadRuns(other), {{"x", style}}, __LINE__);
    }

    // A link shows where it really goes when its words say something else.
    SetWindowTextW(other, L"");
    AppendRuns(other, openaim::oscar::parse_aim_html("<A HREF=\"http://example.com/x\">my bank</A>"));
    runs = ReadRuns(other);
    CHECK(runs.size() == 1 && runs[0].text == "my bank <http://example.com/x>");

    // A long transcript follows the newest line, except for somebody who scrolled up or selected text.
    HWND history = CreateWindowExW(0, L"RichEdit20W", L"", WS_POPUP | WS_VSCROLL | ES_MULTILINE | ES_READONLY, 0, 0, 400, 200,
                                   nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    auto firstLine = [&] { return SendMessageW(history, EM_GETFIRSTVISIBLELINE, 0, 0); };
    auto lastLineShown = [&] {
        POINTL last{};
        SendMessageW(history, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&last), GetWindowTextLengthW(history));
        return last.y > 0 && last.y < 200;
    };
    auto add = [&](const std::string &text) {
        KeepPlace keep(history);
        AppendRuns(history, {{text}});
    };
    for (int i = 0; i < 6; ++i) {
        add("A message\nthat takes\nseveral lines\nof the window\n");
        CHECK(lastLineShown());
    }
    CHECK(firstLine() > 0);
    SendMessageW(history, WM_VSCROLL, SB_TOP, 0);
    SendMessageW(history, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&some));
    SendMessageW(history, WM_VSCROLL, SB_TOP, 0);
    add("Another one\n");
    SendMessageW(history, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&after));
    CHECK(firstLine() == 0 && after.cpMin == 1 && after.cpMax == 5);
    SendMessageW(history, WM_VSCROLL, SB_BOTTOM, 0);
    add("And one more\n");
    CHECK(lastLineShown());

    DestroyWindow(history);
    DestroyWindow(box);
    DestroyWindow(other);
    if (!failures) std::puts("PASS formatted text");
    return failures ? 1 : 0;
}
