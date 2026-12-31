#include <cstdlib>
#include <cstdio>
#include "CtrTexture.h"
#include "CtrProfile.h"
#include <string>
#include "CtrDisk.h"
void ctrMissing(const char *kind, const std::string &name);
#include "CtrSprites.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <vector>

size_t CtrTexture::totalBytes = 0;
int CtrTexture::totalCount = 0;
// For tests: everything is thrown away again and again.
bool ctrTightMemory = false;
static std::vector<CtrTexture *> ctrBuried;
void ctrCheckBuried() {
    static size_t next = 0;
    for (int n = 0; n < 200 && !ctrBuried.empty(); n++) {
        next = (next + 1) % ctrBuried.size();
        const unsigned char *p = reinterpret_cast<const unsigned char *>(ctrBuried[next]);
        for (size_t i = 0; i < sizeof(CtrTexture); i++) if (p[i] != 0xEE) { printf("KAPUTT: freigegebene Textur beschrieben, Stelle %u, Wert %02x\n", unsigned(i), p[i]); fflush(stdout); memset(const_cast<unsigned char *>(p), 0xEE, sizeof(CtrTexture)); break; }
        if (ctrBuried.size() > 4000) { free(ctrBuried[next]); ctrBuried[next] = ctrBuried.back(); ctrBuried.pop_back(); }
    }
}
bool (*CtrTexture::makeRoom)() = nullptr;
void (*CtrTexture::makeAllRoom)() = nullptr;

void *CtrTexture::allocate(size_t bytes) {
    static int count = 0;
    if (ctrTightMemory && makeAllRoom && ++count % 3 == 0) makeAllRoom();
    void *result = linearAlloc(bytes);
    while (!result && makeRoom && makeRoom()) result = linearAlloc(bytes);
    if (!result && makeAllRoom) { makeAllRoom(); result = linearAlloc(bytes); }
    return result;
}

static int pot(int v) { int r = 8; while (r < v) r *= 2; return r; }

// Index of a pixel inside of its 8x8 tile, in the order in which the GPU stores them.
static constexpr uint8_t mortonIndex(int x, int y) {
    return (x & 1) | (y & 1) << 1 | (x & 2) << 1 | (y & 2) << 2 | (x & 4) << 2 | (y & 4) << 3;
}

static GPU_TEXCOLOR pickFormat(const Color *src, size_t count, bool hasPalette) {
    bool alpha = hasPalette;
    if (!hasPalette) for (size_t i = 0; i < count; i++) {
        if (src[i].a != 0 && src[i].a != 255) return GPU_RGBA4;
        alpha |= src[i].a != 255;
    }
    return alpha ? GPU_RGBA5551 : GPU_RGB565;
}

[[gnu::always_inline]] static inline uint16_t encode(Color c, GPU_TEXCOLOR format) {
    if (format == GPU_RGB565) return (c.r >> 3) << 11 | (c.g >> 2) << 5 | c.b >> 3;
    if (format == GPU_RGBA5551) return (c.r >> 3) << 11 | (c.g >> 3) << 6 | (c.b >> 3) << 1 | c.a >> 7;
    return (c.r >> 4) << 12 | (c.g >> 4) << 8 | (c.b >> 4) << 4 | c.a >> 4;
}

template<class Pixel>
static void upload(uint16_t *dst, int tw, int th, GPU_TEXCOLOR format, Pixel &&pixel) {
    for (int ty = 0; ty < th; ty += 8) for (int tx = 0; tx < tw; tx += 8, dst += 64)
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            dst[mortonIndex(x, y)] = encode(pixel(tx + x, ty + y), format);
}

template<GPU_TEXCOLOR FORMAT>
static void uploadPixels(uint16_t *dst, const Color *src, int tw, int th) {
    static constexpr uint8_t order[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (int y = 0; y < th; y++) {
        uint16_t *out = dst + (y & ~7) * tw + order[y & 7] * 2;
        for (int x = 0; x < tw; x += 8, out += 64, src += 8) for (int k = 0; k < 8; k++) out[order[k]] = encode(src[k], FORMAT);
    }
}

// Of any size, padded with the pixels at its edges.
template<GPU_TEXCOLOR FORMAT>
static void uploadPadded(uint16_t *dst, const Color *src, int w, int h, int tw, int th) {
    static constexpr uint8_t order[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (int y = 0; y < th; y++) {
        const Color *line = src + size_t(std::min(y, h - 1)) * w;
        uint16_t *out = dst + (y & ~7) * tw + order[y & 7] * 2;
        int x = 0;
        for (; x + 8 <= w; x += 8, out += 64) for (int k = 0; k < 8; k++) out[order[k]] = encode(line[x + k], FORMAT);
        if (x < w) { for (int k = 0; k < 8; k++) out[order[k]] = encode(line[std::min(x + k, w - 1)], FORMAT); x += 8; out += 64; }
        const uint16_t last = encode(line[w - 1], FORMAT);
        for (; x < tw; x += 8, out += 64) for (int k = 0; k < 8; k++) out[order[k]] = last;
    }
}

static CtrTexture *finish(CtrTexture *texture) {
    C3D_TexFlush(&texture->tex);
    texture->bytes = C3D_TexCalcTotalSize(texture->tex.size, texture->tex.maxLevel);
    CtrTexture::totalBytes += texture->bytes;
    CtrTexture::totalCount++;
    return texture;
}

CtrTexture *CtrTexture::create(RgbaImageView image, const Palette *palette) {
    int w = image.width(), h = image.height();
    if (h > 1024 && h <= 2048 && w > 0 && w <= 1024) {
        const Color *all = image.pixels().data();
        CtrTexture *top = create(RgbaImageView(all, w, 1024), palette);
        if (!top) return nullptr;
        top->below = create(RgbaImageView(all + 1024 * w, w, h - 1024), palette);
        if (top->below) return top;
        destroy(top);
        return nullptr;
    }
    if (w > 1024 || h > 1024) ctrMissing("Bild, zu gross", std::to_string(w) + "x" + std::to_string(h));
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024)
        return nullptr;
    const Color *src = image.pixels().data();
    GPU_TEXCOLOR format = pickFormat(src, size_t(w) * h, palette != nullptr);

    if (static int count = 0; ctrTightMemory && makeRoom && ++count % 3 == 0) while (makeRoom()) {}
    CtrTexture *result = new CtrTexture();
    result->size = result->stored = {w, h};
    while (!C3D_TexInit(&result->tex, pot(w), pot(h), format)) {
        if (makeRoom && makeRoom()) continue;
        delete result;
        return nullptr;
    }
    C3D_TexSetFilter(&result->tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&result->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    if (!palette) {
        uint16_t *to = static_cast<uint16_t *>(result->tex.data);
        const int tw = result->tex.width, th = result->tex.height;
        if (format == GPU_RGB565) uploadPadded<GPU_RGB565>(to, src, w, h, tw, th);
        else if (format == GPU_RGBA5551) uploadPadded<GPU_RGBA5551>(to, src, w, h, tw, th);
        else uploadPadded<GPU_RGBA4>(to, src, w, h, tw, th);
        return finish(result);
    }
    upload(static_cast<uint16_t *>(result->tex.data), result->tex.width, result->tex.height, format, [&](int x, int y) {
        Color c = src[size_t(std::min(y, h - 1)) * w + std::min(x, w - 1)]; // Pad with edge pixels.
        if (palette && (c.r != 0 || c.a != 0)) { // Index 0 is the transparent one, see gltwodshader.frag.
            bool colored = c.r != 0;
            if (colored) c = palette->colors[c.r];
            c.a = colored ? 255 : c.a;
        }
        return c;
    });
    return finish(result);
}

// The pixels are in tiles of 8x8.
void CtrTexture::findBands() {
    const int columns = tex.width / 8, rows = tex.height / 8;
    const uint32_t *tile = static_cast<const uint32_t *>(tex.data);
    bool any = false;
    for (auto &band : bands) band[0] = 16, band[1] = 0;
    for (int y = 0; y < rows; y++) for (int x = 0; x < columns; x++, tile += 32) {
        uint32_t used = 0;
        for (int i = 0; i < 32 && !used; i += 4) used = (tile[i] | tile[i + 1] | tile[i + 2] | tile[i + 3]) & 0x00010001;
        if (!used) continue;
        any = true;
        for (int b = y * 8 / rows; b <= ((y + 1) * 8 - 1) / rows; b++) {
            bands[b][0] = std::min<int>(bands[b][0], x * 16 / columns);
            bands[b][1] = std::max<int>(bands[b][1], ((x + 1) * 16 + columns - 1) / columns);
        }
    }
    hasBands = any;
}

CtrTexture *CtrTexture::createEmpty(int w, int h) {
    if (w > 1024 || h > 1024) ctrMissing("Bild, zu gross", std::to_string(w) + "x" + std::to_string(h));
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return nullptr;
    if (static int count = 0; ctrTightMemory && makeRoom && ++count % 3 == 0) while (makeRoom()) {}
    CtrTexture *result = new CtrTexture();
    result->size = result->stored = {w, h};
    while (!C3D_TexInit(&result->tex, pot(w), pot(h), GPU_RGB565)) {
        if (makeRoom && makeRoom()) continue;
        delete result;
        return nullptr;
    }
    C3D_TexSetFilter(&result->tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&result->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    memset(result->tex.data, 0, result->tex.size);
    return finish(result);
}

CtrTexture *CtrTexture::createSprite(GrayscaleImageView image, const Palette &palette) {
    int w = image.width(), h = image.height();
    if (w <= 0 || h <= 0) return nullptr;
    CTR_PROFILE("Umwandeln");
    auto fit = [](int size) { int r = 8; while (r * 1.45f < size && r < 128) r *= 2; return size > 340 ? 256 : r; };
    int tw = fit(w), th = fit(h);
    if (static int count = 0; ctrTightMemory && makeRoom && ++count % 3 == 0) while (makeRoom()) {}
    CtrTexture *result = new CtrTexture();
    result->size = {w, h};
    result->stored = {tw, th};
    while (!C3D_TexInit(&result->tex, tw, th, GPU_RGBA5551)) {
        if (makeRoom && makeRoom()) continue;
        delete result;
        return nullptr;
    }
    C3D_TexSetFilter(&result->tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&result->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);

    // Two samples per pixel. The unused lowest bit of every channel is cleared so that two colors can be averaged at once.
    uint16_t colors[256];
    colors[0] = 0;
    for (int i = 1; i < 256; i++) colors[i] = encode(palette.colors[i], GPU_RGBA5551) | 1;
    uint16_t left[256], right[256];
    for (int x = 0; x < tw; x++) { left[x] = (4 * x + 1) * w / (4 * tw); right[x] = (4 * x + 3) * w / (4 * tw); }
    const uint8_t *src = image.pixels().data();
    uint16_t *dst = static_cast<uint16_t *>(result->tex.data);
    static constexpr uint8_t order[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (int ty = 0; ty < th; ty += 8) for (int y = 0; y < 8; y++) {
        const uint8_t *a = src + (4 * (ty + y) + 1) * h / (4 * th) * w, *b = src + (4 * (ty + y) + 3) * h / (4 * th) * w;
        uint16_t *out = dst + ty * tw + order[y] * 2;
        for (int tx = 0; tx < tw; tx += 8, out += 64) for (int x = 0; x < 8; x++) {
            unsigned p = a[left[tx + x]], q = b[right[tx + x]];
            uint32_t c = 0;
            if (p | q) {
                c = colors[p];
                uint32_t d = colors[q];
                if (!p) c = d;
                else if (q) c = (c & d) + (((c ^ d) & 0xF7BC) >> 1);
            }
            out[order[x]] = c;
        }
    }
    result->findBands();
    return finish(result);
}

CtrTexture *CtrTexture::createSprite(const CtrDecodedSprite &sprite) {
    if (!sprite.pixels) return nullptr;
    if (static int count = 0; ctrTightMemory && makeRoom && ++count % 3 == 0) while (makeRoom()) {}
    CtrTexture *result = new CtrTexture();
    result->size = {sprite.width, sprite.height};
    result->stored = {sprite.storedWidth, sprite.storedHeight};
    while (!C3D_TexInit(&result->tex, sprite.storedWidth, sprite.storedHeight, GPU_RGBA5551)) {
        if (makeRoom && makeRoom()) continue;
        delete result;
        return nullptr;
    }
    C3D_TexSetFilter(&result->tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&result->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    memcpy(result->tex.data, sprite.pixels.get(), result->tex.size);
    result->findBands();
    return finish(result);
}

CtrTexture *CtrTexture::createPicture(const uint16_t *pixels, int w, int h) {
    CtrTexture *result = createEmpty(w, h);
    if (!result) return nullptr;
    C3D_TexSetFilter(&result->tex, GPU_NEAREST, GPU_NEAREST);
    uint16_t *to = static_cast<uint16_t *>(result->tex.data);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) to[(y & ~7) * result->tex.width + (x & ~7) * 8 + mortonIndex(x & 7, y & 7)] = *pixels++;
    C3D_TexFlush(&result->tex);
    return result;
}

CtrTexture *CtrTexture::createForWorld(const uint8_t *levels, int w, int h, int count, const Palette &palette, bool repeat) {
    if (pot(w) != w || pot(h) != h) return nullptr;
    int skip = 0; // Anything finer than 256 is lost on these screens.
    for (; skip < count && ((w >> skip) > 256 || (h >> skip) > 256); skip++) levels += size_t(w >> skip) * (h >> skip);
    const int tw = w >> skip, th = h >> skip;
    if (skip >= count || tw < 8 || th < 8) return nullptr;
    if (static int n = 0; ctrTightMemory && makeRoom && ++n % 3 == 0) while (makeRoom()) {}
    CtrTexture *result = new CtrTexture();
    result->size = result->stored = {w, h};
    while (!C3D_TexInitMipmap(&result->tex, tw, th, GPU_RGB565)) {
        if (makeRoom && makeRoom()) continue;
        delete result;
        return nullptr;
    }
    C3D_TexSetFilter(&result->tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetFilterMipmap(&result->tex, GPU_NEAREST);
    GPU_TEXTURE_WRAP_PARAM wrap = repeat ? GPU_REPEAT : GPU_CLAMP_TO_EDGE;
    C3D_TexSetWrap(&result->tex, wrap, wrap);
    CTR_PROFILE("Kacheln");
    uint16_t colors[256];
    for (int i = 0; i < 256; i++) colors[i] = encode(palette.colors[i], GPU_RGB565);
    static constexpr uint8_t order[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    std::vector<Color> small; // The last sizes aren't there, they are averaged from the one before.
    for (int level = 0; level <= result->tex.maxLevel; level++) {
        const int lw = tw >> level, lh = th >> level;
        uint16_t *dst = static_cast<uint16_t *>(C3D_Tex2DGetImagePtr(&result->tex, level, nullptr));
        if (skip + level < count) {
            const uint8_t *src = levels;
            for (int y = 0; y < lh; y++) {
                uint16_t *out = dst + (y & ~7) * lw + order[y & 7] * 2;
                for (int x = 0; x < lw; x += 8, out += 64, src += 8) {
                    out[0] = colors[src[0]]; out[1] = colors[src[1]]; out[4] = colors[src[2]]; out[5] = colors[src[3]];
                    out[16] = colors[src[4]]; out[17] = colors[src[5]]; out[20] = colors[src[6]]; out[21] = colors[src[7]];
                }
            }
            if (skip + level + 1 == count) { small.resize(size_t(lw) * lh); for (size_t i = 0; i < small.size(); i++) small[i] = palette.colors[levels[i]]; }
            levels += size_t(lw) * lh;
        } else {
            for (int y = 0; y < lh; y++) for (int x = 0; x < lw; x++) {
                const Color *a = small.data() + size_t(y) * 2 * (lw * 2) + x * 2, *b = a + lw * 2;
                small[size_t(y) * lw + x] = Color((a[0].r + a[1].r + b[0].r + b[1].r) / 4, (a[0].g + a[1].g + b[0].g + b[1].g) / 4, (a[0].b + a[1].b + b[0].b + b[1].b) / 4, 255);
            }
            uploadPixels<GPU_RGB565>(dst, small.data(), lw, lh);
        }
    }
    return finish(result);
}

CtrTexture *CtrTexture::createForWorld(RgbaImageView image, bool repeat) {
    int w = image.width(), h = image.height();
    if (w <= 0 || h <= 0) return nullptr;
    int tw = std::min(pot(w), 256), th = std::min(pot(h), 256); // Anything finer is lost on these screens.
    const Color *src = image.pixels().data();
    GPU_TEXCOLOR format = pickFormat(src, size_t(w) * h, false);

    if (static int count = 0; ctrTightMemory && makeRoom && ++count % 3 == 0) while (makeRoom()) {}
    CtrTexture *result = new CtrTexture();
    result->size = result->stored = {w, h};
    while (!C3D_TexInitMipmap(&result->tex, tw, th, format)) {
        if (makeRoom && makeRoom()) continue;
        delete result;
        return nullptr;
    }
    C3D_TexSetFilter(&result->tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetFilterMipmap(&result->tex, GPU_NEAREST);
    GPU_TEXTURE_WRAP_PARAM wrap = repeat ? GPU_REPEAT : GPU_CLAMP_TO_EDGE;
    C3D_TexSetWrap(&result->tex, wrap, wrap);
    CTR_PROFILE("Kacheln");
    // Transparent pixels don't take part in the color, or edges would darken.
    std::vector<Color> own;
    if (w != tw || h != th) { // Rare, and slow.
        own.resize(size_t(tw) * th);
        for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) {
            int x0 = x * w / tw, x1 = std::max(x0 + 1, (x + 1) * w / tw), y0 = y * h / th, y1 = std::max(y0 + 1, (y + 1) * h / th);
            unsigned r = 0, g = 0, b = 0, a = 0, n = 0;
            for (int sy = y0; sy < y1; sy++) for (int sx = x0; sx < x1; sx++) {
                Color c = src[size_t(sy) * w + sx];
                n++;
                if (c.a) { r += c.r * c.a; g += c.g * c.a; b += c.b * c.a; a += c.a; }
            }
            own[size_t(y) * tw + x] = a ? Color(r / a, g / a, b / a, a / n) : Color();
        }
        src = own.data();
    }
    for (int level = 0; level <= result->tex.maxLevel; level++) {
        int lw = tw >> level, lh = th >> level;
        uint16_t *dst = static_cast<uint16_t *>(C3D_Tex2DGetImagePtr(&result->tex, level, nullptr));
        if (format == GPU_RGB565) uploadPixels<GPU_RGB565>(dst, src, lw, lh);
        else if (format == GPU_RGBA5551) uploadPixels<GPU_RGBA5551>(dst, src, lw, lh);
        else uploadPixels<GPU_RGBA4>(dst, src, lw, lh);
        if (level == result->tex.maxLevel) break;
        // Every level is averaged from the one before.
        if (own.empty()) own.resize(size_t(tw) * th / 4);
        Color *out = own.data();
        for (int y = 0; y < lh; y += 2) {
            const Color *a = src + size_t(y) * lw, *b = a + lw;
            for (int x = 0; x < lw; x += 2, a += 2, b += 2) {
                uint32_t p[4];
                memcpy(p, a, 8); memcpy(p + 2, b, 8);
                if ((p[0] & p[1] & p[2] & p[3]) >> 24 == 255) { // Two channels at once.
                    uint32_t rb = ((p[0] & 0xFF00FF) + (p[1] & 0xFF00FF) + (p[2] & 0xFF00FF) + (p[3] & 0xFF00FF)) >> 2 & 0xFF00FF;
                    uint32_t ga = ((p[0] >> 8 & 0xFF00FF) + (p[1] >> 8 & 0xFF00FF) + (p[2] >> 8 & 0xFF00FF) + (p[3] >> 8 & 0xFF00FF)) << 6 & 0xFF00FF00;
                    p[0] = rb | ga;
                    memcpy(static_cast<void *>(out++), p, 4);
                } else {
                    unsigned r = 0, g = 0, bl = 0, al = 0;
                    for (const Color &c : {a[0], a[1], b[0], b[1]}) { r += c.r * c.a; g += c.g * c.a; bl += c.b * c.a; al += c.a; }
                    *out++ = al ? Color(r / al, g / al, bl / al, al / 4) : Color();
                }
            }
        }
        src = own.data();
    }
    return finish(result);
}

void CtrTexture::destroy(CtrTexture *texture) {
    if (!texture) return;
    destroy(texture->below);
    totalBytes -= texture->bytes;
    totalCount--;
    C3D_TexDelete(&texture->tex);
    if (ctrTightMemory) { memset(static_cast<void *>(texture), 0xEE, sizeof *texture); ctrBuried.push_back(texture); return; } // Whoever still uses it gets noticed.
    delete texture;
}

struct KeptHeader { char magic[4]; uint32_t bytes, key, sum; int32_t w, h, storedW, storedH, texW, texH, format, shape[4]; };

static uint32_t sumOf(const void *data, size_t size) {
    uint32_t a = 1, b = 0;
    const uint32_t *p = static_cast<const uint32_t *>(data);
    for (size_t i = 0; i < size / 4; i++) { a += p[i]; b += a; }
    return a ^ b << 1;
}

static uint32_t hashOf(const std::string &text) { uint32_t h = 2166136261u; for (unsigned char c : text) h = (h ^ c) * 16777619u; return h; }

CtrTexture *CtrTexture::load(const std::string &file, const std::string &key) {
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return nullptr;
    setvbuf(f, nullptr, _IONBF, 0); // In one piece, right to where it belongs.
    CtrTexture *result = nullptr;
    KeptHeader h = {};
    if (fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, "BLD2", 4) && h.key == hashOf(key) && h.texW >= 8 && h.texW <= 1024 && h.texH >= 8 && h.texH <= 1024 &&
        (h.format == GPU_RGB565 || h.format == GPU_RGBA5551 || h.format == GPU_RGBA4) && h.w > 0 && h.w <= h.texW && h.h > 0 && h.h <= h.texH) {
        result = new CtrTexture();
        result->size = {h.w, h.h}; result->stored = {h.storedW, h.storedH}; result->shape = Recti(h.shape[0], h.shape[1], h.shape[2], h.shape[3]);
        bool made = false;
        while (!(made = C3D_TexInit(&result->tex, h.texW, h.texH, GPU_TEXCOLOR(h.format)))) if (!makeRoom || !makeRoom()) break;
        if (!made || result->tex.size != h.bytes || fread(result->tex.data, 1, h.bytes, f) != h.bytes || sumOf(result->tex.data, h.bytes) != h.sum) {
            if (made) C3D_TexDelete(&result->tex);
            delete result;
            result = nullptr;
        } else {
            C3D_TexSetFilter(&result->tex, GPU_NEAREST, GPU_NEAREST);
            C3D_TexSetWrap(&result->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
            finish(result);
        }
    }
    fclose(f);
    return result;
}

Sizei CtrTexture::sizeOf(const std::string &file, const std::string &key) {
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return {};
    setvbuf(f, nullptr, _IONBF, 0);
    KeptHeader h = {};
    const bool ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, "BLD2", 4) && h.key == hashOf(key);
    fclose(f);
    return ok ? Sizei(h.w, h.h) : Sizei();
}

void CtrTexture::save(const std::string &file, const std::string &key) const {
    if (below || tex.maxLevel) return;
    FILE *f = fopen(file.c_str(), "wb");
    if (!f) return;
    setvbuf(f, nullptr, _IONBF, 0);
    KeptHeader h = {{'B', 'L', 'D', '2'}, uint32_t(tex.size), hashOf(key), sumOf(tex.data, tex.size), size.w, size.h, stored.w, stored.h, tex.width, tex.height, int32_t(tex.fmt), {shape.x, shape.y, shape.w, shape.h}};
    const bool ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(tex.data, 1, tex.size, f) == tex.size;
    fclose(f);
    if (!ok) remove(file.c_str()); // The card is full.
}
