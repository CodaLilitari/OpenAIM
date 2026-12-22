// All shapes are drawn here. No retail bitmaps, fonts or icon resources.
#include "art.h"
#include <initializer_list>
#include <cstring>

namespace classic {
constexpr COLORREF ink = RGB(29, 32, 36), yellow = RGB(255, 217, 40), blue = RGB(0, 0, 208);

HFONT Font(int height, bool bold, bool italic, bool underline) {
    return CreateFontA(-height, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, italic, underline, FALSE,
                       DEFAULT_CHARSET, 0, 0, DEFAULT_QUALITY, 0, "Tahoma");
}

namespace {
struct PenAndBrush {
    HDC dc;
    int saved;
    explicit PenAndBrush(HDC h) : dc(h), saved(SaveDC(h)) {
        SelectObject(dc, GetStockObject(DC_PEN));
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCPenColor(dc, ink);
        SetBkMode(dc, TRANSPARENT);
    }
    ~PenAndBrush() { RestoreDC(dc, saved); }
};

void Text(HDC dc, RECT r, const char *s, COLORREF color, int size, bool bold = false, bool italic = false,
          bool underline = false, UINT align = DT_CENTER) {
    HFONT f = Font(size, bold, italic, underline);
    auto old = SelectObject(dc, f);
    SetTextColor(dc, color);
    DrawTextA(dc, s, -1, &r, DT_SINGLELINE | align | DT_VCENTER);
    SelectObject(dc, old);
    DeleteObject(f);
}

int Width(HDC dc, const char *s, int size, bool bold, bool italic) {
    HFONT f = Font(size, bold, italic);
    auto old = SelectObject(dc, f);
    SIZE extent{};
    GetTextExtentPoint32A(dc, s, lstrlenA(s), &extent);
    SelectObject(dc, old);
    DeleteObject(f);
    return extent.cx;
}

void Shape(HDC dc, COLORREF color, std::initializer_list<POINT> path) {
    SetDCBrushColor(dc, color);
    Polygon(dc, path.begin(), static_cast<int>(path.size()));
}

void Oval(HDC dc, COLORREF color, int x, int y, int w, int h) {
    SetDCBrushColor(dc, color);
    Ellipse(dc, x, y, x + w, y + h);
}

// An original gold speech balloon in motion, in a 100-unit square.
void Comet(HDC dc, int x, int y, int size) {
    PenAndBrush state(dc);
    SetMapMode(dc, MM_ISOTROPIC);
    SetWindowExtEx(dc, 100, 100, nullptr);
    SetViewportExtEx(dc, size, size, nullptr);
    SetViewportOrgEx(dc, x, y, nullptr);
    SetDCPenColor(dc, RGB(2, 27, 49));
    Shape(dc, RGB(2, 27, 49), {{33, 42}, {1, 42}, {27, 35}, {38, 35}});
    Shape(dc, RGB(2, 27, 49), {{43, 55}, {9, 55}, {37, 48}});
    POINT path[] = {{20, 37},  {15, 56}, {39, 62}, {3, 82}, {25, 86}, {41, 81}, {57, 73},
                    {104, 69}, {112, 8}, {67, 8},  {47, 7}, {26, 17}, {20, 37}};
    BeginPath(dc);
    PolyBezier(dc, path, 13);
    EndPath(dc);
    auto edge = CreatePen(PS_SOLID, 5, RGB(10, 17, 26));
    auto old = SelectObject(dc, edge);
    SetDCBrushColor(dc, RGB(255, 213, 7));
    StrokeAndFillPath(dc);
    SelectObject(dc, old);
    DeleteObject(edge);
    SetDCPenColor(dc, RGB(255, 243, 135));
    Oval(dc, RGB(255, 243, 135), 32, 19, 46, 23);
    SetDCPenColor(dc, ink);
    for (int n : {40, 55, 70})
        Oval(dc, ink, n, 36, 8, 9);
}

void Symbol(HDC dc, UINT id, COLORREF text) {
    constexpr COLORREF green = RGB(85, 196, 82);
    switch (id) {
        case Im:
        case Chat:
            if (id == Chat) Oval(dc, RGB(144, 215, 246), 0, 1, 15, 13);
            Shape(dc, yellow, {{0, 15}, {6, 15}, {10, 18}, {20, 12}, {20, 16}, {12, 21}, {4, 19}});
            Oval(dc, RGB(255, 255, 255), 5, 0, 16, 12);
            for (int i : {9, 12, 15})
                SetPixel(dc, i, 5, ink);
            break;
        case SignOn:
            Shape(dc, green, {{1, 9}, {12, 9}, {12, 4}, {21, 11}, {12, 18}, {12, 13}, {1, 13}});
            for (int i : {4, 6, 16}) {
                MoveToEx(dc, 1, i, nullptr);
                LineTo(dc, 8, i);
            }
            break;
        case Setup:
            Shape(dc, yellow,
                  {{2, 18},
                   {11, 9},
                   {11, 4},
                   {16, 1},
                   {15, 6},
                   {18, 7},
                   {21, 4},
                   {20, 10},
                   {14, 12},
                   {5, 21}});
            break;
        case AddGroup:
            Shape(dc, RGB(255, 225, 100), {{0, 5}, {6, 5}, {9, 8}, {21, 8}, {21, 19}, {0, 19}});
            Text(dc, {4, 0, 21, 20}, "+", RGB(20, 114, 15), 18, true);
            break;
        case Mobile:
            SetDCBrushColor(dc, RGB(149, 169, 192));
            RoundRect(dc, 3, 0, 16, 22, 4, 4);
            SetDCBrushColor(dc, RGB(202, 235, 166));
            Rectangle(dc, 5, 3, 14, 11);
            for (int x : {6, 9, 12})
                for (int y : {13, 16})
                    SetPixel(dc, x, y, ink);
            Text(dc, {9, 0, 23, 16}, "+", RGB(20, 114, 15), 15, true);
            break;
        case Info:
        case Add:
            SetDCBrushColor(dc, RGB(127, 199, 255));
            Rectangle(dc, 1, 3, 22, 19);
            Oval(dc, yellow, 4, 6, 6, 6);
            Oval(dc, yellow, 3, 12, 8, 4);
            for (int i : {7, 10, 13}) {
                MoveToEx(dc, 13, i, nullptr);
                LineTo(dc, 19, i);
            }
            if (id == Add) Text(dc, {8, 5, 23, 23}, "+", RGB(4, 112, 3), 18, true);
            break;
        case Away:
            Shape(dc, RGB(255, 244, 165), {{1, 2}, {20, 2}, {20, 14}, {14, 20}, {1, 20}});
            Shape(dc, yellow, {{14, 20}, {14, 14}, {20, 14}});
            for (int i : {6, 9, 12}) {
                MoveToEx(dc, 4, i, nullptr);
                LineTo(dc, 16, i);
            }
            break;
        case Help:
            Text(dc, {0, -4, 22, 23}, "?", ink, 23, true);
            break;
        case Remove:
            Text(dc, {0, -3, 22, 23}, "X", RGB(207, 24, 23), 19, true);
            break;
        case Warn:
            SetDCPenColor(dc, text);
            Shape(dc, RGB(255, 255, 255),
                  {{4, 1}, {13, 4}, {11, 9}, {18, 11}, {15, 15}, {21, 22}, {8, 15}, {10, 12}, {2, 9}});
            break;
        case Block:
            SetDCPenColor(dc, text);
            Oval(dc, RGB(250, 250, 250), 2, 2, 18, 18);
            Oval(dc, RGB(222, 222, 222), 7, 5, 7, 7);
            Oval(dc, RGB(222, 222, 222), 5, 12, 10, 6);
            Shape(dc, text, {{1, 4}, {3, 2}, {20, 18}, {18, 20}});
            break;
        case Games:
            SetDCPenColor(dc, text);
            SetDCBrushColor(dc, RGB(255, 255, 255));
            RoundRect(dc, 1, 2, 14, 15, 3, 3);
            for (int i : {4, 7, 10})
                Oval(dc, text, i, i + 1, 2, 2);
            SetDCBrushColor(dc, RGB(255, 255, 255));
            RoundRect(dc, 8, 8, 21, 21, 3, 3);
            for (int x : {10, 16})
                for (int y : {11, 17})
                    Oval(dc, text, x, y, 2, 2);
            break;
        case Talk:
            SetDCPenColor(dc, text);
            Oval(dc, RGB(250, 250, 250), 1, 6, 10, 10);
            Shape(dc, RGB(209, 209, 209), {{1, 21}, {3, 15}, {9, 15}, {12, 21}});
            for (int x : {14, 17, 20})
                Arc(dc, 8, 21 - x, x, 13, 12, 15, 14, 0);
            break;
        case Send:
            SetDCPenColor(dc, text);
            Shape(dc, RGB(255, 252, 213), {{1, 2}, {21, 2}, {21, 15}, {1, 15}});
            Shape(dc, RGB(255, 255, 255), {{1, 2}, {11, 10}, {21, 2}});
            Shape(dc, text == ink ? green : text,
                  {{0, 15}, {9, 15}, {9, 12}, {15, 17}, {9, 22}, {9, 19}, {0, 19}});
            break;
        case Expressions:
            Oval(dc, RGB(246, 187, 74), 0, 3, 22, 15);
            Oval(dc, GetSysColor(COLOR_BTNFACE), 14, 10, 6, 5);
            Oval(dc, RGB(255, 78, 41), 4, 7, 3, 3);
            Oval(dc, blue, 9, 5, 3, 3);
            Oval(dc, green, 7, 12, 3, 3);
            break;
        case Smile:
            Oval(dc, yellow, 3, 3, 16, 16);
            for (int x : {8, 13}) {
                MoveToEx(dc, x, 7, nullptr);
                LineTo(dc, x, 10);
            }
            Arc(dc, 6, 6, 16, 16, 5, 11, 16, 11);
            break;
    }
}
} // namespace

HICON AppIcon() {
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP color = CreateCompatibleBitmap(screen, 16, 16);
    HBITMAP mask = CreateBitmap(16, 16, 1, 1, nullptr);
    auto previous = SelectObject(dc, mask);
    PatBlt(dc, 0, 0, 16, 16, BLACKNESS);
    SelectObject(dc, color);
    HBRUSH bg = CreateSolidBrush(RGB(11, 91, 162));
    RECT bounds{0, 0, 16, 16};
    FillRect(dc, &bounds, bg);
    Comet(dc, 0, 0, 16);
    SelectObject(dc, previous);
    ICONINFO info{TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&info);
    DeleteObject(bg);
    DeleteObject(mask);
    DeleteObject(color);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return icon;
}

void Banner(HDC dc, RECT r, bool small) {
    PenAndBrush state(dc);
    HBRUSH bg = CreateSolidBrush(RGB(10, 96, 165));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    if (!small && LocalBanner(dc, r)) return;
    const int width = r.right - r.left;
    if (small) {
        if (!LocalBadge(dc, r.left + 6, r.top + 7)) Comet(dc, r.left + 3, r.top + 4, 55);
        Text(dc, {r.left + 57, r.top + 8, r.right - 3, r.top + 35}, "OpenAIM", RGB(255, 255, 255), 18, true,
             true);
        Text(dc, {r.left + 55, r.top + 31, r.right, r.bottom - 7}, "Messenger", RGB(255, 255, 255), 13,
             true, true);
    } else {
        // User Info uses the same design as a narrow side panel.
        const bool narrow = width < 160;
        const int size = narrow ? width - 24 : 119;
        Comet(dc, r.left + (width - size) / 2, r.top + (narrow ? 12 : 5), size);
        r.top = r.bottom - 38;
        Text(dc, r, narrow ? "OpenAIM" : "OpenAIM Messenger", RGB(255, 255, 255), 17);
    }
}

void SignOnLabels(HDC dc) {
    PenAndBrush state(dc);
    Banner(dc, {9, 6, 213, 167}, false);
    RECT edge{4, 174, 218, 176};
    DrawEdge(dc, &edge, EDGE_ETCHED, BF_TOP);
    constexpr char word[] = "ScreenName";
    Text(dc, {11, 177, 140, 193}, word, RGB(42, 46, 105), 13, true, true, false, DT_LEFT);
    // The key follows the word, which is wider in Tahoma than in the fonts that replace it.
    const int x = 13 + Width(dc, word, 13, true, true);
    SetDCPenColor(dc, RGB(139, 17, 17));
    Shape(dc, RGB(193, 42, 29),
          {{x + 5, 184}, {x + 29, 184}, {x + 29, 186}, {x + 25, 186}, {x + 25, 189}, {x + 22, 189}, {x + 22, 187}, {x + 5, 187}});
    Oval(dc, RGB(193, 42, 29), x, 181, 9, 9);
    Oval(dc, RGB(254, 255, 245), x + 2, 183, 5, 5);
    Text(dc, {12, 239, 81, 256}, "Password", ink, 13, true);
    Text(dc, {0, 381, 222, 401}, "Version: 5.9.3861", ink, 11);
}

void SignOnProgress(HDC dc, int step) {
    PenAndBrush state(dc);
    Banner(dc, {9, 6, 213, 167}, false);
    RECT edge{4, 174, 218, 176};
    DrawEdge(dc, &edge, EDGE_ETCHED, BF_TOP);
    const char *steps[] = {"1. Connecting...", "2. Verifying name and password...", "3. Starting services..."};
    for (int i = 0; i < 3; ++i) {
        const int y = 200 + i * 36;
        if (i + 1 == step) Comet(dc, 10, y - 4, 24);
        Text(dc, {40, y, 220, y + 18}, steps[i], i < step ? ink : GetSysColor(COLOR_GRAYTEXT), 11, i + 1 == step,
             false, false, DT_LEFT);
    }
    Text(dc, {0, 381, 222, 401}, "Version: 5.9.3861", ink, 11);
}

void Button(const DRAWITEMSTRUCT &it) {
    HDC dc = it.hDC;
    PenAndBrush state(dc);
    RECT r = it.rcItem;
    const UINT id = it.CtlID;
    const bool disabled = it.itemState & ODS_DISABLED;
    COLORREF text = disabled ? GetSysColor(COLOR_GRAYTEXT) : ink;
    FillRect(dc, &r, GetSysColorBrush(COLOR_BTNFACE));
    if (it.itemState & ODS_SELECTED) {
        DrawEdge(dc, &r, EDGE_SUNKEN, BF_RECT);
        OffsetRect(&r, 1, 1);
    }
    char label[64]{};
    GetWindowTextA(it.hwndItem, label, sizeof(label));
    // The optional bitmap contains its own Block caption. Do not show it for Unblock.
    const bool unblock = id == Block && !std::strcmp(label, "Unbloc&k");
    if (!unblock && LocalButton(it, r)) {
        if (it.itemState & ODS_FOCUS) {
            r = it.rcItem;
            InflateRect(&r, -1, -1);
            DrawFocusRect(dc, &r);
        }
        return;
    }
    if (id == GetName || id == Forgot) {
        Text(dc, r, label, blue, 12, false, false, true);
    } else if (id >= Color && id <= Link) {
        int size = id == Larger ? 17 : id == Smaller ? 10 : 13;
        if (id == Highlight) {
            RECT tile{r.left + 4, r.top + 3, r.right - 4, r.bottom - 3};
            HBRUSH bg = CreateSolidBrush(blue);
            FillRect(dc, &tile, bg);
            DeleteObject(bg);
        }
        Text(dc, r, label,
             id == Color       ? blue
             : id == Highlight ? 0xffffff
                               : text,
             size, id != Link, id == Italic, id == Underline || id == Link);
    } else {
        int saved = SaveDC(dc);
        SetViewportOrgEx(dc, (r.left + r.right - 22) / 2, r.top + (id == Smile ? 0 : 3), nullptr);
        Symbol(dc, id == Direct ? static_cast<UINT>(Im) : id, text);
        RestoreDC(dc, saved);
        if (id != Smile) {
            r.top += 25;
            Text(dc, r, label, text, 11, id == SignOn || id == Send);
        }
    }
    if (it.itemState & ODS_FOCUS) {
        r = it.rcItem;
        InflateRect(&r, -1, -1);
        DrawFocusRect(dc, &r);
    }
}
} // namespace classic
