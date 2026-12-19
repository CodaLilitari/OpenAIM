#pragma once
#include <windows.h>

namespace classic {
enum Id {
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
    Refresh,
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
    Undo,
    Cut,
    Copy,
    Paste,
    SelectAll,
    Close,
    Clear,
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
void Button(const DRAWITEMSTRUCT &item);
HICON AppIcon();
void LoadLocalArt(LPCWSTR path);
void FreeLocalArt();
const char *ArtStatus();
HICON LocalIcon();
bool LocalBanner(HDC dc, RECT bounds);
bool LocalBadge(HDC dc, int x, int y);
} // namespace classic
