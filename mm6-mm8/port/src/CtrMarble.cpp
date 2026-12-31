#include "CtrMarble.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <vector>
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Resources/LodTextureCache.h"
#include "Library/Image/Pcx.h"

namespace {
Color mix(Color a, Color b, float part) { return Color(a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part); }

RgbaImage piece(const char *name, const Recti &r) { // Only the rows that are needed get unpacked.
    RgbaImage result = RgbaImage::solid(Color(0, 0, 0, 0), r.w, r.h);
    if (!pcx::decodeLines(pIcons_LOD->LoadCompressedTexture(name), [&](int y, std::span<const Color> line) {
        if (y >= r.y && y < r.y + r.h && int(line.size()) >= r.x + r.w) std::copy_n(line.begin() + r.x, r.w, result[y - r.y].begin());
    })) throw std::bad_alloc();
    return result;
}

/** The average of all that gets into a pixel, with its part that isn't transparent. */
RgbaImage shrink(const RgbaImage &from, int w, int h) {
    RgbaImage to = RgbaImage::uninitialized(w, h);
    const float sx = float(from.width()) / w, sy = float(from.height()) / h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float sum[4] = {}, area = 0;
        for (int v = y * sy; v < int(from.height()) && v < (y + 1) * sy; v++) for (int u = x * sx; u < int(from.width()) && u < (x + 1) * sx; u++) {
            const float part = (std::min(u + 1.0f, (x + 1) * sx) - std::max(float(u), x * sx)) * (std::min(v + 1.0f, (y + 1) * sy) - std::max(float(v), y * sy));
            const Color c = from[v][u];
            area += part; sum[0] += c.r * part * c.a; sum[1] += c.g * part * c.a; sum[2] += c.b * part * c.a; sum[3] += c.a * part;
        }
        to[y][x] = sum[3] > 0 ? Color(sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3], std::min(255.0f, sum[3] / area + 0.5f)) : Color(0, 0, 0, 0);
    }
    return to;
}

struct Painting {
    const int width;
    RgbaImage image = RgbaImage::solid(Color(0, 0, 0), width, 240);
    explicit Painting(int w = 320) : width(w) {}

    void dot(int x, int y, Color c, float part) { if (x >= 0 && y >= 0 && x < width && y < 240) image[y][x] = mix(image[y][x], c, part); }
    void line(const Recti &r, Color c, float part = 1) { for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) dot(r.x + x, r.y + y, c, part); }
    void put(const RgbaImage &from, int x0, int y0) { for (int y = 0; y < int(from.height()); y++) for (int x = 0; x < int(from.width()); x++) if (const Color c = from[y][x]; c.a) dot(x0 + x, y0 + y, c, c.a / 255.0f); }

    // Pieces of the marble that the game has where characters are made. They overlap at random places, so there's neither a seam nor a pattern.
    void stone() {
        static constexpr int COUNT = 4, W = 60, H = 67, PW = 56, PH = 60, OVER_X = 18, OVER_Y = 9;
        const RgbaImage all = piece("makeme.pcx", {89, 26, 158 * 3 + W, H});
        float mean[COUNT][3] = {};
        for (int i = 0; i < COUNT; i++) { for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const Color c = all[y][i * 158 + x]; mean[i][0] += c.r; mean[i][1] += c.g; mean[i][2] += c.b; } for (float &m : mean[i]) m /= W * H; }
        static constexpr float TONE[] = {172, 164, 160};
        unsigned seed = 4;
        auto random = [&](int n) { seed = seed * 1103515245 + 12345; return int(seed >> 16) % n; };
        for (int y0 = 0; y0 < 240; y0 += PH - OVER_Y) for (int x0 = 0; x0 < width; x0 += PW - OVER_X) {
            const int i = random(COUNT - 1), v0 = random(H - PH + 1), u0 = random(W - PW + 1); const bool mirrored = random(2);
            for (int y = 0; y < PH && y0 + y < 240; y++) for (int x = 0; x < PW && x0 + x < width; x++) {
                const Color c = all[v0 + y][i * 158 + u0 + (mirrored ? PW - 1 - x : x)];
                const float from[] = {float(c.r), float(c.g), float(c.b)};
                int to[3];
                for (int k = 0; k < 3; k++) to[k] = std::clamp((from[k] - mean[i][k]) * 0.8f + mean[i][k] * 0.35f + TONE[k] * 0.72f, 0.0f, 255.0f);
                dot(x0 + x, y0 + y, Color(to[0], to[1], to[2]), (x0 && x < OVER_X ? (x + 1.0f) / (OVER_X + 1) : 1) * (y0 && y < OVER_Y ? (y + 1.0f) / (OVER_Y + 1) : 1));
            }
        }
    }

    void shadow(float cx, float cy, float rx, float ry, float strength, float soft) {
        for (int y = cy - ry - soft; y <= cy + ry + soft; y++) for (int x = cx - rx - soft; x <= cx + rx + soft; x++) {
            const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry, out = (std::sqrt(dx * dx + dy * dy) - 1) * std::min(rx, ry);
            const float part = std::clamp(0.5f - out / (2 * soft), 0.0f, 1.0f);
            if (part > 0) dot(x, y, Color(20, 16, 14), part * part * (3 - 2 * part) * strength);
        }
    }

    void columns(const RgbaImage &frame, const RgbaImage &border) {
        RgbaImage column = RgbaImage::uninitialized(15, 240); // Capital, shaft, and base.
        for (int y = 0; y < 240; y++) for (int x = 0; x < 15; x++) {
            Color c = y < 44 ? frame[y][x] : y < 201 ? border[60 + (y - 44) % 140][x] : border[300 + y - 201][x];
            if (y < 44 && c.b > c.r + 6) { const int k = (c.r + c.g + c.b) / 7; c = Color(k + 4, k + 2, k); } // The sky between the leaves.
            column[y][x] = c;
        }
        const RgbaImage small = shrink(column, 11, 240);
        for (int y = 0; y < 240; y++) for (int x = 0; x < 11; x++) image[y][x] = image[y][width - 1 - x] = small[y][x];
        for (int x : {11, width - 12}) line({x, 0, 1, 240}, Color(70, 64, 62));
        for (int k = 0; k < 3; k++) for (int x : {12 + k, width - 13 - k}) line({x, 0, 1, 240}, Color(20, 16, 14), 0.24f - k * 0.08f);
    }

    // First column of the arch in every row of its picture. What's left of it is sky, which changes with the time of the day.
    void arch(const RgbaImage &frame) {
        static constexpr uint8_t EDGE[] = {88, 88, 87, 86, 86, 85, 69, 67, 65, 63, 62, 60, 59, 58, 56, 55, 53, 52, 51, 50, 49, 48, 47, 45, 45, 43, 42, 41, 40, 40, 39, 38, 37, 36, 35, 35, 34, 33, 33, 32, 31, 30, 30, 29, 28, 28, 27, 26, 26, 25, 24, 24, 23, 23, 22, 22, 21, 21, 20, 20, 19, 19, 18, 18, 17, 16};
        static constexpr int W = 150, H = 142;
        RgbaImage stone = RgbaImage::uninitialized(W, H), hole = RgbaImage::uninitialized(W, H);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            Color c = frame[y][15 + x];
            const int edge = y < int(std::size(EDGE)) ? EDGE[y] : 15;
            const bool inside = 15 + x >= edge && 15 + x <= 179 - edge, key = !c.a || c.r > 200 && c.g < 80 && c.b < 80 || c.g > 200 && c.r < 80 && c.b < 80;
            hole[y][x] = Color(0, 0, 0, inside && key ? 255 : 0);
            c.a = inside && !key ? 255 : 0;
            stone[y][x] = c;
        }
        const Recti &r = mm6panel::arch;
        const RgbaImage small = shrink(stone, r.w, r.h), open = shrink(hole, r.w, r.h);
        for (int pass = 0; pass < 3; pass++) for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) if (small[y][x].a + open[y][x].a > 128) dot(r.x + x + 1 + pass, r.y + y + 1 + pass / 2, Color(20, 16, 14), 0.12f);
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
            Color c = small[y][x];
            Color &to = image[r.y + y][r.x + x];
            if (open[y][x].a > 127) { to = Color(0, 0, 0, 0); continue; }
            if (open[y][x].a) c = mix(Color(12, 10, 10), c, c.a / 255.0f), c.a = 255; // Its inner edge is black.
            if (c.a) to = mix(to, c, c.a / 255.0f);
        }
    }

    // Five bits per color, so that all parts of it look the same, no matter what kind of texture they become.
    void finish() {
        unsigned seed = 1;
        for (int y = 0; y < 240; y++) for (int x = 0; x < width; x++) if (Color &c = image[y][x]; c.a) {
            seed = seed * 1103515245 + 12345;
            const int grain = 2 + (seed >> 16) % 4; // Out of 8.
            auto five = [&](int v) { const int k = std::min(31, (v * 31 * 8 / 255 + grain) / 8); return k << 3 | k >> 2; };
            c = Color(five(c.r), five(c.g), five(c.b));
        }
    }
};
} // namespace

RgbaImage ctrMarbleScreen(bool playing) {
    using namespace mm6panel;
    GraphicsImage *tap = assets->getImage_ColorKey("tap2", colorTable.Red); // The same as in the game, so it's there anyway.
    const RgbaImage border = piece("border1.pcx", {0, 0, 15, 339});
    Painting p;
    p.stone();
    p.columns(tap->rgba(), border);
    static constexpr Color LIGHT(232, 226, 220), MIDDLE(120, 110, 106), DARK(44, 40, 38);
    p.line({12, 153, 296, 1}, LIGHT); p.line({12, 154, 296, 1}, mix(LIGHT, MIDDLE, 0.3f)); p.line({12, 155, 296, 1}, MIDDLE); p.line({12, 156, 296, 1}, DARK);
    for (int k = 0; k < 3; k++) p.line({12, 157 + k, 296, 1}, Color(20, 16, 14), 0.3f - k * 0.1f);
    for (int i = 0; i < 4; i++) p.shadow(partyX + i * partyStep + 27.5f + 2, partyY + 37 + 2.5f, 27, 37, 0.5f, 3);
    if (playing) {
        p.arch(tap->rgba());
        for (int i = 0; i < 4; i++) p.shadow(buttonX + i * buttonStep + 14 + 1.5f, buttonY + 31 + 2, 13.5f, 30.5f, 0.5f, 3);
    }
    p.finish();
    return std::move(p.image);
}

RgbaImage ctrMarbleGround(int width) {
    Painting p(width);
    p.stone();
    p.columns(assets->getImage_ColorKey("tap2", colorTable.Red)->rgba(), piece("border1.pcx", {0, 0, 15, 339}));
    p.finish();
    return std::move(p.image);
}

// Pieces of the same size next to each other. They overlap, and fade into each other there.
static void lay(RgbaImage *to, Sizei size, int overlap, const std::function<Color(int column, int row, int x, int y)> &from) {
    const int w = to->width(), h = to->height();
    for (int row = 0, y0 = 0; y0 < h; row++, y0 += size.h - overlap) for (int column = 0, x0 = 0; x0 < w; column++, x0 += size.w - overlap)
        for (int y = 0; y < size.h && y0 + y < h; y++) for (int x = 0; x < size.w && x0 + x < w; x++) {
            const float part = (x0 && x < overlap ? (x + 1.0f) / (overlap + 1) : 1) * (y0 && y < overlap ? (y + 1.0f) / (overlap + 1) : 1);
            Color &c = (*to)[y0 + y][x0 + x];
            c = mix(c, from(column, row, x, y), part);
            c.a = 255;
        }
}

RgbaImage ctrGreenMarble() {
    static constexpr int X[] = {10, 167, 325, 483}, Y = 124;
    static constexpr Sizei SIZE(146, 228);
    const RgbaImage all = piece("makeme.pcx", {0, Y, 640, SIZE.h});
    RgbaImage result = RgbaImage::solid(Color(0, 0, 0), 400, 240);
    lay(&result, SIZE, 34, [&](int column, int row, int x, int y) { return all[y][X[(column + row * 2) % 4] + x]; });
    return result;
}

// The game only has it as a background with frames painted on it. Where those are, the marble next to them grows together.
RgbaImage ctrRoseMarble() {
    static constexpr Recti AREA(2, 230, 260, 114);
    static constexpr int FRAMES[][4] = {{36, 198, 230, 336}, {39, 227, 226, 333}, {56, 235, 210, 261}, {56, 267, 210, 293}, {56, 299, 210, 325}}; // Left, top, right, and bottom.
    const RgbaImage &whole = assets->getImage_Solid("restmain")->rgba();
    const int w = AREA.w, h = AREA.h;
    RgbaImage a = RgbaImage::uninitialized(w, h);
    std::vector<uint8_t> hole(w * h);
    for (int y = 0; y < h; y++) std::copy_n(whole[AREA.y + y].begin() + AREA.x, w, a[y].begin());
    auto cut = [&](int x0, int y0, int x1, int y1) { for (int y = std::max(0, y0 - AREA.y); y <= y1 - AREA.y && y < h; y++) for (int x = std::max(0, x0 - AREA.x); x <= x1 - AREA.x && x < w; x++) hole[y * w + x] = 1; };
    for (const auto &[l, t, r, b] : FRAMES) { cut(l - 1, t - 1, r + 1, t + 2); cut(l - 1, b - 2, r + 1, b + 1); cut(l - 1, t - 1, l + 2, b + 1); cut(r - 2, t - 1, r + 1, b + 1); }
    for (bool any = true; any;) {
        any = false;
        std::vector<std::pair<int, Color>> found;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (hole[y * w + x]) {
            int sum[3] = {}, n = 0;
            for (int v = std::max(0, y - 1); v <= std::min(h - 1, y + 1); v++) for (int u = std::max(0, x - 1); u <= std::min(w - 1, x + 1); u++) if (!hole[v * w + u]) { const Color c = a[v][u]; sum[0] += c.r; sum[1] += c.g; sum[2] += c.b; n++; }
            if (n > 1) found.emplace_back(y * w + x, Color(sum[0] / n, sum[1] / n, sum[2] / n));
        }
        for (const auto &[at, c] : found) { a[at / w][at % w] = c; hole[at] = 0; any = true; }
    }
    RgbaImage result = RgbaImage::solid(Color(0, 0, 0), 400, 240);
    lay(&result, {w, h}, 30, [&](int column, int row, int x, int y) { return a[row % 2 ? h - 1 - y : y][(row + column) % 2 ? w - 1 - x : x]; });
    return result;
}

RgbaImage ctrMarbleCorners() {
    static constexpr int Q = 20, W = 151, H = 353;
    const RgbaImage &from = assets->getImage_Solid("backhand")->rgba();
    auto key = [&](int x, int y) { // Whatever shines through there is cyan, and what's next to it is mixed with it.
        for (int v = std::max(0, y - 1); v <= std::min(H - 1, y + 1); v++) for (int u = std::max(0, x - 1); u <= std::min(W - 1, x + 1); u++) if (const Color c = from[v][u]; !c.a || c.r < 70 && c.g > 90 && c.b > 90 && std::abs(c.g - c.b) < 30) return true;
        return false;
    };
    RgbaImage result = RgbaImage::uninitialized(2 * Q, 2 * Q);
    for (int y = 0; y < 2 * Q; y++) for (int x = 0; x < 2 * Q; x++) {
        const int u = x < Q ? 1 + x : W - 1 - 2 * Q + x, v = y < Q ? 1 + y : H - 1 - 2 * Q + y;
        Color c = from[v][u];
        c.a = key(u, v) ? 0 : 255;
        result[y][x] = c;
    }
    return result;
}
