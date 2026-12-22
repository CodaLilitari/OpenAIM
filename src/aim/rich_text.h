#pragma once
#include <windows.h>
#include <richedit.h>
#include <string>
#include <vector>

#include "aim_html.h"

namespace classic {
// The desktop's own names and captions use the Windows code page. Messages use UTF-8.
std::wstring Wide(const std::string &utf8);
std::string Utf8(const std::wstring &text);
std::string ToUtf8(const std::string &ansi);
std::string ToAnsi(const std::string &utf8);

// AIM sends text in seven sizes. These are their heights here, in twentieths of a point.
constexpr LONG kPlainHeight = 220;
LONG NextHeight(LONG height, bool larger);

// The text and formatting in a Rich Edit control. The selection is put back afterwards.
std::vector<openaim::oscar::TextRun> ReadRuns(HWND edit);
// Adds formatted text at the end of a transcript. Sizes and colors the sender left out stay plain.
void AppendRuns(HWND history, const std::vector<openaim::oscar::TextRun> &runs);
// Moves the insertion point behind everything already there.
void GoToEnd(HWND edit);
// Lets text be added to a transcript without disturbing anybody. When it goes out of scope, a transcript that
// showed its last line shows the new one. Somebody who scrolled up or selected text finds everything in place.
class KeepPlace {
public:
    explicit KeepPlace(HWND transcript);
    ~KeepPlace();
    KeepPlace(const KeepPlace &) = delete;
    KeepPlace &operator=(const KeepPlace &) = delete;

private:
    HWND history;
    CHARRANGE selection{};
    POINT top{};
    bool following;
};
// Gives a new control the plain message font, so that ordinary typing carries no formatting.
void MakePlain(HWND edit);
} // namespace classic
