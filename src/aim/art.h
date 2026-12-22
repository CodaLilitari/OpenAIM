#pragma once
#include <windows.h>
#include <string>

namespace classic {
enum Id {
    EditPreferences = 174,
    Timestamp = 399,
    ChatPreferences = 653,
    ImPreferences = 1103,
    Roster = 1001,
    Status,
    Tabs,
    Im = 1010,
    Chat,
    Info,
    Away,
    Setup,
    Add,
    Remove,
    SignOff,
    Quit,
    About,
    AddGroup,
    Mobile,
    ReturnToList,
    Artwork,
    SaveList,
    LoadList,
    History = 2001,
    Input,
    Send,
    Warn,
    Block,
    Expressions,
    Games,
    Talk,
    People,
    Color,
    Highlight,
    Smaller,
    Normal,
    Larger,
    Bold,
    Italic,
    Underline,
    Link,
    Smile,
    WarningLevel,
    Direct,
    Undo,
    Cut,
    Copy,
    Paste,
    SelectAll,
    Close,
    Clear,
    TypingNote,
    AddPerson,
    ScreenName = 3001,
    Password,
    Help,
    SignOn,
    GetName,
    Forgot,
    SavePass,
    AutoLogin
};

HFONT Font(int height, bool bold = false, bool italic = false, bool underline = false);
void Banner(HDC dc, RECT bounds, bool small);
void SignOnLabels(HDC dc);
// The Sign On window while it connects. Steps 1 to 3 follow the original's order.
void SignOnProgress(HDC dc, int step);
void Button(const DRAWITEMSTRUCT &item);
HICON AppIcon();
bool ValidateLocalArt(const std::wstring &path);
bool LocalButton(const DRAWITEMSTRUCT &item, RECT bounds);
void LoadLocalArt(LPCWSTR path);
void FreeLocalArt();
const char *ArtStatus();
HICON LocalIcon();
bool LocalBanner(HDC dc, RECT bounds);
bool LocalBadge(HDC dc, int x, int y);
} // namespace classic
