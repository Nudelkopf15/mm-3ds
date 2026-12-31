// Small replacement for Utility/String/Encoding.cpp. Only covers the encodings of western MM7 releases,
// everything else is treated as latin-1.
#include "Utility/String/Encoding.h"
#include <cstdint>
static constexpr char32_t BAD = 0xFFFD;
static const uint16_t cp1252[32] = {
    0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
    0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};
static void put(std::string &o, char32_t c) {
    if (c < 0x80) { o += char(c); }
    else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
    else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
}
static std::u32string fromUtf8(std::string_view s, bool surrogates = false) {
    std::u32string r;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = s[i++];
        if (c < 0x80) { r += c; continue; }
        int n = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
        if (!n) { r += BAD; continue; }
        char32_t v = c & (0x3F >> n); int k = 0;
        while (k < n && i < s.size() && (uint8_t(s[i]) & 0xC0) == 0x80) { v = v << 6 | (s[i++] & 63); k++; }
        static const char32_t mins[4] = {0, 0x80, 0x800, 0x10000};
        bool ok = k == n && v >= mins[n] && v <= 0x10FFFF && (surrogates || v < 0xD800 || v > 0xDFFF);
        r += ok ? v : BAD;
    }
    return r;
}
static std::string toUtf8(std::u32string_view s) { std::string r; for (char32_t c : s) put(r, c); return r; }
static std::u32string from16(std::u16string_view s, bool keep) {
    std::u32string r;
    for (size_t i = 0; i < s.size(); i++) {
        char32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        else if (c >= 0xD800 && c < 0xE000 && !keep) c = BAD;
        r += c;
    }
    return r;
}
static std::u16string to16(std::u32string_view s) {
    std::u16string r;
    for (char32_t c : s) { if (c >= 0x10000) { c -= 0x10000; r += char16_t(0xD800 + (c >> 10)); r += char16_t(0xDC00 + (c & 1023)); } else { r += char16_t(c); } }
    return r;
}
static char32_t decodeByte(uint8_t c, TextEncoding e) {
    if (c < 0x80) return c;
    if (e == ENCODING_ASCII || e == ENCODING_UTF8 || e == ENCODING_BYTES) return BAD;
    if (e == ENCODING_WINDOWS_1252 && c < 0xA0) return cp1252[c - 0x80];
    return c;
}
std::string txt::utf16ToUtf8(std::u16string_view s) { return toUtf8(from16(s, false)); }
std::u16string txt::utf8ToUtf16(std::string_view s) { return to16(fromUtf8(s)); }
std::string txt::wtf16ToWtf8(std::u16string_view s) { return toUtf8(from16(s, true)); }
std::u16string txt::wtf8ToWtf16(std::string_view s) { return to16(fromUtf8(s, true)); }
std::u32string txt::encodedToUtf32(std::string_view s, TextEncoding e) {
    if (e == ENCODING_UTF8 || e == ENCODING_BYTES) return fromUtf8(s);
    std::u32string r; for (char c : s) r += decodeByte(c, e); return r;
}
std::string txt::utf32ToEncoded(std::u32string_view s, TextEncoding e) {
    if (e == ENCODING_UTF8 || e == ENCODING_BYTES) return toUtf8(s);
    std::string r;
    for (char32_t c : s) {
        int b = c < 0x80 ? int(c) : -1;
        for (int i = 0x80; b < 0 && i < 256; i++) if (decodeByte(i, e) == c && c != BAD) b = i;
        r += b < 0 ? '?' : char(b);
    }
    return r;
}
std::string txt::encodedToUtf8(std::string_view s, TextEncoding e) { return toUtf8(encodedToUtf32(s, e)); }
std::string txt::utf8ToEncoded(std::string_view s, TextEncoding e) { return utf32ToEncoded(fromUtf8(s), e); }
char32_t txt::encodedToChar32(char c, TextEncoding e) { return decodeByte(c, e); }
