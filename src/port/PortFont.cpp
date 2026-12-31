#include <types.h>

#include <revolution/GX.h>
#include <revolution/OS.h>

#include <cstring>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#pragma comment(lib, "gdi32.lib")

// The font of the Wii's system. It belongs to the console and cannot be part of the
// port, so this draws the same characters with a font of Windows.
//
// The header and the texture have the format of the Wii: one texture of 512x512 in
// GX_TF_I4, with 4 bits per pixel in blocks of 8x8 pixels.
//
// The text is UTF-8, like the source. The Wii of a US console has no Japanese
// characters. Here, those that the debug texts of the game use come after the others.

namespace {

const u32 FIRST_CHAR = 0x20;
const u32 LAST_CHAR = 0xFF;
const u32 CHAR_NUM = LAST_CHAR - FIRST_CHAR + 1;

// Every Japanese character in the texts of the source
const wchar_t JAPANESE[] =
    L"、。いおかがきぎくけさしせただちてでなにねのはべまみめゃよらりるをんァア"
    L"ィイウェエォオカキギクグケゲコゴサシジスセタチッツテデトドナニヌバパビピ"
    L"フブプペホボポマミムメモャヤュラリルレロワンー人体倒側分判利制力功効動卓"
    L"取右合名向回壁定対射属岩左強弾得性成手打扱振撃数方明書最有本果森残水測点"
    L"無爆牛球用的砂終結絶続表裏試詳説読谷足距連野釣離面順飛！（）／１２３４："
    L"ＢＣＤＩＯＰＲＳＴＵＷ";
const u32 JAPANESE_NUM = sizeof(JAPANESE) / sizeof(JAPANESE[0]) - 1;

const u32 SHEET_SIZE = 512;
const u32 SHEET_BYTES = SHEET_SIZE * SHEET_SIZE / 2;
const u32 CELL_SIZE = 24;
const u32 COLUMNS = SHEET_SIZE / CELL_SIZE;

const u32 WIDTHS_OFFSET = sizeof(OSFontHeader);
const u32 SHEET_OFFSET = 0x120;

static_assert(WIDTHS_OFFSET + CHAR_NUM <= SHEET_OFFSET, "Header is too large");
// The size of the buffer in RomFont::GetRequireBufferSize
static_assert(SHEET_OFFSET + SHEET_BYTES == 0x20120, "Wrong size of the font");

static_assert(CHAR_NUM + JAPANESE_NUM <= COLUMNS * COLUMNS,
              "The characters do not fit into the texture");

OSFontHeader* spFont;
u8 sJapaneseWidths[JAPANESE_NUM];

// The table with the width of each letter, behind the header
u8* GetWidths(OSFontHeader* pFont) {
    return reinterpret_cast<u8*>(pFont) + WIDTHS_OFFSET;
}

// Sets a dot of a texture with 4 bits. The Wii stores blocks of 8 x 8 dots, and
// the left dot is in the high half of the byte
void SetPixel4(u8* pSheet, u32 x, u32 y, u8 value) {
    const u32 block = y / 8 * (SHEET_SIZE / 8) + x / 8;
    const u32 pixel = y % 8 * 8 + x % 8;
    pSheet[block * 32 + pixel / 2] |= pixel % 2 == 0 ? value << 4 : value;
}

// The place of a letter in the picture that Windows draws
RECT GetCell(u32 index) {
    RECT cell;
    cell.left = index % COLUMNS * CELL_SIZE;
    cell.top = index / COLUMNS * CELL_SIZE;
    cell.right = cell.left + CELL_SIZE;
    cell.bottom = cell.top + CELL_SIZE;
    return cell;
}

// Draws a character and gets its width
u8 DrawChar(HDC dc, u32 index, wchar_t ch) {
    const RECT cell = GetCell(index);
    ExtTextOutW(dc, cell.left, cell.top + 1, ETO_CLIPPED, &cell, &ch, 1, NULL);

    SIZE size;
    if (!GetTextExtentPoint32W(dc, &ch, 1, &size)) {
        return CELL_SIZE / 2;
    }
    return static_cast<u8>(size.cx < CELL_SIZE ? size.cx : CELL_SIZE);
}

// Draws all characters. If Windows cannot do it, the font stays blank.
void Draw(OSFontHeader* pFont) {
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = SHEET_SIZE;
    info.bmiHeader.biHeight = -static_cast<LONG>(SHEET_SIZE); // Top line first
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* pBits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap =
        CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pBits, NULL, 0);
    HFONT font = CreateFontW(CELL_SIZE - 2, 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                             FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Arial");
    HFONT japanese = CreateFontW(CELL_SIZE - 2, 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                                 FALSE, SHIFTJIS_CHARSET, OUT_TT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                 DEFAULT_PITCH | FF_DONTCARE, L"MS Gothic");

    if (dc != NULL && bitmap != NULL && font != NULL && japanese != NULL) {
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        HGDIOBJ oldFont = SelectObject(dc, font);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);

        TEXTMETRICW metrics;
        if (GetTextMetricsW(dc, &metrics)) {
            pFont->ascent = static_cast<u16>(metrics.tmAscent + 1);
            pFont->descent = static_cast<u16>(CELL_SIZE - pFont->ascent);
        }

        for (u32 i = 0; i < CHAR_NUM; i++) {
            const char ch = static_cast<char>(FIRST_CHAR + i);
            wchar_t wide = L' ';
            MultiByteToWideChar(1252, 0, &ch, 1, &wide, 1);
            GetWidths(pFont)[i] = DrawChar(dc, i, wide);
        }

        SelectObject(dc, japanese);
        for (u32 i = 0; i < JAPANESE_NUM; i++) {
            sJapaneseWidths[i] = DrawChar(dc, CHAR_NUM + i, JAPANESE[i]);
        }
        GdiFlush();

        u8* pSheet = reinterpret_cast<u8*>(pFont) + SHEET_OFFSET;
        const u32* pPixels = static_cast<const u32*>(pBits);
        for (u32 y = 0; y < SHEET_SIZE; y++) {
            for (u32 x = 0; x < SHEET_SIZE; x++) {
                SetPixel4(pSheet, x, y, pPixels[y * SHEET_SIZE + x] >> 12 & 0xF);
            }
        }

        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
    }

    if (font != NULL) {
        DeleteObject(font);
    }
    if (japanese != NULL) {
        DeleteObject(japanese);
    }
    if (bitmap != NULL) {
        DeleteObject(bitmap);
    }
    if (dc != NULL) {
        DeleteDC(dc);
    }
}

// Gets the number of a character and moves on to the next one
u32 ReadChar(const char** ppStr) {
    const u8* pStr = reinterpret_cast<const u8*>(*ppStr);
    u32 ch = pStr[0];
    u32 size = ch != 0 ? 1 : 0;
    if ((pStr[0] & 0xE0) == 0xC0 && (pStr[1] & 0xC0) == 0x80) {
        ch = (pStr[0] & 0x1F) << 6 | (pStr[1] & 0x3F);
        size = 2;
    } else if ((pStr[0] & 0xF0) == 0xE0 && (pStr[1] & 0xC0) == 0x80 &&
               (pStr[2] & 0xC0) == 0x80) {
        ch = (pStr[0] & 0xF) << 12 | (pStr[1] & 0x3F) << 6 | (pStr[2] & 0x3F);
        size = 3;
    }
    *ppStr += size;

    if (ch >= FIRST_CHAR && ch <= LAST_CHAR) {
        return ch - FIRST_CHAR;
    }
    for (u32 i = 0; i < JAPANESE_NUM; i++) {
        if (JAPANESE[i] == ch) {
            return CHAR_NUM + i;
        }
    }
    return spFont->invalidChar - FIRST_CHAR;
}

// The Japanese letters are not in the font of the SDK, so they have a table of
// their own
u32 GetWidth(u32 index) {
    return index < CHAR_NUM ? GetWidths(spFont)[index]
                            : sJapaneseWidths[index - CHAR_NUM];
}

} // namespace

extern "C" {

u16 OSGetFontEncode(void) {
    return OS_FONT_ENCODE_UTF8;
}

// Fills the header, and lets Windows draw the letters
BOOL OSInitFont(OSFontHeader* font) {
    std::memset(font, 0, SHEET_OFFSET + SHEET_BYTES);

    font->firstChar = FIRST_CHAR;
    font->lastChar = LAST_CHAR;
    font->invalidChar = '?';
    font->ascent = CELL_SIZE - 5;
    font->descent = 5;
    font->width = CELL_SIZE;
    font->leading = CELL_SIZE;
    font->cellWidth = CELL_SIZE;
    font->cellHeight = CELL_SIZE;
    font->sheetSize = SHEET_BYTES;
    font->sheetFormat = GX_TF_I4;
    font->sheetNumCol = COLUMNS;
    font->sheetNumRow = COLUMNS;
    font->sheetWidth = SHEET_SIZE;
    font->sheetHeight = SHEET_SIZE;
    font->widthTableOfs = WIDTHS_OFFSET;
    font->sheetImageOfs = SHEET_OFFSET;
    font->sheetFullSize = SHEET_BYTES;
    font->c0 = 0;
    font->c1 = 5;
    font->c2 = 10;
    font->c3 = 15;
    std::memset(GetWidths(font), CELL_SIZE / 2, CHAR_NUM);
    std::memset(sJapaneseWidths, CELL_SIZE, JAPANESE_NUM);

    Draw(font);
    spFont = font;
    return TRUE;
}

// Both give the text behind the letter
const char* OSGetFontTexture(const char* str, void** texOut, u32* xOut, u32* yOut,
                             u32* widthOut) {
    const u32 index = ReadChar(&str);

    *texOut = reinterpret_cast<u8*>(spFont) + SHEET_OFFSET;
    *xOut = index % COLUMNS * CELL_SIZE;
    *yOut = index / COLUMNS * CELL_SIZE;
    *widthOut = GetWidth(index);
    return str;
}

const char* OSGetFontWidth(const char* str, u32* widthOut) {
    *widthOut = GetWidth(ReadChar(&str));
    return str;
}

} // extern "C"
