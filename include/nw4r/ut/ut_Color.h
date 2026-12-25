#ifndef NW4R_UT_COLOR_H
#define NW4R_UT_COLOR_H
#include <nw4r/types_nw4r.h>

#include <revolution/GX.h>

namespace nw4r {
namespace ut {

struct Color : public GXColor {
public:
    Color() {
        *this = WHITE;
    }
    Color(u32 color) {
        *this = color;
    }
    Color(int red, int green, int blue, int alpha) {
        Set(red, green, blue, alpha);
    }
    Color(const GXColor& rColor) {
        *this = rColor;
    }

    ~Color() {}

    void Set(int red, int green, int blue, int alpha) {
        r = red;
        g = green;
        b = blue;
        a = alpha;
    }

    Color& operator=(u32 color) {
        r = color >> 24;
        g = color >> 16;
        b = color >> 8;
        a = color;
        return *this;
    }
    Color& operator=(const GXColor& rColor) {
        r = rColor.r;
        g = rColor.g;
        b = rColor.b;
        a = rColor.a;
        return *this;
    }

    Color operator|(u32 color) const {
        return Color(ToU32() | color);
    }
    Color operator&(u32 color) const {
        return Color(ToU32() & color);
    }

    // The number is 0xRRGGBBAA. The bytes in memory are in the same order on the
    // Wii, but not on a PC
    u32 ToU32() const {
        return static_cast<u32>(r) << 24 | g << 16 | b << 8 | a;
    }

    operator u32() const {
        return ToU32();
    }

    // clang-format off
    static const u32 RED   = 0xFF0000FF;
    static const u32 GREEN = 0x00FF00FF;
    static const u32 BLUE  = 0x0000FFFF;

    static const u32 CYAN    = 0x00FFFFFF;
    static const u32 MAGENTA = 0xFF00FFFF;
    static const u32 YELLOW  = 0xFFFF00FF;

    static const u32 BLACK = 0x000000FF;
    static const u32 GRAY  = 0x808080FF;
    static const u32 WHITE = 0xFFFFFFFF;

    static const u32 ELEMENT_MIN = 0x00000000;
    static const u32 ELEMENT_MAX = 0xFFFFFFFF;
    // clang-format on
};

} // namespace ut
} // namespace nw4r

#endif
