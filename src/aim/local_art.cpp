// Read a user-specified data file on startup. Never load a retail module,
// search installed programs, write a cache or distribute extracted artwork.
#include "art.h"
#include <wincodec.h>
#include <wincrypt.h>
#include <cstring>
#include <vector>

namespace classic {
namespace {
HBITMAP signOn = nullptr;
HICON smallIcon = nullptr;
HICON largeIcon = nullptr;
bool requested = false;

bool ReadOriginal(LPCWSTR path, std::vector<BYTE> &bytes) {
    if (!path || !path[0] || path[1] != L':' || path[2] != L'\\') return false;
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

    // AIM 5.9.3861 English AIMRES.DLL. The offsets below apply only to this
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

void LoadLocalArt(LPCWSTR path) {
    requested = true;
    std::vector<BYTE> file(1511424);
    if (!ReadOriginal(path, file)) return;
    signOn = DecodeGif(file.data() + 0x43c50, 7430); // GIFDATA 103
    smallIcon =
        CreateIconFromResourceEx(file.data() + 0x53800, 1384, TRUE, 0x30000, 16, 16, 0); // RT_ICON 6
    largeIcon =
        CreateIconFromResourceEx(file.data() + 0x54050, 2216, TRUE, 0x30000, 32, 32, 0); // RT_ICON 8
    if (!signOn || !smallIcon || !largeIcon) FreeLocalArt();
}

void FreeLocalArt() {
    if (signOn) DeleteObject(signOn);
    if (smallIcon) DestroyIcon(smallIcon);
    if (largeIcon) DestroyIcon(largeIcon);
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

bool LocalBadge(HDC dc, int x, int y) {
    return largeIcon && DrawIconEx(dc, x, y, largeIcon, 48, 48, 0, nullptr, DI_NORMAL);
}
} // namespace classic
