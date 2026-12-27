#define NOMINMAX // Before all headers: windows.h has macros named min and max

#include "PortPair.hpp"
#include "PortRemote.hpp"

#include <port/PortAurora.h>

#include <dolphin/dvd.h>

#include <windows.h>
#include <windowsx.h>

#include <objidl.h>

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_init.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace Gdiplus {
using std::max;
using std::min;
} // namespace Gdiplus
#include <gdiplus.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

/**
 * The window that pairs Wii Remotes, before the game starts. It looks like the
 * menus of the game. All pictures and the letters come from the player's disc, so
 * none of them are in this repository.
 *
 * The places of things are for a window of 1280 x 720. Another size is scaled.
 */

namespace {

using Gdiplus::Bitmap;
using Gdiplus::Color;
using Gdiplus::Graphics;
using Gdiplus::GraphicsPath;
using Gdiplus::PointF;
using Gdiplus::RectF;
using Gdiplus::REAL;
using Gdiplus::SolidBrush;

const float WIDTH = 1280.0f;
const float HEIGHT = 720.0f;
const int PLAYER_MAX = 4;
const unsigned int BUTTON_A = 0x0800;
// Between two sounds, if sounds.ini has no other times
const int LOOP_TIME = 1600; // While a remote pairs
const int WAIT_TIME = 4000; // While no remote is there
const int LOOP_LOUD_TIME = 5000; // After that, the loop has half the volume
const int WARM_UP_TIME = 500;    // Of the speakers, before the first sound

/******************************************************************************
 * Files of the disc. All numbers have the high byte first
 ******************************************************************************/
using Bytes = std::vector<uint8_t>;

// Reads numbers, and gives 0 behind the end
struct Reader {
    const Bytes& data;

    uint32_t Get8(size_t at) const {
        return at < data.size() ? data[at] : 0;
    }
    uint32_t Get16(size_t at) const {
        return Get8(at) << 8 | Get8(at + 1);
    }
    uint32_t Get32(size_t at) const {
        return Get16(at) << 16 | Get16(at + 2);
    }
};

Bytes ReadDisc(const char* pPath) {
    DVDFileInfo info;
    if (!DVDOpen(pPath, &info)) {
        return {};
    }
    // The disc reads blocks of 32 bytes, to an address of 32 bytes
    const size_t size = (info.length + 31) & ~size_t(31);
    Bytes buffer(size + 31);
    uint8_t* pAligned = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(buffer.data()) + 31) & ~uintptr_t(31));
    const s32 result = DVDReadPrio(&info, pAligned, static_cast<s32>(size), 0, 2);
    Bytes data;
    if (result > 0) {
        data.assign(pAligned, pAligned + info.length);
    }
    DVDClose(&info);
    return data;
}

// Yaz0: copies of earlier bytes
Bytes Unpack(const Bytes& rData) {
    const Reader in = {rData};
    if (in.Get32(0) != 0x59617A30) {
        return rData;
    }
    const size_t size = in.Get32(4);
    Bytes out;
    out.reserve(size);
    size_t at = 16;
    while (out.size() < size && at < rData.size()) {
        const uint32_t flags = in.Get8(at++);
        for (int bit = 7; bit >= 0 && out.size() < size && at < rData.size(); bit--) {
            if (flags >> bit & 1) {
                out.push_back(static_cast<uint8_t>(in.Get8(at++)));
                continue;
            }
            const uint32_t code = in.Get16(at);
            at += 2;
            const size_t back = (code & 0xFFF) + 1;
            const size_t num = code >> 12 != 0 ? (code >> 12) + 2 : in.Get8(at++) + 0x12;
            if (back > out.size()) {
                return {};
            }
            for (size_t i = 0; i < num; i++) {
                out.push_back(out[out.size() - back]);
            }
        }
    }
    return out;
}

// One file of an archive, by its name without folders
Bytes FindInArchive(const Bytes& rData, const char* pName) {
    const Reader in = {rData};
    if (in.Get32(0) != 0x55AA382D) {
        return {};
    }
    const size_t root = in.Get32(4);
    const size_t num = in.Get32(root + 8);
    const size_t names = root + num * 12;
    for (size_t i = 1; i < num; i++) {
        const size_t node = root + i * 12;
        const size_t name = names + (in.Get32(node) & 0xFFFFFF);
        const size_t length = std::strlen(pName) + 1;
        const size_t start = in.Get32(node + 4);
        const size_t size = in.Get32(node + 8);
        if (in.Get8(node) == 0 && name + length <= rData.size() && std::memcmp(&rData[name], pName, length) == 0 &&
            start <= rData.size() && size <= rData.size() - start) {
            return Bytes(rData.begin() + start, rData.begin() + start + size);
        }
    }
    return {};
}

uint32_t MakeColor(uint32_t a, uint32_t r, uint32_t g, uint32_t b) {
    return a << 24 | r << 16 | g << 8 | b;
}

// A picture in a TPL file. Knows the formats that this window needs
std::unique_ptr<Bitmap> DecodePicture(const Bytes& rData) {
    const Reader in = {rData};
    if (in.Get32(0) != 0x0020AF30 || in.Get32(4) == 0) {
        return nullptr;
    }
    const size_t header = in.Get32(in.Get32(8));
    const int height = static_cast<int>(in.Get16(header));
    const int width = static_cast<int>(in.Get16(header + 2));
    const uint32_t format = in.Get32(header + 4);
    size_t at = in.Get32(header + 8);
    if (width == 0 || height == 0 || width > 1024 || height > 1024 || (format != 2 && format != 3 && format != 5)) {
        return nullptr;
    }

    auto pBitmap = std::make_unique<Bitmap>(width, height, PixelFormat32bppARGB);
    const int blockWidth = format == 2 ? 8 : 4;
    for (int top = 0; top < height; top += 4) {
        for (int left = 0; left < width; left += blockWidth) {
            for (int i = 0; i < blockWidth * 4; i++) {
                uint32_t color;
                if (format == 2) { // Brightness and alpha, 4 bits
                    const uint32_t value = in.Get8(at++);
                    const uint32_t gray = (value & 15) * 17;
                    color = MakeColor((value >> 4) * 17, gray, gray, gray);
                } else {
                    const uint32_t value = in.Get16(at);
                    at += 2;
                    if (format == 3) { // Brightness and alpha, 8 bits
                        const uint32_t gray = value & 255;
                        color = MakeColor(value >> 8, gray, gray, gray);
                    } else if (value & 0x8000) {
                        color = MakeColor(255, (value >> 10 & 31) * 255 / 31, (value >> 5 & 31) * 255 / 31,
                                          (value & 31) * 255 / 31);
                    } else {
                        color = MakeColor((value >> 12 & 7) * 255 / 7, (value >> 8 & 15) * 17, (value >> 4 & 15) * 17,
                                          (value & 15) * 17);
                    }
                }
                const int x = left + i % blockWidth;
                const int y = top + i / blockWidth;
                if (x < width && y < height) {
                    pBitmap->SetPixel(x, y, Color(color));
                }
            }
        }
    }
    return pBitmap;
}

/******************************************************************************
 * Drawing
 ******************************************************************************/
// Multiplies the colors of a picture. The dark parts become dark, white becomes light
class Tint {
public:
    Tint(Color light, Color dark = Color(255, 0, 0, 0)) {
        Set(light, dark);
        mAttributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY); // No light edges
    }

    void Set(Color light, Color dark = Color(255, 0, 0, 0)) {
        Gdiplus::ColorMatrix matrix = {};
        const BYTE lights[3] = {light.GetR(), light.GetG(), light.GetB()};
        const BYTE darks[3] = {dark.GetR(), dark.GetG(), dark.GetB()};
        for (int i = 0; i < 3; i++) {
            matrix.m[i][i] = (lights[i] - darks[i]) / 255.0f;
            matrix.m[4][i] = darks[i] / 255.0f;
        }
        matrix.m[3][3] = light.GetA() / 255.0f;
        matrix.m[4][4] = 1.0f;
        mAttributes.SetColorMatrix(&matrix);
    }

    const Gdiplus::ImageAttributes* Get() const {
        return &mAttributes;
    }

private:
    Gdiplus::ImageAttributes mAttributes;
};

const Color WHITE(255, 255, 255, 255);

void DrawPart(Graphics& g, Bitmap* pBitmap, RectF to, RectF from, const Tint& rTint) {
    if (pBitmap != nullptr) {
        g.DrawImage(pBitmap, to, from.X, from.Y, from.Width, from.Height, Gdiplus::UnitPixel, rTint.Get());
    }
}

void DrawPicture(Graphics& g, Bitmap* pBitmap, RectF to, const Tint& rTint) {
    if (pBitmap != nullptr) {
        DrawPart(g, pBitmap, to,
                 RectF(0, 0, static_cast<REAL>(pBitmap->GetWidth()), static_cast<REAL>(pBitmap->GetHeight())), rTint);
    }
}

void AddRound(GraphicsPath& rPath, RectF r, float radius) {
    const float d = radius * 2;
    rPath.AddArc(r.X, r.Y, d, d, 180, 90);
    rPath.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    rPath.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    rPath.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    rPath.CloseFigure();
}

void FillRound(Graphics& g, RectF r, float radius, Color color) {
    GraphicsPath path;
    AddRound(path, r, radius);
    const SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

void DrawPanel(Graphics& g, RectF r) {
    GraphicsPath path;
    AddRound(path, r, 16);
    const Gdiplus::LinearGradientBrush brush(RectF(r.X, r.Y - 1, r.Width, r.Height + 2), Color(225, 9, 44, 70),
                                             Color(205, 16, 74, 116), Gdiplus::LinearGradientModeVertical);
    g.FillPath(&brush, &path);
    const Gdiplus::Pen pen(Color(255, 44, 62, 78), 4);
    g.DrawPath(&pen, &path);
}

void FillCircle(Graphics& g, float x, float y, float radius, Color color) {
    const SolidBrush brush(color);
    g.FillEllipse(&brush, x - radius, y - radius, radius * 2, radius * 2);
}

void DrawRing(Graphics& g, float x, float y, float radius, float width, Color color) {
    const Gdiplus::Pen pen(color, width);
    g.DrawEllipse(&pen, x - radius, y - radius, radius * 2, radius * 2);
}

/******************************************************************************
 * Letters, from the font of the game
 ******************************************************************************/
class Font {
public:
    bool Load(const Bytes& rData) {
        const Reader in = {rData};
        if (in.Get32(0) != 0x52464E54) { // RFNT
            return false;
        }
        size_t glyphs = 0;
        size_t at = in.Get16(12);
        for (uint32_t i = 0; i < in.Get16(14) && at + 8 <= rData.size(); i++) {
            const uint32_t kind = in.Get32(at);
            if (kind == 0x54474C50) { // TGLP
                glyphs = at + 8;
            } else if (kind == 0x43574448) { // CWDH
                for (uint32_t glyph = in.Get16(at + 8); glyph <= in.Get16(at + 10); glyph++) {
                    const size_t place = at + 16 + (glyph - in.Get16(at + 8)) * 3;
                    mWidths[glyph] = {static_cast<int8_t>(in.Get8(place)), static_cast<int>(in.Get8(place + 1)),
                                      static_cast<int8_t>(in.Get8(place + 2))};
                }
            } else if (kind == 0x434D4150) { // CMAP
                AddLetters(in, at + 8);
            }
            const uint32_t size = in.Get32(at + 4);
            if (size == 0) {
                break;
            }
            at += size;
        }
        if (glyphs == 0 || in.Get16(glyphs + 10) != 2) { // Only 4 bits of alpha and of brightness
            return false;
        }

        mCellWidth = in.Get8(glyphs);
        mCellHeight = in.Get8(glyphs + 1);
        const uint32_t sheetSize = in.Get32(glyphs + 4);
        const uint32_t columns = in.Get16(glyphs + 12);
        const uint32_t rows = in.Get16(glyphs + 14);
        const uint32_t sheetWidth = in.Get16(glyphs + 16);
        const uint32_t sheets = in.Get32(glyphs + 20);
        if (columns == 0 || rows == 0) {
            return false;
        }
        for (const auto& [letter, glyph] : mGlyphs) {
            const uint32_t place = glyph % (columns * rows);
            const uint32_t left = place % columns * (mCellWidth + 1) + 1;
            const uint32_t top = place / columns * (mCellHeight + 1) + 1;
            const size_t sheet = sheets + size_t(glyph / (columns * rows)) * sheetSize;
            auto pBitmap = std::make_unique<Bitmap>(mCellWidth, mCellHeight, PixelFormat32bppARGB);
            auto pPlain = std::make_unique<Bitmap>(mCellWidth, mCellHeight, PixelFormat32bppARGB);
            for (uint32_t y = 0; y < mCellHeight; y++) {
                for (uint32_t x = 0; x < mCellWidth; x++) {
                    const uint32_t px = left + x;
                    const uint32_t py = top + y;
                    const uint32_t dot = (py / 4 * (sheetWidth / 8) + px / 8) * 32 + py % 4 * 8 + px % 8;
                    const uint32_t value = in.Get8(sheet + dot);
                    const uint32_t gray = (value & 15) * 17;
                    pBitmap->SetPixel(x, y, Color(MakeColor((value >> 4) * 17, gray, gray, gray)));
                    pPlain->SetPixel(x, y, Color(MakeColor((value >> 4) * gray / 15, 255, 255, 255)));
                }
            }
            mBitmaps[letter] = std::move(pBitmap);
            mPlain[letter] = std::move(pPlain);
        }
        return !mBitmaps.empty();
    }

    float GetWidth(const char* pText, float size) const {
        float width = 0;
        for (; *pText != '\0' && *pText != '\n'; pText++) {
            const auto it = mGlyphs.find(static_cast<uint8_t>(*pText));
            width += it != mGlyphs.end() ? GetGlyph(it->second).step : mCellWidth * 0.4f;
        }
        return width * size / mCellHeight;
    }

    // size is the height of a line. Letters have a dark edge, except the plain ones
    void Draw(Graphics& g, float x, float y, float size, Color color, const char* pText, bool plain = false) const {
        const Tint tint(color);
        const float scale = size / mCellHeight;
        const float start = x;
        for (; *pText != '\0'; pText++) {
            if (*pText == '\n') {
                x = start;
                y += size * 1.15f;
                continue;
            }
            const auto it = mGlyphs.find(static_cast<uint8_t>(*pText));
            if (it == mGlyphs.end()) {
                x += mCellWidth * 0.4f * scale;
                continue;
            }
            const Glyph glyph = GetGlyph(it->second);
            DrawPicture(g, (plain ? mPlain : mBitmaps).at(it->first).get(),
                        RectF(x + glyph.left * scale, y, mCellWidth * scale, mCellHeight * scale), tint);
            x += glyph.step * scale;
        }
    }

private:
    struct Glyph {
        int left;
        int width;
        int step;
    };

    Glyph GetGlyph(uint32_t glyph) const {
        const auto it = mWidths.find(glyph);
        return it != mWidths.end() ? it->second : Glyph{0, 0, static_cast<int>(mCellWidth)};
    }

    void AddLetters(const Reader& in, size_t at) {
        const uint32_t first = in.Get16(at);
        const uint32_t last = in.Get16(at + 2);
        const uint32_t method = in.Get16(at + 4);
        at += 12;
        if (method == 2) {
            for (uint32_t i = 0; i < in.Get16(at); i++) {
                Add(in.Get16(at + 2 + i * 4), in.Get16(at + 4 + i * 4));
            }
            return;
        }
        for (uint32_t letter = first; letter <= last && letter < 256; letter++) {
            Add(letter, method == 0 ? in.Get16(at) + letter - first : in.Get16(at + (letter - first) * 2));
        }
    }

    void Add(uint32_t letter, uint32_t glyph) {
        if (letter < 256 && glyph != 0xFFFF) {
            mGlyphs[letter] = glyph;
        }
    }

    std::map<uint32_t, uint32_t> mGlyphs;
    std::map<uint32_t, Glyph> mWidths;
    std::map<uint32_t, std::unique_ptr<Bitmap>> mBitmaps;
    std::map<uint32_t, std::unique_ptr<Bitmap>> mPlain;
    uint32_t mCellWidth = 1;
    uint32_t mCellHeight = 1;
};

/******************************************************************************
 * Sounds
 ******************************************************************************/
// Mixes the sounds, so that one does not cut off another. The device stays open, or
// speakers that sleep swallow the start of each sound
class Speaker {
public:
    ~Speaker() {
        for (SDL_AudioStream* pStream : mStreams) {
            SDL_DestroyAudioStream(pStream);
        }
        if (mDevice != 0) {
            SDL_CloseAudioDevice(mDevice);
        }
    }

    // A hidden test is silent, but it can write the sound to a file
    void Open(bool hidden) {
        const char* pDriver = SDL_getenv("SDL_AUDIO_DRIVER");
        if (hidden && (pDriver == nullptr || std::strcmp(pDriver, "disk") != 0)) {
            return;
        }
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            mDevice = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        }
        if (mDevice == 0) {
            std::fprintf(stderr, "Pairing window: no sound, %s\n", SDL_GetError());
        }
    }

    void Play(const std::wstring& rPath, bool loop, float volume) {
        if (mDevice == 0) {
            return;
        }
        std::erase_if(mStreams, [](SDL_AudioStream* pStream) {
            const bool done = SDL_GetAudioStreamQueued(pStream) == 0 && SDL_GetAudioStreamAvailable(pStream) == 0;
            if (done) {
                SDL_DestroyAudioStream(pStream);
            }
            return done;
        });

        char path[MAX_PATH * 3];
        SDL_AudioSpec spec;
        Uint8* pData = nullptr;
        Uint32 size = 0;
        if (WideCharToMultiByte(CP_UTF8, 0, rPath.c_str(), -1, path, sizeof(path), nullptr, nullptr) == 0 ||
            !SDL_LoadWAV(path, &spec, &pData, &size)) {
            return;
        }
        if (SDL_AudioStream* pStream = SDL_CreateAudioStream(&spec, nullptr)) {
            SDL_SetAudioStreamGain(pStream, volume);
            SDL_BindAudioStream(mDevice, pStream); // First, it sets the format to convert to
            if (!SDL_PutAudioStreamData(pStream, pData, static_cast<int>(size)) || !SDL_FlushAudioStream(pStream)) {
                std::fprintf(stderr, "Pairing window: no sound, %s\n", SDL_GetError());
            }
            mStreams.push_back(pStream);
            if (loop) {
                mpLoop = pStream;
            }
        }
        SDL_free(pData);
    }

    void StopLoop() {
        const auto it = std::find(mStreams.begin(), mStreams.end(), mpLoop);
        if (it != mStreams.end()) {
            SDL_DestroyAudioStream(*it);
            mStreams.erase(it);
        }
        mpLoop = nullptr;
    }

private:
    SDL_AudioDeviceID mDevice = 0;
    std::vector<SDL_AudioStream*> mStreams;
    SDL_AudioStream* mpLoop = nullptr; // Only valid if it is in the list
};

/******************************************************************************
 * The window
 ******************************************************************************/
const RectF START_BUTTON(972, 640, 260, 66);

// Where 1, 2 and the red button are on the pictures
const RectF FRONT(104, 112, 84, 287);
const RectF BACK(700, 112, 84, 287);

const Color PLAYER_COLORS[PLAYER_MAX] = {Color(255, 30, 110, 220), Color(255, 220, 50, 50), Color(255, 30, 160, 70),
                                         Color(255, 220, 150, 0)};

class Window {
public:
    int Run(bool hidden, bool barBelow) {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
            return 1;
        }
        mpSpeaker->Open(hidden);
        const ULONGLONG openTime = GetTickCount64();
        Load();

        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW windowClass = {sizeof(windowClass)};
        windowClass.lpfnWndProc = OnMessage;
        windowClass.hInstance = instance;
        windowClass.hIcon = LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
        windowClass.lpszClassName = L"PortRemoteWindow";
        RegisterClassExW(&windowClass);

        const DPI_AWARENESS_CONTEXT old =
            SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        const UINT dpi = GetDpiForSystem();
        RECT rect = {0, 0, MulDiv(1280, dpi, 96), MulDiv(720, dpi, 96)};
        RECT work;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const float fit = std::min({1.0f, (work.right - work.left) * 0.92f / rect.right,
                                    (work.bottom - work.top) * 0.88f / rect.bottom});
        rect.right = static_cast<LONG>(rect.right * fit);
        rect.bottom = static_cast<LONG>(rect.bottom * fit);
        AdjustWindowRectExForDpi(&rect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
        const int width = rect.right - rect.left;
        const int height = rect.bottom - rect.top;
        mWindow = CreateWindowExW(0, L"PortRemoteWindow", L"Wii Sports Native - Controller pairing",
                                  WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - width) / 2,
                                  work.top + (work.bottom - work.top - height) / 2, width, height, nullptr, nullptr,
                                  instance, this);
        if (mWindow != nullptr) {
            PortAuroraOpenRemotes(barBelow);
            std::thread pairing([this] {
                PortPairRemotes([this] { return mClosed.load(); },
                                [this](PortPairStep step, unsigned long) {
                                    mStep = step;
                                    mStepTime = GetTickCount64();
                                });
            });
            if (!hidden) {
                ShowWindow(mWindow, SW_SHOWNORMAL);
                SetForegroundWindow(mWindow);
            }
            LoadTimes();
            mMenuTime = openTime + WARM_UP_TIME;
            mNextWait = GetTickCount64() + mWaitTime;
            SetTimer(mWindow, 1, 30, nullptr);

            MSG message;
            while (!mClosed && GetMessageW(&message, nullptr, 0, 0) > 0) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            mClosed = true;
            for (int i = 0; i < PLAYER_MAX; i++) {
                PortAuroraSetMotor(i, 0);
            }
            DestroyWindow(mWindow);
            if (!mStart) {
                PortRemoteEnd(); // Before the wait, so that the remotes turn off at once
            }
            pairing.join(); // Up to 4 seconds, if it searches
            if (!mStart) {
                PortPairDisconnect(); // One that was paired at the last moment
            }
        }
        if (mStart) {
            // The last sound goes on while the game loads
            std::thread([pSpeaker = std::move(mpSpeaker)] { Sleep(3000); }).detach();
        }
        mpSpeaker.reset();
        SetThreadDpiAwarenessContext(old);
        UnregisterClassW(L"PortRemoteWindow", instance);

        FreeSurface();
        mpBack.reset();
        mpButtons.reset();
        mpSmall.reset();
        mpButton.reset();
        mpHand.reset();
        mFont = Font();
        Gdiplus::GdiplusShutdown(token);
        return mWindow == nullptr || mStart;
    }

private:
    void Load() {
        // Like the game, for the US disc
        const Bytes home = FindInArchive(Unpack(ReadDisc("/US/SportsStatic/local.carc")), "homeBtn_ENG.arc");
        const Bytes entry = FindInArchive(Unpack(ReadDisc("/US/RPCommon/local.carc")), "rimoconEntry.arc");
        mFont.Load(FindInArchive(Unpack(ReadDisc("/US/Font/font.carc")), "pac_nRodDb_62_IA4.brfnt"));
        mpBack = DecodePicture(FindInArchive(home, "rv_cntrl_back_b.tpl"));
        mpButtons = DecodePicture(FindInArchive(home, "rv_cntrl_btn_d.tpl"));
        mpHand = DecodePicture(FindInArchive(home, "defcursor_final64_a.tpl"));
        mpSmall = DecodePicture(FindInArchive(entry, "ist_rimoconMini_00.tpl"));
        mpButton = DecodePicture(FindInArchive(entry, "ist_button_00.tpl"));
    }

    static std::wstring GetFolder() {
        wchar_t program[MAX_PATH];
        const DWORD length = GetModuleFileNameW(nullptr, program, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) {
            return L"";
        }
        std::wstring folder(program, length);
        folder.resize(folder.find_last_of(L'\\') + 1);
        return folder;
    }

    void LoadTimes() {
        const std::wstring path = GetFolder() + L"sounds\\sounds.ini";
        const auto read = [&](const wchar_t* pKey, int time) {
            return std::max<int>(GetPrivateProfileIntW(L"Repeat", pKey, time, path.c_str()), 500);
        };
        mLoopTime = read(L"Pairing", LOOP_TIME);
        mWaitTime = read(L"Waiting", WAIT_TIME);
    }

    // Plays the first of these files that is there
    void Play(std::initializer_list<const wchar_t*> names, bool loop = false, float volume = 1.0f) {
        const std::wstring folder = GetFolder();
        for (const wchar_t* pName : names) {
            for (const wchar_t* pPlace : {L"sounds\\", L""}) {
                const std::wstring path = folder + pPlace + pName + L".wav";
                if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    mpSpeaker->Play(path, loop, volume);
                    return;
                }
            }
        }
    }

    // Windows can connect a remote before it says that the pairing is done
    bool IsPairedConnected() const {
        return mConnectTime > mPairTime;
    }

    // The sounds are files of the player, next to the program. None are needed
    void UpdateSound(bool connected, bool lost) {
        const ULONGLONG now = GetTickCount64();
        const PortPairStep step = mStep;
        const bool newStep = mStepTime != mSoundStepTime;
        mSoundStepTime = mStepTime;
        if (newStep && step == PortPairStep::Found) {
            mPairTime = now;
        }
        if (mMenuTime != 0 && now >= mMenuTime) {
            mMenuTime = 0;
            Play({L"Menu", L"remotes", L"strap_push_ab"});
        }

        if (connected || lost) {
            mNextLoop = now + mLoopTime;
        }
        const bool waiting = GetNum() == 0 && (step == PortPairStep::Search || step == PortPairStep::NoBluetooth);
        if (!waiting || lost) {
            mNextWait = now + mWaitTime;
        }
        if (connected || lost || (newStep && step != PortPairStep::Found)) {
            mpSpeaker->StopLoop(); // Also in the middle
        }
        if (connected) {
            if (GetNum() == PLAYER_MAX) {
                Play({L"All connected", L"calibration_all_ok", L"Approved", L"calibration_ok"});
            } else {
                Play({L"Approved", L"calibration_ok"});
            }
        } else if (lost) {
            Play({L"Back"});
        } else if (newStep && step == PortPairStep::Found && now - mFoundTime > 10000) { // Not for the second try
            Play({L"Found", L"calibration_check_in"});
            mFoundTime = now;
            mNextLoop = now + mLoopTime;
        } else if (newStep && step == PortPairStep::Again && !IsPairedConnected()) {
            Play({L"Again"});
            mNextLoop = now + mLoopTime;
        } else if (step == PortPairStep::Found && !IsPairedConnected() && now >= mNextLoop) {
            // The second try soon after the first is still the same loop
            if (mLoopTimeLast == 0 || now - mLoopTimeLast > 10000 || mConnectTime > mLoopTimeLast) {
                mLoopStart = now;
            }
            mLoopTimeLast = now;
            Play({L"Choose 4", L"calibration_checking_loop"}, true, now - mLoopStart >= LOOP_LOUD_TIME ? 0.5f : 1.0f);
            mNextLoop = now + mLoopTime;
        } else if (waiting && now >= mNextWait) {
            Play({L"Waiting"});
            mNextWait = now + mWaitTime;
        }
    }

    static LRESULT CALLBACK OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message == WM_NCCREATE) {
            const CREATESTRUCTW* pCreate = reinterpret_cast<const CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pCreate->lpCreateParams));
        }
        Window* pThis = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (pThis == nullptr) {
            return DefWindowProcW(window, message, wParam, lParam);
        }

        switch (message) {
        case WM_TIMER:
            pThis->Update();
            InvalidateRect(window, nullptr, FALSE);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            pThis->Paint(BeginPaint(window, &paint));
            EndPaint(window, &paint);
            return 0;
        }
        case WM_PRINTCLIENT:
            pThis->Paint(reinterpret_cast<HDC>(wParam));
            return 0;
        case WM_MOUSEMOVE: {
            pThis->mMouse = pThis->ToPlace(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            pThis->mMouseInside = true;
            TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_MOUSELEAVE:
            pThis->mMouseInside = false;
            return 0;
        case WM_LBUTTONUP:
            if (START_BUTTON.Contains(pThis->ToPlace(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)))) {
                pThis->Close(true);
            } else {
                pThis->Play({L"Select"});
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_RETURN) {
                pThis->Close(true);
            } else if (wParam == VK_ESCAPE) {
                pThis->Close(false);
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && pThis->mpHand != nullptr) {
                SetCursor(nullptr); // The hand of the game is there
                return TRUE;
            }
            break;
        case WM_CLOSE:
            pThis->Close(false);
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    void Close(bool start) {
        if (mClosed) {
            return;
        }
        mStart = start;
        mClosed = true;
        if (start) {
            Play({L"Load", L"calibration_all_ok"});
        } else {
            Play({L"Select"});
        }
        ShowWindow(mWindow, SW_HIDE);
        PostMessageW(mWindow, WM_NULL, 0, 0);
    }

    void GetView(int width, int height, float* pScale, float* pLeft, float* pTop) const {
        *pScale = std::min(width / WIDTH, height / HEIGHT);
        *pLeft = (width - WIDTH * *pScale) / 2;
        *pTop = (height - HEIGHT * *pScale) / 2;
    }

    PointF ToPlace(int x, int y) const {
        RECT rect;
        GetClientRect(mWindow, &rect);
        float scale, left, top;
        GetView(std::max(rect.right, 1L), std::max(rect.bottom, 1L), &scale, &left, &top);
        return PointF((x - left) / scale, (y - top) / scale);
    }

    void Update() {
        PortRemoteAssign();
        const ULONGLONG now = GetTickCount64();
        bool connected = false;
        bool lost = false;
        for (int i = 0; i < PLAYER_MAX; i++) {
            const PortRemoteState old = mRemotes[i];
            // Aurora is not there to ask 200 times per second
            for (int j = 0; j < 6; j++) {
                mRemotes[i] = PortRemoteGet(i);
            }
            const PortRemoteState& rNew = mRemotes[i];
            if (rNew.connected && !old.connected) {
                mRumbleEnd[i] = now + 300; // Tells which one it is
                mReadyTime[i] = now + 1000; // The player still holds 1 and 2
                mConnectTime = now;
                mConnectPlayer = i;
                connected = true;
            } else if (!rNew.connected && old.connected) {
                mLostTime = now;
                mLostPlayer = i;
                lost = true;
            }
            PortAuroraSetMotor(i, now < mRumbleEnd[i]);

            const unsigned int pressed = rNew.buttons & ~old.buttons;
            if ((pressed & BUTTON_A) != 0 && rNew.pointer && START_BUTTON.Contains(GetHand(rNew))) {
                Close(true);
                return;
            }
            if (pressed != 0 && old.connected && now >= mReadyTime[i]) {
                Play({L"Select"});
            }
        }
        UpdateSound(connected, lost);
    }

    static PointF GetHand(const PortRemoteState& rState) {
        return PointF((rState.x + 1) * WIDTH / 2, (rState.y + 1) * HEIGHT / 2);
    }

    int GetNum() const {
        return static_cast<int>(std::count_if(mRemotes.begin(), mRemotes.end(),
                                              [](const PortRemoteState& rState) { return rState.connected; }));
    }

    // The place that the remote gets that is pairing now, or -1
    int GetPairingPlayer(ULONGLONG now) const {
        const PortPairStep step = mStep;
        const ULONGLONG age = now - mStepTime;
        const bool pairing = step == PortPairStep::Found || (step == PortPairStep::Again && age < 8000) ||
                             ((step == PortPairStep::Once || step == PortPairStep::Forever) && age < 15000);
        if (!pairing || IsPairedConnected()) {
            return -1;
        }
        const auto it = std::find_if(mRemotes.begin(), mRemotes.end(),
                                     [](const PortRemoteState& rState) { return !rState.connected; });
        return it != mRemotes.end() ? static_cast<int>(it - mRemotes.begin()) : -1;
    }

    enum Mood { MOOD_WAIT, MOOD_WORK, MOOD_GOOD, MOOD_BAD };

    // The newest thing that happened
    std::string GetStatus(Mood* pMood) const {
        const ULONGLONG now = GetTickCount64();
        const PortPairStep step = mStep;
        const ULONGLONG stepAge = now - mStepTime;
        const bool recentConnect = mConnectTime != 0 && now - mConnectTime < 6000;
        const bool recentLost = mLostTime != 0 && now - mLostTime < 6000;

        if (step == PortPairStep::Found && !IsPairedConnected()) {
            *pMood = MOOD_WORK;
            return "Found a Wii Remote. Pairing... Keep holding 1 and 2.";
        }
        if (recentConnect && (!recentLost || mConnectTime >= mLostTime)) {
            *pMood = MOOD_GOOD;
            const std::string player = "Player " + std::to_string(mConnectPlayer + 1) + " is connected.";
            return step == PortPairStep::Forever ? player + " This remote remembers the PC."
                   : step == PortPairStep::Once  ? player + " You can let go of the buttons."
                                                 : player;
        }
        if (recentLost) {
            *pMood = MOOD_BAD;
            return "Player " + std::to_string(mLostPlayer + 1) + " lost the connection.";
        }
        if ((step == PortPairStep::Once || step == PortPairStep::Forever) && stepAge < 15000 &&
            !IsPairedConnected()) {
            *pMood = MOOD_WORK;
            return "Paired. Waiting for the Wii Remote to connect...";
        }
        if (step == PortPairStep::Again && stepAge < 8000) {
            *pMood = MOOD_BAD;
            return "That did not work yet. Keep holding, it tries again.";
        }
        if (step == PortPairStep::NoBluetooth) {
            *pMood = MOOD_BAD;
            return "Bluetooth is off or missing. Turn it on, then open this window again.";
        }
        const int num = GetNum();
        *pMood = num == 0 ? MOOD_WAIT : MOOD_GOOD;
        return num == 0            ? "Looking for Wii Remotes..."
               : num == PLAYER_MAX ? "All four Wii Remotes are connected."
               : num == 1          ? "1 Wii Remote is connected. Add another one, or start the game."
                                   : std::to_string(num) + " Wii Remotes are connected. Add another one, or start the game.";
    }

    // What never changes. It is drawn once for each size of the window
    void DrawStatic(Graphics& g) {
        // The blue room of the menus
        const Gdiplus::LinearGradientBrush blue(RectF(0, 80, WIDTH, 560), Color(255, 24, 118, 190),
                                                Color(255, 150, 214, 246), 35.0f);
        g.FillRectangle(&blue, RectF(0, 84, WIDTH, 544));
        g.SetClip(RectF(0, 84, WIDTH, 544));
        for (int i = 0; i < 3; i++) {
            DrawRing(g, 1010, 330, 210.0f + i * 95, 46.0f - i * 12, Color(static_cast<BYTE>(46 - i * 12), 255, 255, 255));
        }
        for (int i = 0; i < 5; i++) {
            const SolidBrush light(Color(16, 255, 255, 255));
            const PointF beam[] = {{i * 270.0f - 60, 84}, {i * 270.0f + 60, 84}, {i * 270.0f - 90, 628}, {i * 270.0f - 260, 628}};
            g.FillPolygon(&light, beam, 4);
        }
        g.ResetClip();

        // The heading
        const Gdiplus::LinearGradientBrush gray(RectF(0, 24, 10, 60), Color(255, 150, 150, 150),
                                                Color(255, 108, 108, 108), Gdiplus::LinearGradientModeVertical);
        const PointF tab[] = {{0, 26}, {392, 26}, {436, 80}, {0, 80}};
        g.FillPolygon(&gray, tab, 4);
        const SolidBrush line(Color(255, 118, 118, 118));
        g.FillRectangle(&line, RectF(0, 78, WIDTH, 6));
        g.FillRectangle(&line, RectF(0, 628, WIDTH, 4));
        mFont.Draw(g, 48, 35, 34, WHITE, "Controller pairing");

        // The two ways
        const RectF ways(48, 98, 1184, 316);
        DrawPanel(g, ways);
        const Gdiplus::Pen split(Color(255, 44, 62, 78), 4);
        g.DrawLine(&split, 640.0f, 100.0f, 640.0f, 412.0f);
        DrawPicture(g, mpBack.get(), FRONT, WHITE);
        DrawPicture(g, mpButtons.get(), FRONT, WHITE);
        DrawPicture(g, mpBack.get(), BACK, WHITE);
        DrawBattery(g);

        const Color soft(255, 196, 224, 240);
        mFont.Draw(g, 252, 131, 30, WHITE, "Hold 1 and 2");
        DrawTag(g, 252, 178, Color(255, 28, 150, 190), "One time");
        mFont.Draw(g, 252, 236, 22, soft, "Hold both buttons until the\nstatus says connected.\n\nThe remote forgets this PC\nwhen it turns off.");
        mFont.Draw(g, 848, 131, 30, WHITE, "Press the red button");
        DrawTag(g, 848, 178, Color(255, 206, 44, 44), "Permanent");
        mFont.Draw(g, 848, 236, 22, soft, "It is under the battery cover\non the back.\n\nAny button connects it later.\nIt forgets your Wii.");

        DrawPanel(g, RectF(48, 426, 1184, 54));
        DrawPanel(g, RectF(48, 492, 1184, 126));
        mFont.Draw(g, 48, 660, 24, Color(255, 110, 110, 110), "Enter: start the game    Esc: close", true);
    }

    void DrawTag(Graphics& g, float x, float y, Color color, const char* pText) const {
        FillRound(g, RectF(x, y, mFont.GetWidth(pText, 22) + 36, 36), 18, color);
        mFont.Draw(g, x + 18, y + 6, 22, WHITE, pText);
    }

    // The open battery case, on the plain back of a remote
    static void DrawBattery(Graphics& g) {
        const float x = BACK.X + BACK.Width / 2;
        FillRound(g, RectF(x - 28, BACK.Y + 118, 56, 140), 7, Color(255, 120, 126, 132));
        FillRound(g, RectF(x - 25, BACK.Y + 121, 50, 134), 5, Color(255, 176, 182, 188));
        for (int i = 0; i < 2; i++) {
            const RectF cell(x - 22 + i * 23, BACK.Y + 126, 21, 100);
            const Gdiplus::LinearGradientBrush metal(RectF(cell.X - 1, cell.Y, cell.Width + 2, cell.Height),
                                                     Color(255, 236, 240, 244), Color(255, 128, 136, 146),
                                                     Gdiplus::LinearGradientModeHorizontal);
            g.FillRectangle(&metal, cell);
            const SolidBrush band(Color(255, 60, 118, 176));
            g.FillRectangle(&band, RectF(cell.X, cell.Y + 24, cell.Width, 58));
        }
        FillCircle(g, x, BACK.Y + 241, 7.5f, Color(255, 120, 20, 20));
        FillCircle(g, x, BACK.Y + 241, 6, Color(255, 226, 34, 34));
    }

    void DrawStartButton(Graphics& g, bool hover) const {
        const Tint tint = hover ? Tint(Color(255, 150, 240, 246)) : Tint(WHITE);
        RectF r = START_BUTTON;
        if (hover) {
            r.Inflate(6, 3);
        }
        // The ends keep their form
        const float ends[4] = {0, 32, 160, 192};
        const float places[4] = {r.X, r.X + 30, r.GetRight() - 30, r.GetRight()};
        for (int i = 0; i < 3; i++) {
            DrawPart(g, mpButton.get(), RectF(places[i], r.Y, places[i + 1] - places[i] + (i < 2 ? 0.5f : 0), r.Height),
                     RectF(ends[i], 0, ends[i + 1] - ends[i], 72), tint);
        }
        const char* pText = "Start game";
        mFont.Draw(g, r.X + (r.Width - mFont.GetWidth(pText, 32)) / 2, r.Y + r.Height / 2 - 17, 32,
                   Color(255, 20, 40, 52), pText, true);
    }

    void DrawRemote(Graphics& g, int player, bool pairing, ULONGLONG now) const {
        const PortRemoteState& rState = mRemotes[player];
        const float x = 48 + player * 296.0f;
        if (player > 0) {
            const Gdiplus::Pen pen(Color(120, 120, 160, 190), 2);
            g.DrawLine(&pen, x, 508.0f, x, 602.0f);
        }

        // It shakes with the real one
        const float shake = now < mRumbleEnd[player] ? 3 * std::sin(now * 0.09f) : 0.0f;
        RectF r(x + 40 + shake, 500, 38, 109);
        Tint tint(rState.connected ? WHITE : Color(110, 150, 160, 170));
        if (rState.connected) {
            FillRound(g, RectF(x + 28, 497, 62, 116), 16, Color(70, 150, 240, 255));
        } else if (pairing) {
            // Grows and lights up, about once per second
            const float beat = 0.5f - 0.5f * std::cos(now * 0.0063f);
            FillRound(g, RectF(x + 28, 497, 62, 116), 16, Color(static_cast<BYTE>(20 + 110 * beat), 255, 214, 90));
            r.Inflate(-2.5f + 2.5f * beat, -7.0f + 7.0f * beat);
            tint.Set(Color(static_cast<BYTE>(120 + 135 * beat), 255, 255, 255));
        }
        DrawPicture(g, mpSmall.get(), r, tint);

        const std::string name = "Player " + std::to_string(player + 1);
        mFont.Draw(g, x + 112, 512, 27, rState.connected ? WHITE : Color(255, 130, 160, 180), name.c_str());
        FillCircle(g, x + 120, 566, 6, rState.connected ? Color(255, 110, 230, 120) : Color(255, 84, 108, 126));
        mFont.Draw(g, x + 134, 557, 18, rState.connected ? Color(255, 170, 240, 180) : Color(255, 130, 160, 180),
                   rState.connected ? "Connected" : "Not connected");
        if (rState.connected) {
            // Four bars, as on the HOME Menu
            const int bars = rState.battery >= 0x55 ? 4 : rState.battery >= 0x44 ? 3 : rState.battery >= 0x33 ? 2 : 1;
            const Gdiplus::Pen pen(WHITE, 2);
            g.DrawRectangle(&pen, RectF(x + 114, 586, 38, 15));
            const SolidBrush brush(bars == 1 ? Color(255, 240, 80, 70) : WHITE);
            g.FillRectangle(&brush, RectF(x + 154, 590, 3, 7));
            for (int i = 0; i < bars; i++) {
                g.FillRectangle(&brush, RectF(x + 117 + i * 8.5f, 589, 7, 9));
            }
            if (rState.buttons != 0) {
                mFont.Draw(g, x + 170, 585, 17, Color(255, 170, 226, 250), "Button!");
            }
        }
    }

    void DrawHand(Graphics& g, PointF place, Color color) const {
        // The tip of the finger is not in the corner of the picture
        DrawPicture(g, mpHand.get(), RectF(place.X - 13, place.Y - 1, 58, 58), Tint(Color(80, 0, 0, 0)));
        DrawPicture(g, mpHand.get(), RectF(place.X - 17, place.Y - 5, 58, 58), Tint(WHITE, color));
    }

    void DrawMoving(Graphics& g) const {
        const ULONGLONG now = GetTickCount64();
        const float beat = 0.5f + 0.5f * std::sin(now * 0.005f);

        // 1 and 2, and the red button
        const float scale = FRONT.Width / 96.0f;
        for (const float y : {236.5f, 263.0f}) {
            const float cx = FRONT.X + 46.5f * scale;
            const float cy = FRONT.Y + y * scale;
            FillCircle(g, cx, cy, 11, Color(static_cast<BYTE>(70 + 110 * beat), 60, 200, 240));
            DrawRing(g, cx, cy, 11 + 2 * beat, 3, Color(255, 0, 150, 210));
        }
        const float rx = BACK.X + BACK.Width / 2;
        DrawRing(g, rx, BACK.Y + 241, 12 + 5 * beat, 3.5f, Color(static_cast<BYTE>(255 - 120 * beat), 255, 40, 40));

        // The status
        Mood mood;
        const std::string status = GetStatus(&mood);
        const Color colors[] = {Color(255, 150, 200, 230), Color(255, 255, 214, 90), Color(255, 110, 230, 120),
                                Color(255, 255, 120, 100)};
        if (mood == MOOD_WAIT || mood == MOOD_WORK) {
            for (int i = 0; i < 8; i++) {
                const float angle = i * 0.7854f;
                const int age = static_cast<int>(8 + now / 100 % 8 - i) % 8;
                FillCircle(g, 84 + 11 * std::sin(angle), 453 - 11 * std::cos(angle), 3,
                           Color(static_cast<BYTE>(255 - age * 28), colors[mood].GetR(), colors[mood].GetG(),
                                 colors[mood].GetB()));
            }
        } else {
            FillCircle(g, 84, 453, 10, colors[mood]);
        }
        mFont.Draw(g, 114, 440, 25, mood == MOOD_WAIT ? WHITE : colors[mood], status.c_str());

        const int pairing = GetPairingPlayer(now);
        for (int i = 0; i < PLAYER_MAX; i++) {
            DrawRemote(g, i, i == pairing, now);
        }

        bool hover = mMouseInside && START_BUTTON.Contains(mMouse);
        for (const PortRemoteState& rState : mRemotes) {
            hover = hover || (rState.pointer && START_BUTTON.Contains(GetHand(rState)));
        }
        DrawStartButton(g, hover);

        for (int i = PLAYER_MAX - 1; i >= 0; i--) {
            if (mRemotes[i].pointer) {
                DrawHand(g, GetHand(mRemotes[i]), PLAYER_COLORS[i]);
            }
        }
        if (mMouseInside) {
            DrawHand(g, mMouse, Color(255, 40, 60, 80));
        }
    }

    void FreeSurface() {
        if (mSurface != nullptr) {
            DeleteObject(mSurface);
            mSurface = nullptr;
        }
    }

    void Paint(HDC dc) {
        RECT rect;
        GetClientRect(mWindow, &rect);
        const int width = rect.right;
        const int height = rect.bottom;
        if (width <= 0 || height <= 0) {
            return;
        }
        float scale, left, top;
        GetView(width, height, &scale, &left, &top);
        const auto prepare = [&](Graphics& g) {
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            g.TranslateTransform(left, top);
            g.ScaleTransform(scale, scale);
        };

        if (mSurface == nullptr || mWidth != width || mHeight != height) {
            FreeSurface();
            BITMAPINFO info = {};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
            mSurface = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &mpPixels, nullptr, 0);
            if (mSurface == nullptr) {
                return;
            }
            mWidth = width;
            mHeight = height;
            mStatic.resize(size_t(width) * height * 4);
            Bitmap picture(width, height, width * 4, PixelFormat32bppPARGB, mStatic.data());
            Graphics g(&picture);
            g.Clear(WHITE);
            prepare(g);
            DrawStatic(g);
        }

        GdiFlush();
        std::memcpy(mpPixels, mStatic.data(), mStatic.size());
        {
            Bitmap picture(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(mpPixels));
            Graphics g(&picture);
            prepare(g);
            DrawMoving(g);
        }
        const HDC memory = CreateCompatibleDC(dc);
        const HGDIOBJ old = SelectObject(memory, mSurface);
        BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteDC(memory);
    }

    HWND mWindow = nullptr;
    std::atomic<bool> mClosed = false;
    bool mStart = false;
    std::shared_ptr<Speaker> mpSpeaker = std::make_shared<Speaker>();
    ULONGLONG mMenuTime = 0; // Of the first sound, until it played
    ULONGLONG mSoundStepTime = 0;
    ULONGLONG mNextLoop = 0;
    ULONGLONG mNextWait = 0;
    int mLoopTime = LOOP_TIME;
    int mWaitTime = WAIT_TIME;
    ULONGLONG mLoopStart = 0;
    ULONGLONG mLoopTimeLast = 0;
    ULONGLONG mFoundTime = 0;
    ULONGLONG mPairTime = 0;
    std::array<ULONGLONG, PLAYER_MAX> mReadyTime = {};

    // From the thread that pairs
    std::atomic<PortPairStep> mStep = PortPairStep::Search;
    std::atomic<ULONGLONG> mStepTime = 0;

    std::array<PortRemoteState, PLAYER_MAX> mRemotes = {};
    std::array<ULONGLONG, PLAYER_MAX> mRumbleEnd = {};
    ULONGLONG mConnectTime = 0;
    ULONGLONG mLostTime = 0;
    int mConnectPlayer = 0;
    int mLostPlayer = 0;
    PointF mMouse;
    bool mMouseInside = false;

    Font mFont;
    int mWidth = 0;
    int mHeight = 0;
    std::vector<BYTE> mStatic;   // What never changes
    HBITMAP mSurface = nullptr;  // The whole picture
    void* mpPixels = nullptr;
    std::unique_ptr<Bitmap> mpBack;
    std::unique_ptr<Bitmap> mpButtons;
    std::unique_ptr<Bitmap> mpSmall;
    std::unique_ptr<Bitmap> mpButton;
    std::unique_ptr<Bitmap> mpHand;
};

} // namespace

extern "C" {

int PortAuroraRemoteWindow(int hidden, int barBelow) {
    Window window;
    return window.Run(hidden != 0, barBelow != 0);
}

} // extern "C"
