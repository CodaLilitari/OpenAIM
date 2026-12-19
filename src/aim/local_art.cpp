// Read a user-specified data file on startup. Never load a retail module,
// search installed programs, write a cache or distribute extracted artwork.
#include "art.h"
#include <wincodec.h>
#include <wincrypt.h>
#include <cstring>
#include <vector>
#include <array>
#include <iterator>

namespace classic {
namespace {
HBITMAP signOn = nullptr;
HICON smallIcon = nullptr;
HICON largeIcon = nullptr;
bool requested = false;
constexpr size_t kFileSize = 1511424;

// RT_BITMAP offsets only for the digest below. These faces include their own
// artwork and captions. The Setup buttons on Sign On and Buddy List differ.
struct ButtonFace {
    Id control;
    size_t normal;
    size_t pressed;
    bool signOnSetup = false;
};
constexpr ButtonFace kButtons[] = {
    {SignOn, 0x8f100, 0x92920},       // 126, 132
    {Setup, 0x8fb98, 0x933b8, true},  // 127, 133
    {Help, 0x90498, 0x93cb8},         // 128, 134
    {Im, 0x82aa0, 0x83718},           // 110, 112
    {Chat, 0x95900, 0xb25c0},         // 137, 192
    {Info, 0x83d58, 0x84d80},         // 113, 115
    {Away, 0xdbd98, 0xde3d0},         // 260, 266
    {Setup, 0xee1b0, 0xeeaa0},        // 277, 278
    {Add, 0x7c268, 0x7d5d0},          // 101, 103
    {Mobile, 0x7ff80, 0x80f60},       // 289, 291
    {AddGroup, 0x7df78, 0x7f4f8},     // 104, 106
    {Remove, 0x81710, 0x82440},       // 107, 109
    {Send, 0x9a400, 0x9bab0},         // 148, 150
    {Warn, 0x9f358, 0x9f358},         // 151
    {Block, 0xa0e58, 0xa0e58},        // 154
    {Games, 0xf20a0, 0xf20a0},        // 303
    {Expressions, 0x1014a8, 0x102ba8} // 338, 339
};

// Keep only the selected image data, never any executable sections.
struct FacePixels {
    BITMAPINFOHEADER header{};
    RGBQUAD colors[256]{};
    std::vector<BYTE> bits;
};
std::array<std::array<FacePixels, 2>, std::size(kButtons)> toolbar;

bool DecodeFace(const std::vector<BYTE> &file, size_t offset, FacePixels &face) {
    auto &h = face.header;
    if (offset + sizeof(h) > file.size()) return false;
    std::memcpy(&h, file.data() + offset, sizeof(h));
    if (h.biClrUsed == 0) h.biClrUsed = 256; // Full 8-bit palette.
    if (h.biSize != sizeof(h) || h.biPlanes != 1 || h.biBitCount != 8 ||
        (h.biCompression != BI_RGB && h.biCompression != BI_RLE8) || h.biClrUsed > 256 || h.biWidth <= 0 ||
        h.biWidth > 80 || h.biHeight <= 0 || h.biHeight > 40)
        return false;
    size_t palette = h.biClrUsed * sizeof(RGBQUAD);
    size_t start = offset + sizeof(h) + palette;
    // Mobile uses an RLE8 stream. Its declared length is already the compressed size.
    if (h.biCompression == BI_RGB)
        h.biSizeImage = ((h.biWidth + 3) & ~3) * h.biHeight;
    else if (h.biSizeImage != 890)
        return false;
    if (start + h.biSizeImage > file.size()) return false;
    std::memcpy(face.colors, file.data() + offset + sizeof(h), palette);
    face.bits.assign(file.begin() + start, file.begin() + start + h.biSizeImage);
    return true;
}

bool ReadOriginal(LPCWSTR path, std::vector<BYTE> &bytes) {
    if (!path || !path[0] || path[1] != L':' || (path[2] != L'\\' && path[2] != L'/')) return false;
    wchar_t root[]{path[0], L':', L'\\', 0};
    UINT drive = GetDriveTypeW(root);
    if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE && drive != DRIVE_CDROM) return false;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    DWORD read = 0;
    bool ok = GetFileType(file) == FILE_TYPE_DISK && GetFileSizeEx(file, &size) &&
              size.QuadPart == static_cast<LONGLONG>(bytes.size()) &&
              ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) &&
              read == bytes.size();
    CloseHandle(file);
    if (!ok) return false;

    // AIM 5.9.3861 English AIMRES.DLL. These offsets apply only to this
    // exact digest. Decode from the same buffer we verified.
    constexpr BYTE expected[] = {0xc3, 0xd8, 0x4c, 0x45, 0x3a, 0x75, 0xb0, 0xcd, 0x00, 0x7b, 0xa4,
                                 0xa9, 0x64, 0xa2, 0x9e, 0xef, 0xce, 0x50, 0x88, 0x91, 0x7d, 0x6a,
                                 0x4e, 0xff, 0xec, 0x2f, 0x02, 0xd0, 0xec, 0xae, 0x43, 0xf1};
    BYTE digest[sizeof(expected)]{};
    DWORD count = sizeof(digest);
    return CryptHashCertificate(0, CALG_SHA_256, 0, bytes.data(), read, digest, &count) &&
           count == sizeof(expected) && std::memcmp(digest, expected, count) == 0;
}

HBITMAP DecodeGif(BYTE *bytes, ULONG size) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return nullptr;
    IWICBitmapDecoder *decoder = nullptr;
    IWICBitmapFrameDecode *image = nullptr;
    IStream *stream = nullptr;
    HBITMAP result = nullptr;
    LARGE_INTEGER start{};
    if (SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) &&
        SUCCEEDED(stream->Write(bytes, size, nullptr)) &&
        SUCCEEDED(stream->Seek(start, STREAM_SEEK_SET, nullptr)) &&
        SUCCEEDED(
            CoCreateInstance(CLSID_WICGifDecoder, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&decoder))) &&
        SUCCEEDED(decoder->Initialize(stream, WICDecodeMetadataCacheOnLoad)) &&
        SUCCEEDED(decoder->GetFrame(0, &image))) {
        // The verified GIF has a 256-color global table following its header.
        struct {
            BITMAPINFOHEADER header;
            RGBQUAD palette[256];
        } info{};
        info.header.biSize = sizeof(info.header);
        info.header.biWidth = 190;
        info.header.biHeight = -150;
        info.header.biPlanes = 1;
        info.header.biBitCount = 8;
        for (int i = 0; i < 256; ++i) {
            BYTE *color = bytes + 13 + 3 * i;
            info.palette[i] = {color[2], color[1], color[0], 0};
        }
        void *pixels = nullptr;
        result = CreateDIBSection(nullptr, reinterpret_cast<BITMAPINFO *>(&info), DIB_RGB_COLORS, &pixels,
                                  nullptr, 0);
        if (result && FAILED(image->CopyPixels(nullptr, 192, 192 * 150, static_cast<BYTE *>(pixels)))) {
            DeleteObject(result);
            result = nullptr;
        }
    }
    if (image) image->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    CoUninitialize();
    return result;
}
} // namespace

bool ValidateLocalArt(const std::wstring &path) {
    std::vector<BYTE> file(kFileSize);
    return ReadOriginal(path.c_str(), file);
}

void LoadLocalArt(LPCWSTR path) {
    requested = true;
    std::vector<BYTE> file(kFileSize);
    if (!ReadOriginal(path, file)) return;
    signOn = DecodeGif(file.data() + 0x43c50, 7430); // GIFDATA 103
    smallIcon =
        CreateIconFromResourceEx(file.data() + 0x53800, 1384, TRUE, 0x30000, 16, 16, 0); // RT_ICON 6
    largeIcon =
        CreateIconFromResourceEx(file.data() + 0x54050, 2216, TRUE, 0x30000, 32, 32, 0); // RT_ICON 8
    if (!signOn || !smallIcon || !largeIcon) {
        FreeLocalArt();
        return;
    }
    for (size_t i = 0; i < toolbar.size(); ++i) {
        if (!DecodeFace(file, kButtons[i].normal, toolbar[i][0]) ||
            !DecodeFace(file, kButtons[i].pressed, toolbar[i][1])) {
            FreeLocalArt();
            return;
        }
    }
}

void FreeLocalArt() {
    if (signOn) DeleteObject(signOn);
    if (smallIcon) DestroyIcon(smallIcon);
    if (largeIcon) DestroyIcon(largeIcon);
    toolbar = {};
    signOn = nullptr;
    smallIcon = largeIcon = nullptr;
}

const char *ArtStatus() {
    if (smallIcon) return "Local AIM 5.9.3861 artwork active.";
    if (requested) return "Local artwork unavailable or mismatched. Using OpenAIM artwork.";
    return "Using OpenAIM artwork.";
}

HICON LocalIcon() {
    return smallIcon;
}

bool LocalBanner(HDC dc, RECT bounds) {
    if (!signOn) return false;
    HDC src = CreateCompatibleDC(dc);
    if (!src) return false;
    auto old = SelectObject(src, signOn);
    BOOL ok = StretchBlt(dc, bounds.left, bounds.top, bounds.right - bounds.left,
                         bounds.bottom - bounds.top, src, 0, 0, 190, 150, SRCCOPY);
    SelectObject(src, old);
    DeleteDC(src);
    return ok != FALSE;
}

bool LocalButton(const DRAWITEMSTRUCT &item, RECT bounds) {
    if (!signOn) return false;
    const bool signOnSetup = item.CtlID == Setup && GetDlgItem(GetParent(item.hwndItem), ScreenName);
    for (size_t i = 0; i < toolbar.size(); ++i) {
        if (kButtons[i].control != item.CtlID || kButtons[i].signOnSetup != signOnSetup) continue;
        const auto &face = toolbar[i][(item.itemState & ODS_SELECTED) ? 1 : 0];
        const auto &h = face.header;
        if (h.biWidth > bounds.right - bounds.left || h.biHeight > bounds.bottom - bounds.top) return false;
        // The resource's magenta backdrop follows the system button face.
        struct {
            BITMAPINFOHEADER header;
            RGBQUAD palette[256];
        } info{};
        info.header = h;
        const auto bg = GetSysColor(COLOR_BTNFACE);
        for (DWORD index = 0; index < h.biClrUsed; ++index) {
            auto color = face.colors[index];
            if (color.rgbRed >= 248 && color.rgbGreen == 0 && color.rgbBlue >= 248) {
                color = {GetBValue(bg), GetGValue(bg), GetRValue(bg), 0};
            } else if (item.itemState & ODS_DISABLED) {
                BYTE gray = static_cast<BYTE>(112 + (color.rgbRed + color.rgbGreen + color.rgbBlue) / 6);
                color = {gray, gray, gray, 0};
            }
            info.palette[index] = color;
        }
        int x = (bounds.left + bounds.right - h.biWidth) / 2;
        int y = (bounds.top + bounds.bottom - h.biHeight) / 2;
        return SetDIBitsToDevice(item.hDC, x, y, h.biWidth, h.biHeight, 0, 0, 0, h.biHeight,
                                 face.bits.data(), reinterpret_cast<BITMAPINFO *>(&info),
                                 DIB_RGB_COLORS) != 0;
    }
    return false;
}

bool LocalBadge(HDC dc, int x, int y) {
    return largeIcon && DrawIconEx(dc, x, y, largeIcon, 48, 48, 0, nullptr, DI_NORMAL);
}
} // namespace classic
