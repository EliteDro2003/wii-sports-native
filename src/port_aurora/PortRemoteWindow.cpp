#define NOMINMAX // Before all headers: windows.h has macros named min and max

#include "PortPair.hpp"
#include "PortRemote.hpp"
#include "PortRemoteSound.hpp"
#include "PortWindow.hpp"

#include <port/PortAurora.h>

#include <dolphin/dvd.h>

#include <windows.h>
#include <windowsx.h>

#include <commctrl.h>
#include <dwmapi.h>
#include <objidl.h>

#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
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

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")

/**
 * The window that pairs Wii Remotes, before the game starts. After that it shows the
 * credits for 5 seconds, from the folder "credits", and then the notices until the player
 * presses A. Without the pairing it shows only the notices. The first page looks like the
 * menus of the game. All pictures, sounds and letters come from the player's disc, so
 * none of them are in this repository.
 *
 * All of it draws in the window of the game, see PortWindowOpen. The game takes it over when
 * this ends, so there is only one window from the start to the end.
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
const int LOOP_TIME = 1250; // While a remote pairs
const int WAIT_TIME = 4000; // While no remote is there
const int LOOP_LOUD_TIME = 5000; // After that, the loop has half the volume
const int WARM_UP_TIME = 500;    // Of the speakers, before the first sound

// In milliseconds. The clock of GetTickCount64 only moves every 16 ms, which makes a moving
// picture shake
ULONGLONG GetTime() {
    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return now.QuadPart / frequency.QuadPart * 1000 + now.QuadPart % frequency.QuadPart * 1000 / frequency.QuadPart;
}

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

// A whole file of the disc, or nothing if it is not there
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

// In the order that GDI+ has in memory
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

    // What white and what black of the picture become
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

// These two draw nothing if the disc did not have the picture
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

// A rectangle with round corners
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

// The dark blue fields behind the text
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
    // Reads a font of the game (BRFNT). Without it, the page has no text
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

    // The width of the first line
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

    // How wide a letter is. Without an entry it fills its cell
    Glyph GetGlyph(uint32_t glyph) const {
        const auto it = mWidths.find(glyph);
        return it != mWidths.end() ? it->second : Glyph{0, 0, static_cast<int>(mCellWidth)};
    }

    // A block CMAP: which picture belongs to which letter. Method 0 counts up, 1 has a table, and 2
    // has pairs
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

    // Only the first 256 letters, which are all that these pages use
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

    // Without sound, Play does nothing
    bool IsOpen() const {
        return mDevice != 0;
    }

    // A WAV file of the player, from the folder "sounds"
    void Play(const std::wstring& rPath, bool loop, float volume) {
        char path[MAX_PATH * 3];
        SDL_AudioSpec spec;
        Uint8* pData = nullptr;
        Uint32 size = 0;
        if (WideCharToMultiByte(CP_UTF8, 0, rPath.c_str(), -1, path, sizeof(path), nullptr, nullptr) == 0 ||
            !SDL_LoadWAV(path, &spec, &pData, &size)) {
            return;
        }
        Play(spec, pData, static_cast<int>(size), loop, volume);
        SDL_free(pData);
    }

    // A sound of the disc
    void Play(const PortRemoteSound& rSound, bool loop, float volume) {
        const SDL_AudioSpec spec = {SDL_AUDIO_F32, 1, PortRemoteSound::RATE};
        Play(spec, rSound.samples.data(), static_cast<int>(rSound.samples.size() * sizeof(float)), loop, volume);
    }

    // Ends the sound that was started with "loop"
    void StopLoop() {
        const auto it = std::find(mStreams.begin(), mStreams.end(), mpLoop);
        if (it != mStreams.end()) {
            SDL_DestroyAudioStream(*it);
            mStreams.erase(it);
        }
        mpLoop = nullptr;
    }

private:
    // Also forgets the sounds that have ended
    void Play(const SDL_AudioSpec& rSpec, const void* pData, int size, bool loop, float volume) {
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
        if (SDL_AudioStream* pStream = SDL_CreateAudioStream(&rSpec, nullptr)) {
            SDL_SetAudioStreamGain(pStream, volume);
            SDL_BindAudioStream(mDevice, pStream); // First, it sets the format to convert to
            if (!SDL_PutAudioStreamData(pStream, pData, size) || !SDL_FlushAudioStream(pStream)) {
                std::fprintf(stderr, "Pairing window: no sound, %s\n", SDL_GetError());
            }
            mStreams.push_back(pStream);
            if (loop) {
                mpLoop = pStream;
            }
        }
    }

    SDL_AudioDeviceID mDevice = 0;
    std::vector<SDL_AudioStream*> mStreams;
    SDL_AudioStream* mpLoop = nullptr; // Only valid if it is in the list
};

/******************************************************************************
 * For the pages after the pairing, in white on black
 ******************************************************************************/
const float EDGE = 40;
const Color BLACK{255, 0, 0, 0};
const Color GRAY{255, 165, 165, 165};

// The files have only plain letters
std::wstring Widen(const std::string& rText) {
    return std::wstring(rText.begin(), rText.end());
}

// The letters of the game are wide and hard to read when they are small, so this takes
// the ones of Windows
void DrawText(Graphics& g, const std::wstring& rText, float x, float y, float size, bool bold, Color color,
              bool centered = false) {
    const Gdiplus::FontFamily family(bold ? L"Segoe UI Semibold" : L"Segoe UI");
    const Gdiplus::Font font(family.IsAvailable() ? &family : Gdiplus::FontFamily::GenericSansSerif(), size,
                             Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic());
    format.SetAlignment(centered ? Gdiplus::StringAlignmentCenter : Gdiplus::StringAlignmentNear);
    format.SetFormatFlags(format.GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap);
    const SolidBrush brush(color);
    g.DrawString(rText.c_str(), -1, &font, PointF(x, y), &format, &brush);
}

// A thin line across the page
void DrawLine(Graphics& g, float y) {
    const SolidBrush brush(Color(255, 58, 58, 58));
    g.FillRectangle(&brush, RectF(EDGE, y, WIDTH - 2 * EDGE, 1));
}

/******************************************************************************
 * The credits: everybody who worked on the decompilation and on this port, on one page
 ******************************************************************************/
const int CREDITS_TIME = 5000; // With both fades
const int FADE_TIME = 800;
const int NOTICES_FADE_TIME = 250;
const int LEAVE_TIME = 500; // Until the pairing page is black
const int GAP_TIME = 1000; // Black between two pages
const int NOTICES_GAP_TIME = 500; // The same before the notices
const int MOUSE_TIME = 5000; // Until a mouse that does not move is gone

// Reads the folder "credits" and draws it. The names are in stages, from decompilation to port
class PortCredits {
public:
    // Each line is a "[stage]" or "name | what they did | note on the page". False if there
    // is nobody
    bool Load(const std::wstring& rFolder) {
        mStages.clear();
        std::ifstream file((rFolder + L"credits.txt").c_str());
        std::string line;
        bool found = false;
        while (std::getline(file, line)) {
            line = Trim(line);
            if (line.empty() || line[0] == '#' || line[0] == '-') {
                continue;
            }
            if (line[0] == '[') {
                mStages.push_back({line.substr(1, line.find(']') - 1), {}});
            } else if (!mStages.empty()) {
                const size_t first = line.find('|');
                const size_t second = first == std::string::npos ? first : line.find('|', first + 1);
                Person person;
                person.name = Trim(line.substr(0, first));
                person.note = second == std::string::npos ? "" : Trim(line.substr(second + 1));
                if (person.name[0] == '*') {
                    person.name.erase(0, 1); // A project, without a photo
                } else {
                    person.photo = LoadPhoto(rFolder + std::wstring(person.name.begin(), person.name.end()));
                }
                mStages.back().people.push_back(std::move(person));
                found = true;
            }
        }
        return found && mStages.size() == 5;
    }

    // White on black. One row for each stage, with its name on the left. All of them share a
    // grid of ten columns, and the last two stages share a row
    void Draw(Graphics& g) const {
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);

        DrawText(g, L"This recompilation was possible thanks to", WIDTH / 2, 12, 40, false, WHITE, true);

        // A longer list gets smaller, so that all of it stays on the page
        const float start = 82;
        const float height = GetHeight(mStages[0], 1, 1, POD_COLUMNS) + GetHeight(mStages[1], 0) +
                             GetHeight(mStages[2], 0) + GetHeight(mStages[3], 0, 2);
        const float scale = std::min(1.0f, (HEIGHT - 62 - start) / height);
        const Gdiplus::GraphicsState state = g.Save();
        g.TranslateTransform(WIDTH / 2 * (1 - scale), start * (1 - scale));
        g.ScaleTransform(scale, scale);
        float y = start;
        const float next = DrawStage(g, mStages[0], 1, y, 1, POD_COLUMNS);
        DrawPod(g, mStages[0].people, RectF(GRID + 8, (y + next - 212) / 2, 252, 212));
        y = DrawStage(g, mStages[1], 0, next);
        y = DrawStage(g, mStages[2], 0, y);
        DrawPeople(g, mStages[4], 0, y + PAD, 8, 1);
        DrawText(g, Widen(mStages[4].name), GRID + 6.9f * COLUMN, y + PAD + 11, 16, true, WHITE);
        y = DrawStage(g, mStages[3], 0, y, 2);
        DrawLine(g, y);
        g.Restore(state);
        y = start + height * scale;
        DrawText(g, L"And everyone who shared their work with the community. Thank you!", WIDTH / 2, y + 15, 21, false,
                 WHITE, true);
    }

    // The photos are not needed after the page
    void Free() {
        mStages.clear();
    }

private:
    static constexpr float GRID = 198;
    static constexpr int COLUMNS = 10;
    static constexpr float COLUMN = (WIDTH - EDGE + 6 - GRID) / COLUMNS;
    static constexpr float PAD = 14;
    static constexpr float PHOTO = 44;
    static constexpr float ROW = 86;
    static constexpr int POD_COLUMNS = 3;
    static constexpr int PHOTO_SIZE = 128;

    struct Person {
        std::string name;
        std::string note;
        std::unique_ptr<Bitmap> photo;
    };
    struct Stage {
        std::string name;
        std::vector<Person> people;
    };

    // Without spaces at the start and the end
    static std::string Trim(const std::string& rText) {
        const size_t first = rText.find_first_not_of(" \t\r");
        return first == std::string::npos ? "" : rText.substr(first, rText.find_last_not_of(" \t\r") - first + 1);
    }

    // Round, or a circle with a letter
    static void DrawPhoto(Graphics& g, const Person& rPerson, float x, float y, float size) {
        const float radius = size / 2;
        if (rPerson.photo != nullptr) {
            g.DrawImage(rPerson.photo.get(), RectF(x, y, size, size));
            DrawRing(g, x + radius, y + radius, radius, 1, Color(70, 255, 255, 255)); // Dark photos need an edge
        } else {
            // A project without a photo gets its first letter
            FillCircle(g, x + radius, y + radius, radius, WHITE);
            DrawText(g, Widen(rPerson.name.substr(0, 1)), x + radius, y + size * 0.13f, size * 0.55f, true, BLACK, true);
        }
    }

    // The first person of all, large
    static void DrawPod(Graphics& g, const std::vector<Person>& rPeople, RectF place) {
        if (rPeople.empty()) {
            return;
        }
        FillRound(g, place, 18, Color(255, 28, 28, 28));
        const float x = place.X + place.Width / 2;
        const float top = place.Y + 18;
        DrawPhoto(g, rPeople[0], x - 52, top, 104);
        DrawText(g, Widen(rPeople[0].name), x, top + 107, 32, true, WHITE, true);
        DrawText(g, Widen(rPeople[0].note), x, top + 149, 15, false, GRAY, true);
    }

    // Each person takes "span" columns. The ones on the left can be taken
    static void DrawPeople(Graphics& g, const Stage& rStage, size_t first, float y, int column, int span) {
        const int perRow = (COLUMNS - column) / span;
        for (size_t i = first; i < rStage.people.size(); i++) {
            const Person& rPerson = rStage.people[i];
            const int at = static_cast<int>(i - first);
            const float x = GRID + (column + (at % perRow + 0.5f) * span) * COLUMN;
            const float top = y + at / perRow * ROW;
            DrawPhoto(g, rPerson, x - PHOTO / 2, top, PHOTO);
            DrawText(g, Widen(rPerson.name), x, top + PHOTO + 4, 13.5f, false, WHITE, true);
            DrawText(g, Widen(rPerson.note), x, top + PHOTO + 21, 11.5f, false, GRAY, true);
        }
    }

    // How much room a stage takes, from the person "first" on
    static float GetHeight(const Stage& rStage, size_t first, int span = 1, int column = 0) {
        const int num = std::max(static_cast<int>(rStage.people.size()) - static_cast<int>(first), 1);
        const int perRow = (COLUMNS - column) / span;
        const bool hasNotes = std::any_of(rStage.people.begin(), rStage.people.end(),
                                          [](const Person& rPerson) { return !rPerson.note.empty(); });
        return 2 * PAD + (num - 1) / perRow * ROW + PHOTO + (hasNotes ? 36 : 22);
    }

    // Returns where the next one starts
    static float DrawStage(Graphics& g, const Stage& rStage, size_t first, float y, int span = 1,
                           int column = 0) {
        DrawLine(g, y);
        DrawText(g, Widen(rStage.name), EDGE, y + PAD + 11, 16, true, WHITE);
        DrawPeople(g, rStage, first, y + PAD, column, span);
        return y + GetHeight(rStage, first, span, column);
    }

    // A round copy, or nullptr
    static std::unique_ptr<Bitmap> LoadPhoto(const std::wstring& rPath) {
        for (const wchar_t* pKind : {L".png", L".jpg", L".gif"}) {
            Bitmap file((rPath + pKind).c_str());
            if (file.GetLastStatus() != Gdiplus::Ok || file.GetWidth() == 0) {
                continue;
            }
            Bitmap square(PHOTO_SIZE, PHOTO_SIZE, PixelFormat32bppPARGB);
            {
                Graphics g(&square);
                g.Clear(WHITE); // Behind photos with holes
                g.DrawImage(&file, 0, 0, PHOTO_SIZE, PHOTO_SIZE);
            }
            auto pRound = std::make_unique<Bitmap>(PHOTO_SIZE, PHOTO_SIZE, PixelFormat32bppPARGB);
            Graphics g(pRound.get());
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            const Gdiplus::TextureBrush brush(&square);
            g.FillEllipse(&brush, 0, 0, PHOTO_SIZE - 1, PHOTO_SIZE - 1);
            return pRound;
        }
        return nullptr;
    }

    std::vector<Stage> mStages;
};

/******************************************************************************
 * The notices: what the player has to know before the game starts. The reasons for each of
 * them are in docs/findings.md
 ******************************************************************************/
const wchar_t* const NOTICES[] = {
    L"This is an unofficial fan project. It is not made, sponsored or endorsed by Nintendo.",
    L"It comes without game files. Play only with a disc image made from a disc that you own.",
    L"This free software is provided \"as is\", without warranty of any kind.",
};
const int PULSE_TIME = 2400; // Slow, so that it does not flash

// White on black
void DrawNotices(Graphics& g) {
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    DrawText(g, L"Before you play", WIDTH / 2, 150, 44, false, WHITE, true);
    float y = 266;
    for (const wchar_t* pLine : NOTICES) {
        DrawText(g, pLine, WIDTH / 2, y, 23, false, Color(255, 222, 222, 222), true);
        y += 38;
    }
    DrawText(g, L"Not affiliated with Nintendo. Wii and Wii Sports are trademarks of Nintendo.", WIDTH / 2, 660, 16,
             false, Color(255, 150, 150, 150), true);
}

// "Press (A) to continue", with the button of the remote. The light is from 0 to 256
void DrawPrompt(Graphics& g, int light, int time) {
    const float wave = 0.5f + 0.5f * std::cos(time % PULSE_TIME * 6.2831853f / PULSE_TIME);
    const Color color(static_cast<BYTE>(std::min(light, 255) * (0.35f + 0.65f * wave)), 255, 255, 255);
    const float middle = 500;
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    DrawText(g, L"Press", 501, middle - 19, 28, true, color);
    DrawRing(g, 600, middle, 20, 2.5f, color);
    DrawText(g, L"A", 600, middle - 17, 25, true, color, true);
    DrawText(g, L"to continue", 635, middle - 19, 28, true, color);
}

/******************************************************************************
 * The window
 ******************************************************************************/
const RectF START_BUTTON(972, 640, 260, 66);

// Where 1, 2 and the red button are on the pictures
const RectF FRONT(104, 112, 84, 287);
const RectF BACK(700, 112, 84, 287);
// The details of the back have their own places, on a remote that is 599 high
const float DETAIL_SCALE = 0.434f;
const PointF DETAIL_START(680.0f, 89.7f);
const PointF RED_BUTTON(DETAIL_START.X + 178 * DETAIL_SCALE, DETAIL_START.Y + 584 * DETAIL_SCALE);

const Color PLAYER_COLORS[PLAYER_MAX] = {Color(255, 30, 110, 220), Color(255, 220, 50, 50), Color(255, 30, 160, 70),
                                         Color(255, 220, 150, 0)};

enum Page { PAGE_PAIRING, PAGE_CREDITS, PAGE_NOTICES };

// Sounds of the game, chosen by the owner on 2026-12-27
const char* const SOUND_ARCHIVE = "/Sound/RPSportsCommon/rp_Common_Sports.brsar";
const char* const SOUND_OPEN = "RP_COMMON_SE_WIN_OPEN_01";
const char* const SOUND_FOUND = "RP_COMMON_SE_MESS_OK_01_TVSP";
const char* const SOUND_PAIRING = "RP_COMMON_SE_CON_Change_01";
const char* const SOUND_BACK = "RP_COMMON_SE_KEY_BACK_01"; // A failed try, or a remote is gone
const char* const SOUND_CONNECTED = "RP_COMMON_SE_MESS_OK_02_TVSP";
const char* const SOUND_START = "RP_COMMON_SE_KEY_A_02";

// All pages before the game, in the window of the game. One picture has three parts: what never
// changes, what changes now and then (DrawStill), and what always moves (DrawMoving)
class Window {
public:
    // Shows the pages. Returns 0 if the player closed the window, and 1 to start the game, also if
    // there is no window
    int Run(bool hidden, bool barBelow, bool pair) {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
            return 1;
        }
        mpSpeaker->Open(hidden);
        LoadSounds();
        const ULONGLONG openTime = GetTime();
        if (pair) {
            Load();
        } else {
            mPage = PAGE_NOTICES;
        }

        // Windows sends its messages here first, until the game has the window
        SDL_Window* pWindow = PortWindowOpen();
        if (pWindow != nullptr) {
            mWindow = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(pWindow),
                                                               SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
            SetWindowSubclass(mWindow, OnMessage, 1, reinterpret_cast<DWORD_PTR>(this));
            SetWindowTextW(mWindow, GetTitle());
        }
        if (mWindow != nullptr) {
            std::thread pairing;
            if (pair) {
                PortAuroraOpenRemotes(barBelow);
                pairing = std::thread([this] {
                    PortPairRemotes([this] { return mClosed.load() || mPage != PAGE_PAIRING || mLeaveTime != 0; },
                                    [this](PortPairStep step, unsigned long) {
                                        mStep = step;
                                        mStepTime = GetTime();
                                    });
                });
            }
            if (!hidden) {
                SDL_ShowWindow(pWindow);
                SetForegroundWindow(mWindow);
            }
            LoadTimes();
            mMenuTime = openTime + WARM_UP_TIME;
            mNextWait = GetTime() + mWaitTime;
            // Only for the time while the player moves the window. Windows does not return then
            SetTimer(mWindow, 1, 15, nullptr);

            while (!mClosed) {
                MSG message;
                while (!mClosed && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
                if (mClosed) {
                    break;
                }
                Update();
                if (mClosed) {
                    break;
                }
                if (IsIconic(mWindow)) {
                    Sleep(30);
                    continue;
                }
                const HDC dc = GetDC(mWindow);
                Paint(dc);
                ReleaseDC(mWindow, dc);
                // One picture for each one of the screen, at even times
                if (hidden || FAILED(DwmFlush())) {
                    Sleep(15);
                }
            }
            mClosed = true;
            for (int i = 0; i < PLAYER_MAX; i++) {
                PortAuroraSetMotor(i, 0);
            }
            KillTimer(mWindow, 1);
            const bool keep = mStart && !hidden;
            if (keep) {
                PaintBlack();
            }
            if (pairing.joinable()) {
                // Up to 6 seconds, if it searches. Windows must not think that we hang
                const HANDLE thread = pairing.native_handle();
                while (MsgWaitForMultipleObjects(1, &thread, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
                    MSG message;
                    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                        DispatchMessageW(&message);
                    }
                }
                pairing.join();
            }
            if (!mStart) {
                PortRemoteEnd(); // Never during the search
            }
            RemoveWindowSubclass(mWindow, OnMessage, 1);
            if (keep) {
                SetWindowTextW(mWindow, L"Wii Sports Native");
                SDL_FlushEvents(SDL_EVENT_KEY_DOWN, SDL_EVENT_MOUSE_WHEEL); // Not for the game
            } else {
                PortWindowClose();
            }
        }
        if (mStart) {
            // The last sound goes on while the game loads
            std::thread([pSpeaker = std::move(mpSpeaker)] { Sleep(3000); }).detach();
        }
        mpSpeaker.reset();

        FreeSurface();
        mpBack.reset();
        mpButtons.reset();
        mpSmall.reset();
        mpButton.reset();
        mpHand.reset();
        mCredits.Free();
        mFont = Font();
        Gdiplus::GdiplusShutdown(token);
        return mWindow == nullptr || mStart;
    }

private:
    // The pictures and the letters of the pairing page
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

    // All sounds are made once, before the page opens
    void LoadSounds() {
        if (!mpSpeaker->IsOpen()) {
            return;
        }
        const Bytes archive = ReadDisc(SOUND_ARCHIVE);
        for (const char* pName : {SOUND_OPEN, SOUND_FOUND, SOUND_PAIRING, SOUND_BACK, SOUND_CONNECTED, SOUND_START}) {
            mSounds[pName] = PortRemoteSoundMake(archive, pName);
            if (mSounds[pName].samples.empty()) {
                std::fprintf(stderr, "Pairing window: the disc has no sound %s\n", pName);
            }
        }
    }

    // The folder of the program, with a "\" at its end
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

    // The player can change how often the sounds of the search repeat
    void LoadTimes() {
        const std::wstring path = GetFolder() + L"sounds\\sounds.ini";
        const auto read = [&](const wchar_t* pKey, int time) {
            return std::max<int>(GetPrivateProfileIntW(L"Repeat", pKey, time, path.c_str()), 500);
        };
        mLoopTime = read(L"Pairing", LOOP_TIME);
        mWaitTime = read(L"Waiting", WAIT_TIME);
    }

    // Plays the first of these files that is there, or else the sound of the disc
    void Play(std::initializer_list<const wchar_t*> names, const char* pSound = nullptr, bool loop = false,
              float volume = 1.0f) {
        if (!mpSpeaker->IsOpen()) {
            return;
        }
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
        if (pSound != nullptr) {
            mpSpeaker->Play(mSounds[pSound], loop, volume);
        }
    }

    // Windows can connect a remote before it says that the pairing is done
    bool IsPairedConnected() const {
        return mConnectTime > mPairTime;
    }

    // Files of the player next to the program take the place of the sounds of the disc
    void UpdateSound(bool connected, bool lost) {
        const ULONGLONG now = GetTime();
        const PortPairStep step = mStep;
        const bool newStep = mStepTime != mSoundStepTime;
        mSoundStepTime = mStepTime;
        if (newStep && step == PortPairStep::Found) {
            mPairTime = now;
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
                Play({L"All connected", L"calibration_all_ok", L"Approved", L"calibration_ok"}, SOUND_CONNECTED);
            } else {
                Play({L"Approved", L"calibration_ok"}, SOUND_CONNECTED);
            }
        } else if (lost) {
            Play({L"Back"}, SOUND_BACK);
        } else if (newStep && step == PortPairStep::Found && now - mFoundTime > 10000) { // Not for the second try
            Play({L"Found", L"calibration_check_in"}, SOUND_FOUND);
            mFoundTime = now;
            mNextLoop = now + mLoopTime;
        } else if (newStep && step == PortPairStep::Again && !IsPairedConnected()) {
            Play({L"Again"}, SOUND_BACK);
            mNextLoop = now + mLoopTime;
        } else if (step == PortPairStep::Found && !IsPairedConnected() && now >= mNextLoop) {
            // The second try soon after the first is still the same loop
            if (mLoopTimeLast == 0 || now - mLoopTimeLast > 10000 || mConnectTime > mLoopTimeLast) {
                mLoopStart = now;
            }
            mLoopTimeLast = now;
            Play({L"Choose 4", L"calibration_checking_loop"}, SOUND_PAIRING, true,
                 now - mLoopStart >= LOOP_LOUD_TIME ? 0.5f : 1.0f);
            mNextLoop = now + mLoopTime;
        } else if (waiting && now >= mNextWait) {
            Play({L"Waiting"});
            mNextWait = now + mWaitTime;
        }
    }

    // The window belongs to SDL. This sees its messages first
    static LRESULT CALLBACK OnMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR,
                                      DWORD_PTR data) {
        Window* pThis = reinterpret_cast<Window*>(data);
        if (pThis->mClosed && message != WM_PAINT && message != WM_CLOSE) {
            return DefSubclassProc(window, message, wParam, lParam);
        }

        switch (message) {
        case WM_ENTERSIZEMOVE:
        case WM_EXITSIZEMOVE:
            pThis->mMoving = message == WM_ENTERSIZEMOVE;
            break;
        case WM_TIMER:
            if (wParam != 1) {
                break; // Not ours
            }
            if (pThis->mMoving) {
                pThis->Update();
                InvalidateRect(window, nullptr, FALSE);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT paint;
            const HDC dc = BeginPaint(window, &paint);
            if (pThis->mClosed) {
                FillRect(dc, &paint.rcPaint, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
            } else {
                pThis->Paint(dc);
            }
            EndPaint(window, &paint);
            return 0;
        }
        case WM_PRINTCLIENT:
            pThis->Paint(reinterpret_cast<HDC>(wParam));
            return 0;
        case WM_MOUSEMOVE: {
            // Windows also sends this when the mouse is where it was
            if (lParam != pThis->mMousePlace || !pThis->mMouseInside) {
                pThis->mMousePlace = lParam;
                pThis->mMouseTime = GetTime();
                pThis->mMouseHidden = false;
                pThis->ShowMouse();
            }
            pThis->mMouse = pThis->ToPlace(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            pThis->mMouseInside = true;
            TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, window, 0};
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_MOUSELEAVE:
            pThis->mMouseInside = false;
            return 0;
        case WM_LBUTTONDOWN:
            pThis->Accept();
            return 0;
        case WM_LBUTTONUP:
            if (!pThis->IsPairing()) {
                return 0;
            }
            if (START_BUTTON.Contains(pThis->ToPlace(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)))) {
                pThis->Start();
            } else {
                pThis->Play({L"Select"});
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_RETURN) {
                pThis->Start();
            } else if (wParam == VK_SPACE && (lParam & 1 << 30) == 0) { // Not one that is held
                pThis->Accept();
            } else if (wParam == VK_ESCAPE) {
                pThis->Close(false);
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                pThis->ShowMouse();
                return TRUE;
            }
            break;
        case WM_CLOSE:
            pThis->Close(false);
            return 0;
        }
        return DefSubclassProc(window, message, wParam, lParam);
    }

    const wchar_t* GetTitle() const {
        return mPage == PAGE_PAIRING   ? L"Wii Sports Native - Controller pairing"
               : mPage == PAGE_CREDITS ? L"Wii Sports Native - Credits"
                                       : L"Wii Sports Native - Press A, Space or the left mouse button";
    }

    // False as soon as the page goes dark
    bool IsPairing() const {
        return mPage == PAGE_PAIRING && mLeaveTime == 0;
    }

    // Goes to another page. It starts with a black gap
    void ShowPage(Page page) {
        mPage = page;
        mPageStart = 0; // Until it is drawn
        mGap = page == PAGE_NOTICES ? NOTICES_GAP_TIME : GAP_TIME;
        mAcceptTime = 0;
        mMenuTime = page == PAGE_NOTICES ? GetTime() + mGap : 0; // The same sound as the first page
        SetWindowTextW(mWindow, GetTitle());
        FreeSurface();
    }

    // Shows the credits and the notices, and then the game starts. The search for new remotes
    // ends here
    void Start() {
        if (mClosed || !IsPairing()) {
            return;
        }
        Play({L"Load", L"calibration_all_ok"}, SOUND_START);
        mpSpeaker->StopLoop();
        mLeaveTime = GetTime();
        for (int i = 0; i < PLAYER_MAX; i++) {
            mRumbleEnd[i] = 0;
        }
    }

    // A on the notices. Not before one can read them
    void Accept() {
        if (mClosed || mPage != PAGE_NOTICES || mAcceptTime != 0 || GetPageTime() < FADE_TIME) {
            return;
        }
        Play({L"Load", L"calibration_all_ok"}, SOUND_START); // The same as "Start"
        mAcceptTime = GetTime();
    }

    // How long the page is on the screen. Below 0 in the black gap before it
    int GetPageTime() const {
        return (mPageStart == 0 ? 0 : static_cast<int>(GetTime() - mPageStart)) - mGap;
    }

    // Ends Run. With start, the window stays for the game
    void Close(bool start) {
        if (mClosed) {
            return;
        }
        mStart = start;
        mClosed = true;
        if (!start) {
            Play({L"Select"});
        }
        if (!start) {
            ShowWindow(mWindow, SW_HIDE);
        }
        PostMessageW(mWindow, WM_NULL, 0, 0);
    }

    // What the window shows until the first picture of the game
    void PaintBlack() {
        InvalidateRect(mWindow, nullptr, FALSE);
        UpdateWindow(mWindow);
    }

    // How large a dot of the page is in the window, and the borders on the left and at the top
    void GetView(int width, int height, float* pScale, float* pLeft, float* pTop) const {
        *pScale = std::min(width / WIDTH, height / HEIGHT);
        *pLeft = (width - WIDTH * *pScale) / 2;
        *pTop = (height - HEIGHT * *pScale) / 2;
    }

    // From the window to the page
    PointF ToPlace(int x, int y) const {
        RECT rect;
        GetClientRect(mWindow, &rect);
        float scale, left, top;
        GetView(std::max(rect.right, 1L), std::max(rect.bottom, 1L), &scale, &left, &top);
        return PointF((x - left) / scale, (y - top) / scale);
    }

    // The first page has the hand of the game
    void ShowMouse() const {
        const bool arrow = !mMouseHidden && (mPage == PAGE_NOTICES || mpHand == nullptr);
        SetCursor(arrow ? LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)) : nullptr);
    }

    // Everything that happens by itself: sounds, remotes, and the time of the pages. Once per
    // picture
    void Update() {
        if (mMouseInside && !mMouseHidden && GetTime() - mMouseTime >= MOUSE_TIME) {
            mMouseHidden = true;
            ShowMouse();
        }
        if (mMenuTime != 0 && GetTime() >= mMenuTime) {
            mMenuTime = 0;
            Play({L"Menu", L"remotes", L"strap_push_ab"}, SOUND_OPEN);
        }
        if (mPage == PAGE_PAIRING && mLeaveTime != 0 && GetTime() - mLeaveTime >= LEAVE_TIME) {
            ShowPage(mCredits.Load(GetFolder() + L"credits\\") ? PAGE_CREDITS : PAGE_NOTICES);
        }
        if (mPage == PAGE_CREDITS && GetPageTime() >= CREDITS_TIME) {
            ShowPage(PAGE_NOTICES);
        }
        if (mAcceptTime != 0 && GetTime() - mAcceptTime >= FADE_TIME / 2) {
            Close(true);
            return;
        }
        PortRemoteAssign();
        const ULONGLONG now = GetTime();
        bool connected = false;
        bool lost = false;
        // Aurora is not there to ask 200 times per second
        mAsked = std::max(mAsked, now > 50 ? now - 50 : 0);
        const int asks = std::max(static_cast<int>((now - mAsked) / 5), 1);
        mAsked += asks * 5;
        for (int i = 0; i < PLAYER_MAX; i++) {
            const PortRemoteState old = mRemotes[i];
            for (int j = 0; j < asks; j++) {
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
            if (!IsPairing()) {
                if ((pressed & BUTTON_A) != 0 && old.connected) {
                    Accept();
                }
                continue;
            }
            if ((pressed & BUTTON_A) != 0 && rNew.pointer && START_BUTTON.Contains(GetHand(rNew))) {
                Start();
                return;
            }
            if (pressed != 0 && old.connected && now >= mReadyTime[i]) {
                Play({L"Select"});
            }
        }
        if (IsPairing()) {
            UpdateSound(connected, lost);
        }
        if (mPage == PAGE_PAIRING) {
            UpdatePulse(now);
        }
    }

    // Only the remote that pairs now pulses. The pulse starts and ends at the size at rest
    void UpdatePulse(ULONGLONG now) {
        const float change = std::min<ULONGLONG>(now - mPulseTime, 100) / 350.0f;
        mPulseTime = now;
        const int pairing = GetPairingPlayer(now);
        for (int i = 0; i < PLAYER_MAX; i++) {
            if (i == pairing && mPulses[i].strength == 0) {
                mPulses[i].start = now;
            }
            mPulses[i].strength = std::clamp(mPulses[i].strength + (i == pairing ? change : -change), 0.0f, 1.0f);
        }
    }

    // From 0 to 1, about once per second
    float GetPulse(int player, ULONGLONG now) const {
        const Pulse& rPulse = mPulses[player];
        return rPulse.strength * (0.5f - 0.5f * std::cos((now - rPulse.start) % 1100 * 6.2831853f / 1100));
    }

    // Where a remote points, on the page
    static PointF GetHand(const PortRemoteState& rState) {
        return PointF((rState.x + 1) * WIDTH / 2, (rState.y + 1) * HEIGHT / 2);
    }

    // How many remotes are connected
    int GetNum() const {
        return static_cast<int>(std::count_if(mRemotes.begin(), mRemotes.end(),
                                              [](const PortRemoteState& rState) { return rState.connected; }));
    }

    // The place that the remote gets that is pairing now, or -1
    int GetPairingPlayer(ULONGLONG now) const {
        const PortPairStep step = mStep;
        const ULONGLONG age = now - mStepTime;
        const bool pairing = step == PortPairStep::Found ||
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
        const ULONGLONG now = GetTime();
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
        if (mPage == PAGE_CREDITS) {
            mCredits.Draw(g);
            return;
        }
        if (mPage == PAGE_NOTICES) {
            DrawNotices(g);
            return;
        }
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
        for (const RectF& rPlace : {FRONT, BACK}) {
            for (int i = 0; i < 5; i++) { // A soft shadow
                RectF shadow(rPlace.X + 9, rPlace.Y + 21, 64, 260);
                shadow.Inflate(5.0f - i * 2, 5.0f - i * 2);
                FillRound(g, shadow, 13.0f - i, Color(22, 0, 12, 28));
            }
        }
        DrawPicture(g, mpBack.get(), FRONT, WHITE);
        DrawPicture(g, mpButtons.get(), FRONT, WHITE);
        DrawPicture(g, mpBack.get(), BACK, WHITE);
        DrawBackDetails(g);

        const Color soft(255, 196, 224, 240);
        mFont.Draw(g, 252, 142, 30, WHITE, "Hold 1 and 2");
        DrawTag(g, 252, 189, Color(255, 28, 150, 190), "One time");
        mFont.Draw(g, 252, 247, 22, soft, "Hold both buttons until the\nstatus says connected.\n\nThe remote forgets this PC\nwhen it turns off.");
        mFont.Draw(g, 848, 142, 30, WHITE, "Press the red button");
        DrawTag(g, 848, 189, Color(255, 206, 44, 44), "Permanent");
        mFont.Draw(g, 848, 247, 22, soft, "It is under the battery cover\non the back.\n\nAny button connects it later.\nIt forgets your Wii.");

        DrawPanel(g, RectF(48, 426, 1184, 54));
        DrawPanel(g, RectF(48, 492, 1184, 126));
        mFont.Draw(g, 48, 660, 24, Color(255, 110, 110, 110), "Enter: start the game    Esc: close", true);
    }

    // White text on a round field
    void DrawTag(Graphics& g, float x, float y, Color color, const char* pText) const {
        FillRound(g, RectF(x, y, mFont.GetWidth(pText, 22) + 36, 36), 18, color);
        mFont.Draw(g, x + 18, y + 6, 22, WHITE, pText);
    }

    // A field with a color that changes from top to bottom
    static void FillShade(Graphics& g, RectF r, float radius, Color top, Color bottom) {
        GraphicsPath path;
        AddRound(path, r, radius);
        const Gdiplus::LinearGradientBrush brush(RectF(r.X, r.Y - 1, r.Width, r.Height + 2), top, bottom,
                                                 Gdiplus::LinearGradientModeVertical);
        g.FillPath(&brush, &path);
    }

    // For the picture of the battery cover, with the red button
    static void DrawScrew(Graphics& g, float x, float y) {
        FillCircle(g, x, y, 10, Color(255, 150, 156, 164));
        FillCircle(g, x, y, 7.5f, Color(255, 214, 218, 222));
        const Gdiplus::Pen pen(Color(255, 104, 110, 118), 2.5f);
        g.DrawLine(&pen, x - 4.5f, y, x + 4.5f, y);
        g.DrawLine(&pen, x, y - 4.5f, x, y + 4.5f);
    }

    // The spring that holds a battery
    static void DrawSpring(Graphics& g, RectF r) {
        PointF points[6];
        for (int i = 0; i < 6; i++) {
            points[i] = PointF(r.X + r.Width * i / 5, i % 2 == 0 ? r.Y : r.GetBottom());
        }
        Gdiplus::Pen dark(Color(255, 112, 118, 126), 6);
        Gdiplus::Pen light(Color(255, 222, 226, 230), 2.5f);
        dark.SetLineJoin(Gdiplus::LineJoinRound);
        light.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawLines(&dark, points, 6);
        g.DrawLines(&light, points, 6);
    }

    // The B button, and the back without its cover and batteries, on the plain back of a remote
    static void DrawBackDetails(Graphics& g) {
        const Gdiplus::GraphicsState state = g.Save();
        g.TranslateTransform(DETAIL_START.X, DETAIL_START.Y);
        g.ScaleTransform(DETAIL_SCALE, DETAIL_SCALE);
        const Color edge(255, 158, 165, 174);

        // The B button
        FillRound(g, RectF(110, 176, 61, 84), 11, Color(255, 176, 182, 190));
        FillShade(g, RectF(113, 179, 55, 78), 9, Color(255, 226, 230, 234), WHITE);
        FillShade(g, RectF(116, 228, 49, 26), 8, WHITE, Color(255, 214, 219, 224));

        // Inside
        FillRound(g, RectF(74, 303, 133, 366), 13, edge);
        FillShade(g, RectF(77, 306, 127, 360), 11, Color(255, 246, 248, 249), Color(255, 226, 230, 233));

        // The place of the batteries
        FillRound(g, RectF(83, 316, 115, 234), 7, Color(255, 140, 148, 158));
        FillShade(g, RectF(86, 321, 109, 226), 5, Color(255, 188, 195, 203), Color(255, 224, 229, 233));
        const SolidBrush metal(Color(255, 128, 135, 144));
        const SolidBrush shine(Color(255, 226, 230, 234));
        g.FillRectangle(&metal, RectF(88, 322, 46, 14));
        g.FillRectangle(&shine, RectF(91, 325, 40, 4));
        DrawSpring(g, RectF(161, 325, 29, 15));
        FillRound(g, RectF(127, 341, 27, 26), 3, Color(255, 44, 104, 84)); // The circuit board
        FillRound(g, RectF(135, 337, 11, 17), 2, Color(255, 196, 203, 210));
        FillRound(g, RectF(131, 378, 19, 44), 5, edge);
        FillShade(g, RectF(133, 378, 15, 41), 4, WHITE, Color(255, 232, 236, 239));
        DrawScrew(g, 99, 407);
        DrawScrew(g, 182, 407);
        for (const float x : {99.0f, 182.0f}) {
            FillCircle(g, x, 434, 5, Color(255, 92, 98, 106));
        }
        DrawSpring(g, RectF(92, 526, 32, 15));
        g.FillRectangle(&metal, RectF(147, 531, 46, 14));
        g.FillRectangle(&shine, RectF(150, 534, 40, 4));

        // Below them: the red button and the plug
        FillCircle(g, 178, 584, 17, Color(255, 128, 134, 142));
        FillCircle(g, 178, 584, 14, Color(255, 120, 14, 18));
        FillCircle(g, 178, 583, 12, Color(255, 226, 30, 34));
        FillCircle(g, 174, 578, 4, Color(150, 255, 190, 190));
        FillRound(g, RectF(110, 630, 61, 24), 4, Color(255, 112, 118, 126));
        FillRound(g, RectF(118, 636, 45, 10), 2, Color(255, 214, 219, 224));
        DrawScrew(g, 93, 643);
        DrawScrew(g, 188, 643);
        g.Restore(state);
    }

    // The button from the game. It is larger and brighter under a hand or the mouse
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

    // Whether the small picture of this remote moves. DrawMoving draws it then, not DrawStill
    bool IsMoving(int player, ULONGLONG now) const {
        return now < mRumbleEnd[player] || mPulses[player].strength > 0;
    }

    // The small remote in the field of a player
    void DrawRemotePicture(Graphics& g, int player, ULONGLONG now) const {
        // It shakes with the real one
        const float shake = now < mRumbleEnd[player] ? 3 * std::sin(now % 1000000 * 0.09f) : 0.0f;
        RectF r(48 + player * 296.0f + 40 + shake, 500, 38, 109);
        if (mRemotes[player].connected) {
            DrawPicture(g, mpSmall.get(), r, WHITE);
            return;
        }
        // The one that pairs grows and lights up
        const float pulse = GetPulse(player, now);
        const auto mix = [&](int from) { return static_cast<BYTE>(from + (255 - from) * pulse); };
        r.Inflate(1.6f * pulse, 4.5f * pulse);
        DrawPicture(g, mpSmall.get(), r, Color(mix(165), mix(172), mix(186), mix(198)));
    }

    // Without its picture, if that moves
    void DrawRemote(Graphics& g, int player, ULONGLONG now) const {
        const PortRemoteState& rState = mRemotes[player];
        const float x = 48 + player * 296.0f;
        if (player > 0) {
            const Gdiplus::Pen pen(Color(120, 120, 160, 190), 2);
            g.DrawLine(&pen, x, 508.0f, x, 602.0f);
        }

        if (rState.connected) {
            FillRound(g, RectF(x + 28, 497, 62, 116), 16, Color(70, 150, 240, 255));
        }
        if (!IsMoving(player, now)) {
            DrawRemotePicture(g, player, now);
        }

        const std::string name = "Player " + std::to_string(player + 1);
        mFont.Draw(g, x + 112, 512, 27, rState.connected ? WHITE : Color(255, 186, 210, 226), name.c_str());
        FillCircle(g, x + 120, 566, 6, rState.connected ? Color(255, 110, 230, 120) : Color(255, 120, 148, 168));
        mFont.Draw(g, x + 134, 557, 18, rState.connected ? Color(255, 170, 240, 180) : Color(255, 168, 196, 214),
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

    // The hand of the game in the color of the player, with a shadow
    void DrawHand(Graphics& g, PointF place, Color color) const {
        // The tip of the finger is not in the corner of the picture
        DrawPicture(g, mpHand.get(), RectF(place.X - 13, place.Y - 1, 58, 58), Tint(Color(80, 0, 0, 0)));
        DrawPicture(g, mpHand.get(), RectF(place.X - 17, place.Y - 5, 58, 58), Tint(WHITE, color));
    }

    // Whether the mouse or a remote is on the button
    bool IsStartHover() const {
        return (mMouseInside && START_BUTTON.Contains(mMouse)) ||
               std::any_of(mRemotes.begin(), mRemotes.end(), [](const PortRemoteState& rState) {
                   return rState.pointer && START_BUTTON.Contains(GetHand(rState));
               });
    }

    // The colors for waiting, working, good and bad
    static Color GetMoodColor(Mood mood) {
        const Color colors[] = {Color(255, 150, 200, 230), Color(255, 255, 214, 90), Color(255, 110, 230, 120),
                                Color(255, 255, 120, 100)};
        return colors[mood];
    }

    // Everything that DrawStill shows. It is drawn again when this changes
    std::string GetStillState(ULONGLONG now) const {
        Mood mood;
        std::string state = GetStatus(&mood);
        state += static_cast<char>(mood);
        state += static_cast<char>(IsStartHover());
        for (int i = 0; i < PLAYER_MAX; i++) {
            const PortRemoteState& rState = mRemotes[i];
            state += static_cast<char>(rState.connected | (rState.buttons != 0) << 1 | IsMoving(i, now) << 2);
            state += static_cast<char>(rState.battery);
        }
        return state;
    }

    // What changes only now and then. The letters take too long for every picture
    void DrawStill(Graphics& g, ULONGLONG now) const {
        Mood mood;
        const std::string status = GetStatus(&mood);
        if (!IsBusy(mood)) {
            FillCircle(g, 84, 453, 10, GetMoodColor(mood));
        }
        mFont.Draw(g, 114, 440, 25, mood == MOOD_WAIT ? WHITE : GetMoodColor(mood), status.c_str());
        for (int i = 0; i < PLAYER_MAX; i++) {
            DrawRemote(g, i, now);
        }
        DrawStartButton(g, IsStartHover());
    }

    // Whether the status has a moving picture in place of a dot
    static bool IsBusy(Mood mood) {
        return mood == MOOD_WAIT || mood == MOOD_WORK;
    }

    // Everything that is new in each picture
    void DrawMoving(Graphics& g, ULONGLONG now) const {
        // 1 and 2, and the red button. They pulse with the remote that pairs
        float pulse = 0;
        for (int i = 0; i < PLAYER_MAX; i++) {
            pulse = std::max(pulse, GetPulse(i, now));
        }
        const float scale = FRONT.Width / 96.0f;
        for (const float y : {236.5f, 263.0f}) {
            const float cx = FRONT.X + 46.5f * scale;
            const float cy = FRONT.Y + y * scale;
            FillCircle(g, cx, cy, 8.5f, Color(static_cast<BYTE>(40 + 60 * pulse), 60, 200, 240));
            DrawRing(g, cx, cy, 8.8f + 1.4f * pulse, 2.5f, Color(255, 0, 150, 210)); // They do not touch
        }
        DrawRing(g, RED_BUTTON.X, RED_BUTTON.Y, 12 + 5 * pulse, 3.5f,
                 Color(static_cast<BYTE>(255 - 120 * pulse), 255, 40, 40));

        // The dots before the status go around while it works
        Mood mood;
        GetStatus(&mood);
        if (IsBusy(mood)) {
            const Color color = GetMoodColor(mood);
            const float turn = now % 800 / 100.0f;
            for (int i = 0; i < 8; i++) {
                const float angle = i * 0.7854f;
                const float age = std::fmod(8 + turn - i, 8.0f);
                // The next dot lights up softly
                const float light = age > 7 ? (age - 7) * 255 : 255 - age * 32;
                FillCircle(g, 84 + 11 * std::sin(angle), 453 - 11 * std::cos(angle), 3,
                           Color(static_cast<BYTE>(std::clamp(light, 30.0f, 255.0f)), color.GetR(), color.GetG(),
                                 color.GetB()));
            }
        }

        for (int i = 0; i < PLAYER_MAX; i++) {
            if (IsMoving(i, now)) {
                DrawRemotePicture(g, i, now);
            }
        }
        for (int i = PLAYER_MAX - 1; i >= 0; i--) {
            if (mRemotes[i].pointer) {
                DrawHand(g, GetHand(mRemotes[i]), PLAYER_COLORS[i]);
            }
        }
        if (mMouseInside && !mMouseHidden) {
            DrawHand(g, mMouse, Color(255, 40, 60, 80));
        }
    }

    // How much of the page is there: 0 is nothing, 256 is all of it
    int GetLight() const {
        if (IsPairing()) {
            return 256;
        }
        const int time = GetPageTime();
        float part = static_cast<float>(time) / (mPage == PAGE_NOTICES ? NOTICES_FADE_TIME : FADE_TIME);
        if (mPage == PAGE_PAIRING) {
            part = 1 - static_cast<float>(GetTime() - mLeaveTime) / (LEAVE_TIME - 50);
        } else if (mPage == PAGE_CREDITS) {
            part = std::min(part, static_cast<float>(CREDITS_TIME - 50 - time) / FADE_TIME);
        } else if (mAcceptTime != 0) {
            part = 1 - static_cast<float>(GetTime() - mAcceptTime) / (FADE_TIME / 2 - 50);
        }
        part = std::clamp(part, 0.0f, 1.0f);
        return static_cast<int>(256 * part * part * (3 - 2 * part)); // Starts and ends softly
    }

    // The memory with the parts that do not move. The next picture makes it again
    void FreeSurface() {
        if (mSurface != nullptr) {
            DeleteObject(mSurface);
            mSurface = nullptr;
        }
    }

    // Draws one picture, first into memory so that it does not flicker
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
            g.Clear(mPage == PAGE_PAIRING ? WHITE : BLACK);
            prepare(g);
            DrawStatic(g);
            mStillState.clear();
        }

        GdiFlush();
        const ULONGLONG now = GetTime();
        const int light = GetLight();
        const bool pairing = mPage == PAGE_PAIRING;
        if (pairing) {
            std::string state = GetStillState(now);
            if (state != mStillState) {
                mStill = mStatic;
                Bitmap picture(width, height, width * 4, PixelFormat32bppPARGB, mStill.data());
                Graphics g(&picture);
                prepare(g);
                DrawStill(g, now);
                mStillState = std::move(state);
            }
        }
        const BYTE* pPage = pairing ? mStill.data() : mStatic.data();
        // Between black and the page
        const auto darken = [&](const BYTE* pFrom) {
            BYTE* pTo = static_cast<BYTE*>(mpPixels);
            for (size_t i = 0; i < mStatic.size(); i++) {
                pTo[i] = static_cast<BYTE>(pFrom[i] * light / 256);
            }
        };
        if (light == 256 || pairing) {
            std::memcpy(mpPixels, pPage, mStatic.size());
        } else {
            darken(pPage);
        }
        if (mPage != PAGE_CREDITS) {
            Bitmap picture(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(mpPixels));
            Graphics g(&picture);
            prepare(g);
            if (mPage == PAGE_NOTICES) {
                DrawPrompt(g, light, std::max(GetPageTime(), 0));
            } else {
                DrawMoving(g, now);
            }
        }
        if (pairing && light != 256) {
            darken(static_cast<const BYTE*>(mpPixels));
        }
        const HDC memory = CreateCompatibleDC(dc);
        const HGDIOBJ old = SelectObject(memory, mSurface);
        BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
        SelectObject(memory, old);
        DeleteDC(memory);
        if (mPageStart == 0) {
            mPageStart = GetTime(); // Without the time to draw it
        }
    }

    HWND mWindow = nullptr;
    std::atomic<bool> mClosed = false;
    bool mStart = false;
    PortCredits mCredits;
    std::atomic<Page> mPage = PAGE_PAIRING;
    ULONGLONG mPageStart = 0;  // When the page was on the screen first, or 0
    ULONGLONG mAcceptTime = 0; // When the player pressed A on the notices, or 0
    std::atomic<ULONGLONG> mLeaveTime = 0; // When the player pressed "Start game", or 0
    int mGap = 0;                          // Black before the page
    bool mMoving = false;                  // The player moves the window
    ULONGLONG mAsked = 0;
    std::map<std::string, PortRemoteSound> mSounds;

    struct Pulse {
        ULONGLONG start = 0;
        float strength = 0; // From 0 to 1
    };
    std::array<Pulse, PLAYER_MAX> mPulses;
    ULONGLONG mPulseTime = 0;
    std::shared_ptr<Speaker> mpSpeaker = std::make_shared<Speaker>();
    ULONGLONG mMenuTime = 0; // Of the sound of a new page, until it played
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
    bool mMouseHidden = false;
    LPARAM mMousePlace = 0;
    ULONGLONG mMouseTime = 0; // When it moved

    Font mFont;
    int mWidth = 0;
    int mHeight = 0;
    std::vector<BYTE> mStatic;   // What never changes
    std::vector<BYTE> mStill;    // The same with what changes now and then
    std::string mStillState;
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

int PortAuroraRemoteWindow(int hidden, int barBelow, int pair) {
    Window window;
    return window.Run(hidden != 0, barBelow != 0, pair != 0);
}

} // extern "C"
