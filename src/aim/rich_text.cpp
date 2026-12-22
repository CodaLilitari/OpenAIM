#define NOMINMAX
#include "rich_text.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>

namespace classic {
using openaim::oscar::TextRun;
using openaim::oscar::TextStyle;

namespace {
std::wstring Decode(const std::string &text, UINT page) {
    int n = MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(n, 0)), L'\0');
    MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

std::string Encode(const std::wstring &text, UINT page) {
    int n = WideCharToMultiByte(page, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(std::max(n, 0)), '\0');
    WideCharToMultiByte(page, 0, text.data(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// Twips for <FONT SIZE> 1 to 7. Size 3 is the ordinary text of this window.
constexpr LONG sizes[] = {160, 200, kPlainHeight, 280, 360, 480, 720};

size_t Nearest(LONG height) {
    auto at = std::min_element(std::begin(sizes), std::end(sizes), [&](LONG a, LONG b) {
        return std::labs(a - height) < std::labs(b - height);
    });
    return static_cast<size_t>(at - std::begin(sizes));
}

int32_t Rgb(COLORREF c) { return GetRValue(c) << 16 | GetGValue(c) << 8 | GetBValue(c); }
COLORREF Ref(int32_t rgb) { return RGB(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255); }

TextStyle StyleAt(HWND edit, LONG at) {
    CHARRANGE one{at, at + 1};
    SendMessageW(edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&one));
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    SendMessageW(edit, EM_GETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
    TextStyle style;
    style.bold = cf.dwEffects & CFE_BOLD;
    style.italic = cf.dwEffects & CFE_ITALIC;
    style.underline = cf.dwEffects & CFE_UNDERLINE;
    if (!(cf.dwEffects & CFE_AUTOCOLOR) && cf.crTextColor) style.color = Rgb(cf.crTextColor);
    if (!(cf.dwEffects & CFE_AUTOBACKCOLOR)) style.background = Rgb(cf.crBackColor);
    const int size = static_cast<int>(Nearest(cf.yHeight)) + 1;
    style.size = size == 3 ? 0 : size;
    return style;
}
} // namespace

std::wstring Wide(const std::string &utf8) { return Decode(utf8, CP_UTF8); }
std::string Utf8(const std::wstring &text) { return Encode(text, CP_UTF8); }
std::string ToUtf8(const std::string &ansi) { return Encode(Decode(ansi, CP_ACP), CP_UTF8); }
std::string ToAnsi(const std::string &utf8) { return Encode(Decode(utf8, CP_UTF8), CP_ACP); }

LONG NextHeight(LONG height, bool larger) {
    const auto at = Nearest(height);
    if (larger) return sizes[std::min(at + 1, std::size(sizes) - 1)];
    return sizes[at ? at - 1 : 0];
}

void GoToEnd(HWND edit) {
    CHARRANGE end{0x7FFFFFFF, 0x7FFFFFFF};
    SendMessageW(edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&end));
}

KeepPlace::KeepPlace(HWND transcript) : history(transcript) {
    SendMessageW(history, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    // Where the last letter is. The scroll bar cannot tell while it is not needed.
    GETTEXTLENGTHEX count{GTL_NUMCHARS | GTL_PRECISE, 1200};
    const auto length = SendMessageW(history, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&count), 0);
    POINTL last{};
    SendMessageW(history, EM_POSFROMCHAR, reinterpret_cast<WPARAM>(&last), length);
    RECT area{};
    GetClientRect(history, &area);
    following = last.y < area.bottom + 20;
    SendMessageW(history, EM_GETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&top));
    if (!following) SendMessageW(history, WM_SETREDRAW, FALSE, 0);
}

KeepPlace::~KeepPlace() {
    if (selection.cpMin != selection.cpMax) SendMessageW(history, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    if (following) {
        SendMessageW(history, WM_VSCROLL, SB_BOTTOM, 0); // Works without the focus, unlike EM_SCROLLCARET
        return;
    }
    SendMessageW(history, EM_SETSCROLLPOS, 0, reinterpret_cast<LPARAM>(&top));
    SendMessageW(history, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(history, nullptr, nullptr, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE);
}

void MakePlain(HWND edit) {
    CHARFORMAT2W cf{};
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_COLOR | CFM_BACKCOLOR | CFM_SIZE | CFM_FACE;
    cf.dwEffects = CFE_AUTOBACKCOLOR;
    cf.yHeight = kPlainHeight;
    lstrcpyW(cf.szFaceName, L"Times New Roman");
    // The empty first line keeps its old font unless it is changed too.
    for (WPARAM scope : {SCF_DEFAULT, SCF_ALL})
        SendMessageW(edit, EM_SETCHARFORMAT, scope, reinterpret_cast<LPARAM>(&cf));
}

std::vector<TextRun> ReadRuns(HWND edit) {
    GETTEXTLENGTHEX measure{GTL_NUMCHARS | GTL_PRECISE, 1200};
    auto length = SendMessageW(edit, EM_GETTEXTLENGTHEX, reinterpret_cast<WPARAM>(&measure), 0);
    if (length <= 0) return {};
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    GETTEXTEX read{static_cast<DWORD>(text.size() * sizeof(wchar_t)), GT_DEFAULT, 1200, nullptr, nullptr};
    length = SendMessageW(edit, EM_GETTEXTEX, reinterpret_cast<WPARAM>(&read), reinterpret_cast<LPARAM>(text.data()));
    text.resize(static_cast<size_t>(std::max<LRESULT>(length, 0)));

    CHARRANGE selection{};
    SendMessageW(edit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    SendMessageW(edit, WM_SETREDRAW, FALSE, 0);
    std::vector<TextRun> runs;
    std::wstring pending;
    TextStyle current;
    auto finish = [&] {
        if (!pending.empty()) runs.push_back({Utf8(pending), current});
        pending.clear();
    };
    for (size_t i = 0; i < text.size(); ++i) {
        // Never split a pair of surrogates between two runs.
        if (i && text[i] >= 0xDC00 && text[i] < 0xE000) {
            pending += text[i];
            continue;
        }
        auto style = StyleAt(edit, static_cast<LONG>(i));
        if (!(style == current)) {
            finish();
            current = style;
        }
        pending += text[i] == L'\r' || text[i] == L'\v' ? L'\n' : text[i]; // Shift+Enter gives \v
    }
    finish();
    SendMessageW(edit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&selection));
    SendMessageW(edit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(edit, nullptr, FALSE);
    return runs;
}

void AppendRuns(HWND history, const std::vector<TextRun> &runs) {
    for (const auto &run : runs) {
        GoToEnd(history);
        CHARFORMAT2W cf{};
        cf.cbSize = sizeof(cf);
        cf.dwMask = CFM_BOLD | CFM_ITALIC | CFM_UNDERLINE | CFM_COLOR | CFM_BACKCOLOR | CFM_SIZE | CFM_FACE;
        const bool link = !run.style.link.empty();
        cf.dwEffects = (run.style.bold ? CFE_BOLD : 0) | (run.style.italic ? CFE_ITALIC : 0) |
                       (run.style.underline || link ? CFE_UNDERLINE : 0) |
                       (run.style.background < 0 ? CFE_AUTOBACKCOLOR : 0);
        cf.yHeight = run.style.size >= 1 && run.style.size <= 7 ? sizes[run.style.size - 1] : kPlainHeight;
        cf.crTextColor = run.style.color >= 0 ? Ref(run.style.color) : link ? RGB(0, 0, 220) : 0;
        cf.crBackColor = run.style.background >= 0 ? Ref(run.style.background) : 0;
        lstrcpyW(cf.szFaceName, L"Times New Roman");
        SendMessageW(history, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&cf));
        auto text = Wide(run.text);
        std::replace(text.begin(), text.end(), L'\n', L'\r');
        // Show where a link goes when its text says something else.
        if (link && run.text.find(run.style.link) == std::string::npos) text += L" <" + Wide(run.style.link) + L">";
        SendMessageW(history, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
    }
}
} // namespace classic
