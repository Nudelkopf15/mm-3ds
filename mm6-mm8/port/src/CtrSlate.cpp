#include "CtrSlate.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "CtrHallShim.h"
#include "Engine/Graphics/Image.h"

namespace {
Color mix(Color a, Color b, float part) { return Color(a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part); }

RgbaImage piece(const std::string &name, const Recti &r, bool keep = false) {
    auto image = hallImage(name);
    const RgbaImage &from = image->rgba();
    RgbaImage result = RgbaImage::solid(Color(0, 0, 0, 0), r.w, r.h);
    for (int y = std::max(0, -r.y); y < r.h && r.y + y < int(from.height()); y++) for (int x = 0; x < r.w && r.x + x < int(from.width()); x++) {
        Color c = from[r.y + y][r.x + x];
        if (c.r < 60 && c.g > 200 && c.b > 200 || c.r > 200 && c.g < 60 && c.b > 200) c.a = 0; // Cyan and magenta are what isn't there.
        result[y][x] = c.a ? Color(c.r, c.g, c.b) : Color(0, 0, 0, 0);
    }
    if (!keep) image->dropPixels();
    return result;
}

RgbaImage shrink(const RgbaImage &from, int w, int h) { // The average of all that gets into a pixel.
    RgbaImage to = RgbaImage::uninitialized(w, h);
    const float sx = float(from.width()) / w, sy = float(from.height()) / h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float sum[4] = {}, area = 0;
        for (int v = y * sy; v < int(from.height()) && v < (y + 1) * sy; v++) for (int u = x * sx; u < int(from.width()) && u < (x + 1) * sx; u++) {
            const float part = (std::min(u + 1.0f, (x + 1) * sx) - std::max(float(u), x * sx)) * (std::min(v + 1.0f, (y + 1) * sy) - std::max(float(v), y * sy));
            const Color c = from[v][u];
            area += part; sum[0] += c.r * part * c.a; sum[1] += c.g * part * c.a; sum[2] += c.b * part * c.a; sum[3] += c.a * part;
        }
        to[y][x] = sum[3] > area * 127 ? Color(sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3]) : Color(0, 0, 0, 0);
    }
    return to;
}

void put(RgbaImage *to, const RgbaImage &from, Pointi at, float light = 1) {
    for (int y = 0; y < int(from.height()); y++) for (int x = 0; x < int(from.width()); x++) if (const Color c = from[y][x]; c.a) (*to)[at.y + y][at.x + x] = Color(std::min(255.0f, c.r * light), std::min(255.0f, c.g * light), std::min(255.0f, c.b * light));
}

template <class... T> std::vector<RgbaImage> several(T &&...all) { std::vector<RgbaImage> result; (result.push_back(std::move(all)), ...); return result; }

struct Random {
    unsigned seed;
    int operator()(int n) { seed = seed * 1103515245 + 12345; return int(seed >> 16 & 0x7fff) % n; }
};

/** Patches at random places, some of them mirrored. They overlap and fade into each other, so there's neither a seam nor a pattern. */
RgbaImage quilt(const std::vector<RgbaImage> &patches, int width, int height, int overX, int overY, unsigned seed) {
    const int n = patches.size();
    std::vector<std::array<float, 3>> shift(n);
    float all[3] = {};
    for (int i = 0; i < n; i++) {
        float sum[3] = {};
        for (Color c : patches[i].pixels()) { sum[0] += c.r; sum[1] += c.g; sum[2] += c.b; }
        for (int k = 0; k < 3; k++) { shift[i][k] = -sum[k] / patches[i].pixels().size(); all[k] -= shift[i][k] / n; }
    }
    RgbaImage result = RgbaImage::solid(Color(0, 0, 0), width, height);
    Random random{seed};
    int last = -1;
    for (int y0 = 0; y0 < height;) {
        int step = 1000;
        for (int x0 = 0; x0 < width;) {
            int i = random(n);
            if (i == last && n > 1) i = (i + 1) % n;
            last = i;
            const bool mirrored = random(2), turned = random(2);
            const RgbaImage &p = patches[i];
            const int w = p.width(), h = p.height();
            for (int y = 0; y < h && y0 + y < height; y++) for (int x = 0; x < w && x0 + x < width; x++) {
                const Color c = p[turned ? h - 1 - y : y][mirrored ? w - 1 - x : x];
                auto fit = [&](int v, int k) { return std::clamp(v + shift[i][k] + all[k], 0.0f, 255.0f); };
                const float part = (x0 && x < overX ? (x + 1.0f) / (overX + 1) : 1) * (y0 && y < overY ? (y + 1.0f) / (overY + 1) : 1);
                Color &to = result[y0 + y][x0 + x];
                to = mix(to, Color(fit(c.r, 0), fit(c.g, 1), fit(c.b, 2)), part);
            }
            x0 += w - overX;
            step = std::min(step, h - overY);
        }
        y0 += step;
    }
    return result;
}

void finish(RgbaImage *image) { // To the five bits per color that a texture has, without steps.
    Random random{1};
    for (Color &c : image->pixels()) if (c.a) {
        const int grain = 2 + random(4); // Out of 8.
        auto five = [&](int v) { const int k = std::min(31, (v * 31 * 8 / 255 + grain) / 8); return k << 3 | k >> 2; };
        c = Color(five(c.r), five(c.g), five(c.b));
    }
}

RgbaImage ground(HallStyle style) {
    if (style == HALL_SLATE) return quilt(several(piece("restmain", {383, 162, 74, 120}, true), piece("restmain", {385, 162, 72, 120})), 400, 240, 26, 36, 4);
    if (style == HALL_NEUTRAL) return quilt(several(piece("fr_strip", {4, 5, 116, 38}, true), piece("fr_strip", {116, 5, 116, 38}, true), piece("fr_strip", {228, 5, 116, 38}, true), piece("fr_strip", {340, 5, 116, 38})), 400, 240, 20, 10, 5);
    return quilt(several(piece(style == HALL_GOOD ? "ib-mb-b" : "ib-mb-c", {0, 442, 172, 38})), 400, 240, 24, 12, 5);
}

RgbaImage second(HallStyle style) {
    if (style == HALL_SLATE) return quilt(several(piece("restmain", {4, 176, 52, 186}, true), piece("restmain", {570, 140, 66, 222}, true), piece("restmain", {330, 150, 44, 212})), 400, 240, 22, 60, 6);
    return quilt(several(piece("restmain", {8, 18, 444, 106})), 400, 240, 30, 24, 3);
}

RgbaImage paper(HallStyle style) {
    if (style == HALL_SLATE) return quilt(several(piece("irbgrnd", {100, 60, 370, 300})), 400, 240, 80, 40, 3);
    return quilt(several(piece("book-03", {70, 20, 180, 80}, true), piece("book-03", {210, 20, 180, 80}, true), piece("book-03", {80, 250, 180, 80})), 400, 240, 60, 40, 3);
}

// The game only has it with fields painted on it. Its edges stay, and in the middle there's the paper of the scroll in the same color.
RgbaImage menu() {
    static constexpr float SX = 400 / 612.0f, SY = 240 / 452.0f;
    RgbaImage result = shrink(piece("controlbg", {14, 14, 612, 452}), 400, 240);
    const RgbaImage paper = piece("irbgrnd", {110, 70, 350, 350});
    std::vector<RgbaImage> patches;
    for (int i = 0; i < 2; i++) { RgbaImage half = RgbaImage::uninitialized(350, 170); for (int y = 0; y < 170; y++) std::copy_n(paper[y + i * 180].begin(), 350, half[y].begin()); patches.push_back(shrink(half, 350 * SX, 170 * SY)); }
    const RgbaImage fill = quilt(patches, 400, 240, 40, 32, 3);
    float want[3] = {}, have[3] = {};
    int n = 0;
    for (int y = 19; y < 66; y++) for (int x = 17; x < 74; x++, n++) { const Color c = result[y][x]; want[0] += c.r; want[1] += c.g; want[2] += c.b; }
    for (float &v : want) v /= n;
    for (Color c : fill.pixels()) { have[0] += c.r; have[1] += c.g; have[2] += c.b; }
    for (float &v : have) v /= fill.pixels().size();
    // Large soft stains.
    static constexpr int CELL = 40, COLUMNS = 400 / CELL + 2, ROWS = 240 / CELL + 2;
    float stain[ROWS][COLUMNS];
    Random random{8};
    for (auto &row : stain) for (float &v : row) v = random(1000) / 500.0f - 1;
    auto smooth = [](float t) { return t * t * (3 - 2 * t); };
    static constexpr float AREAS[][4] = {{(64 - 14) * SX, (150 - 14) * SY, (582 - 14) * SX, (450 - 14) * SY}, {(126 - 14) * SX, 0, (526 - 14) * SX, (170 - 14) * SY}}; // Left, top, right, and bottom.
    for (int y = 0; y < 240; y++) for (int x = 0; x < 400; x++) {
        float part = 0;
        for (const auto &[l, t, r, b] : AREAS) part = std::max(part, std::clamp(std::min({x - l, r - x, y - t, b - y}) / 9 + 0.5f, 0.0f, 1.0f));
        if (part <= 0) continue;
        const float u = float(x) / CELL, v = float(y) / CELL, fu = smooth(u - int(u)), fv = smooth(v - int(v));
        const auto &above = stain[int(v)], &below = stain[int(v) + 1];
        const float light = 1 + 0.1f * ((above[int(u)] * (1 - fu) + above[int(u) + 1] * fu) * (1 - fv) + (below[int(u)] * (1 - fu) + below[int(u) + 1] * fu) * fv);
        const Color c = fill[y][x];
        const float from[] = {float(c.r), float(c.g), float(c.b)};
        int to[3];
        for (int k = 0; k < 3; k++) to[k] = std::clamp(((from[k] - have[k]) * 1.5f + want[k]) * light, 0.0f, 255.0f);
        result[y][x] = mix(result[y][x], Color(to[0], to[1], to[2]), smooth(part));
    }
    return result;
}

RgbaImage pieces(HallStyle style) {
    using namespace hallpiece;
    RgbaImage result = RgbaImage::solid(Color(0, 0, 0, 0), 512, 256);
    const std::string kind = style == HALL_GOOD ? "-b" : style == HALL_EVIL ? "-c" : "";
    auto take = [&](const std::string &name, Pointi from, const Recti &to, float light = 1, bool keep = false) { put(&result, piece(name, Recti(from, to.size()), keep), to.topLeft(), light); };
    take("edge_top" + kind, {0, 0}, edgeTop); take("edge_btm" + kind, {0, 0}, edgeLow); take("edge_lf" + kind, {0, 0}, edgeLeft); take("edge_rt" + kind, {0, 0}, edgeRight);
    static constexpr const char *corners[] = {"cornr_ul", "cornr_ur", "cornr_ll", "cornr_lr"};
    for (int i = 0; i < 4; i++) take(corners[i] + kind, {0, 0}, corner(i));
    take("evtnpc" + kind, {0, 0}, frame);
    if (style != HALL_SLATE) {
        take("restexit", {0, 0}, plate7);
        take("ib-cd5-d", {1, 1}, exit7, 1.22f);
        static constexpr int TABS[] = {12, 102, 192, 282, 371};
        for (int i = 0; i < 5; i++) put(&result, shrink(piece("fr_stats", {TABS[i] - 1, 307, 79, 33}, i < 4), 62, 26), tab(i).topLeft());
        return result;
    }
    take("c_ok_up", {0, 0}, plate8);
    take("c_ext_up", {0, 0}, exit8);
    for (int i = 0; i < 10; i++) put(&result, shrink(piece("but2" + std::to_string(i % 5) + (i < 5 ? "u" : "h"), {0, 0, 75, 26}), 62, 24), tab(i % 5, i >= 5).topLeft());
    take("parchment", {20, 20}, middle);
    take("options", {63, 148}, red);
    take("optkb", {107, 334}, small);
    const RgbaImage green = piece("lsave640", {334, 148, 240, 40}); // Only its edge is needed.
    for (int y = 0; y < field.h; y++) for (int x = 0; x < field.w; x++) result[field.y + y][field.x + x] = green[y][x < field.w / 2 ? x : 240 - field.w + x];
    return result;
}
} // namespace

RgbaImage ctrHallStuff(HallStyle style, HallStuff stuff) {
    if (stuff == HALL_PIECES) return pieces(style);
    RgbaImage result = stuff == HALL_GROUND ? ground(style) : stuff == HALL_SECOND ? second(style) : stuff == HALL_PAPER ? paper(style) : stuff == HALL_MENU ? menu() : style == HALL_SLATE ? piece("fr_award", {21, 52, 400, 240}) : piece("leather", {30, 52, 400, 240});
    finish(&result);
    return result;
}

// Without the light stone at the right of them.
RgbaImage ctrHallShelf() {
    RgbaImage result = piece("ib-r-a.pcx", {20, 360, 140, 86});
    const int w = result.width(), h = result.height();
    std::vector<uint8_t> light(w * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const Color c = result[y][x]; light[y * w + x] = std::min({c.r, c.g, c.b}) > 95; }
    for (int y = 0; y < h; y++) for (int x = 128; x < w; x++) {
        int sum = 0, n = 0;
        for (int v = std::max(0, y - 3); v <= std::min(h - 1, y + 3); v++) for (int u = std::max(0, x - 3); u <= std::min(w - 1, x + 3); u++) sum += light[v * w + u], n++;
        if (sum * 3 > n) { Color &c = result[y][x]; c = Color(c.r * 35 / 100, c.g * 35 / 100, c.b * 35 / 100); }
    }
    finish(&result);
    return result;
}

// Whatever is red there, with all that's between it.
RgbaImage ctrHallApple() {
    static constexpr Recti AREA(2, 306, 36, 36);
    RgbaImage result = piece("ib-r-a.pcx", AREA);
    const int w = AREA.w, h = AREA.h;
    std::vector<uint8_t> red(w * h), seen(w * h), best(w * h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const Color c = result[y][x]; red[y * w + x] = c.r - c.g > 45 || c.r > 1.75f * c.g + 12 && c.r > 60; }
    size_t most = 0;
    for (int i = 0; i < w * h; i++) if (red[i] && !seen[i]) { // The largest piece.
        std::vector<int> group = {i}; seen[i] = 1;
        for (size_t k = 0; k < group.size(); k++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { const int x = group[k] % w + dx, y = group[k] / w + dy; if (x >= 0 && y >= 0 && x < w && y < h && red[y * w + x] && !seen[y * w + x]) { seen[y * w + x] = 1; group.push_back(y * w + x); } }
        if (group.size() > most) { most = group.size(); std::ranges::fill(best, 0); for (int at : group) best[at] = 1; }
    }
    std::vector<uint8_t> all = best;
    for (int y = 0; y < h; y++) { int a = w, b = -1; for (int x = 0; x < w; x++) if (best[y * w + x]) a = std::min(a, x), b = x; for (int x = a; x <= b; x++) all[y * w + x] = 1; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { // Soft edges.
        int n = 0;
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (x + dx >= 0 && y + dy >= 0 && x + dx < w && y + dy < h) n += all[(y + dy) * w + x + dx];
        Color &c = result[y][x];
        c.a = all[y * w + x] ? n >= 8 ? 255 : 160 + n * 8 : 0;
    }
    return result;
}

RgbaImage ctrHallTitle() { // White on stone.
    const RgbaImage from = piece("makeme.pcx", {240, 4, 280, 40});
    RgbaImage result = RgbaImage::uninitialized(196, 28);
    const float sx = 280 / 196.0f, sy = 40 / 28.0f;
    for (int y = 0; y < 28; y++) for (int x = 0; x < 196; x++) {
        float sum = 0, area = 0;
        for (int v = y * sy; v < 40 && v < (y + 1) * sy; v++) for (int u = x * sx; u < 280 && u < (x + 1) * sx; u++) {
            const float part = (std::min(u + 1.0f, (x + 1) * sx) - std::max(float(u), x * sx)) * (std::min(v + 1.0f, (y + 1) * sy) - std::max(float(v), y * sy));
            const Color c = from[v][u];
            sum += std::clamp((std::min({c.r, c.g, c.b}) - 120) / 110.0f, 0.0f, 1.0f) * part; area += part;
        }
        result[y][x] = Color(255, 255, 255, 255 * sum / area);
    }
    return result;
}

// ---------------------------------------- While playing ----------------------------------------

namespace {
RgbaImage fitted(const RgbaImage &from, int w, int h) { // Like `shrink`, but with soft edges.
    RgbaImage to = RgbaImage::uninitialized(w, h);
    const float sx = float(from.width()) / w, sy = float(from.height()) / h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float sum[4] = {}, area = 0;
        for (int v = y * sy; v < int(from.height()) && v < (y + 1) * sy; v++) for (int u = x * sx; u < int(from.width()) && u < (x + 1) * sx; u++) {
            const float part = (std::min(u + 1.0f, (x + 1) * sx) - std::max(float(u), x * sx)) * (std::min(v + 1.0f, (y + 1) * sy) - std::max(float(v), y * sy));
            const Color c = from[v][u];
            area += part; sum[0] += c.r * part * c.a; sum[1] += c.g * part * c.a; sum[2] += c.b * part * c.a; sum[3] += c.a * part;
        }
        to[y][x] = sum[3] > 0 ? Color(sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3], std::min(255.0f, sum[3] / area)) : Color(0, 0, 0, 0);
    }
    return to;
}

struct Board {
    RgbaImage image;
    void dot(int x, int y, Color c, float part) { if (x >= 0 && y >= 0 && x < 320 && y < 240) image[y][x] = mix(image[y][x], c, part); }
    void line(const Recti &r, Color c, float part = 1) { for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) dot(r.x + x, r.y + y, c, part); }
    void put(const RgbaImage &from, int x0, int y0) { for (int y = 0; y < int(from.height()); y++) for (int x = 0; x < int(from.width()); x++) if (const Color c = from[y][x]; c.a) dot(x0 + x, y0 + y, Color(c.r, c.g, c.b), c.a / 255.0f); }
    void shadow(const RgbaImage &of, int x0, int y0, float strength, int soft) { // Of something with that shape.
        const int w = of.width() + 4 * soft, h = of.height() + 4 * soft;
        std::vector<float> a(w * h), b(w * h);
        for (int y = 0; y < int(of.height()); y++) for (int x = 0; x < int(of.width()); x++) a[(y + 2 * soft) * w + x + 2 * soft] = of[y][x].a / 255.0f;
        for (int pass = 0; pass < 4; pass++) {
            const int dx = pass % 2 ? 0 : 1, dy = 1 - dx;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float sum = 0; for (int k = -soft; k <= soft; k++) { const int u = x + dx * k, v = y + dy * k; if (u >= 0 && v >= 0 && u < w && v < h) sum += a[v * w + u]; } b[y * w + x] = sum / (2 * soft + 1); }
            std::swap(a, b);
        }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (a[y * w + x] > 0.01f) dot(x0 + x - 2 * soft, y0 + y - 2 * soft, Color(8, 7, 6), a[y * w + x] * strength);
    }
    void shadow(const Recti &r, float strength, int soft) { shadow(RgbaImage::solid(Color(0, 0, 0), r.w, r.h), r.x, r.y, strength, soft); }
};

RgbaImage play8() {
    using namespace hallplay;
    Board b{quilt(several(piece("basebar", {490, 30, 122, 80}, true)), 320, 240, 40, 20, 5)};
    // The map of the game with its frame, at its own size.
    const RgbaImage frame = piece("mapframe", {1, 0, 157, 113});
    for (int y = map8.y; y < map8.y + map8.h; y++) for (int x = map8.x; x < map8.x + map8.w; x++) b.image[y][x] = Color(0, 0, 0, 0);
    for (int y = 0; y < 113; y++) for (int x = 0; x < 157; x++) if (const Color c = frame[y][x]; c.a) b.image[y][x] = c;
    // Sunk into the slate, as in the overview of the game.
    const RgbaImage dark = piece("parchment", {0, 60, 256, 40}, true);
    for (const Recti &f : fields8) {
        for (int y = 0; y < f.h; y++) for (int x = 0; x < f.w; x++) b.image[f.y + y][f.x + x] = dark[y][(60 + f.x / 2 + x) % 256];
        b.line({f.x, f.y, f.w, 1}, Color(0, 0, 0)); b.line({f.x, f.y + 1, f.w, 1}, Color(0, 0, 0), 0.5f); b.line({f.x, f.y, 1, f.h}, Color(0, 0, 0)); b.line({f.x + 1, f.y, 1, f.h}, Color(0, 0, 0), 0.5f);
        b.line({f.x, f.y + f.h - 1, f.w, 1}, Color(120, 134, 124)); b.line({f.x + f.w - 1, f.y, 1, f.h}, Color(120, 134, 124));
    }
    // The ledge of the bar, without the larger shields that hang from it. Smaller ones hang between the characters.
    RgbaImage ledge = piece("basebar", {30, 0, 320, 23}, true);
    for (int c : {97, 193, 291, 389}) for (int x = std::max(0, c - 19 - 30); x < std::min(320, c + 20 - 30); x++) for (int y = 14; y < 23; y++) ledge[y][x] = ledge[y][x + 45 < 320 ? x + 45 : x - 45];
    for (int y = 0; y < 13; y++) for (int x = 0; x < 320; x++) b.image[139 + y][x] = ledge[y < 2 ? 1 + y : 10 + y][x];
    b.line({0, 152, 320, 1}, Color(0, 0, 0), 0.25f); b.line({0, 153, 320, 1}, Color(0, 0, 0), 0.12f);
    RgbaImage shield = piece("basebar", {82, 19, 32, 45});
    static constexpr float OUTLINE[][2] = {{1, 3.5f}, {16, 0}, {31, 3.5f}, {28, 24}, {16, 44}, {4, 24}};
    for (int y = 0; y < 45; y++) for (int x = 0; x < 32; x++) {
        int in = 0;
        for (int s = 0; s < 16; s++) {
            const float px = x + (s % 4 + 0.5f) / 4, py = y + (s / 4 + 0.5f) / 4;
            bool inside = true;
            for (int i = 0; i < 6; i++) { const auto &p = OUTLINE[i], &q = OUTLINE[(i + 1) % 6]; inside &= (q[0] - p[0]) * (py - p[1]) - (q[1] - p[1]) * (px - p[0]) >= 0; }
            in += inside;
        }
        Color &c = shield[y][x];
        c = Color(std::min(255, c.r * 115 / 100), std::min(255, c.g * 115 / 100), std::min(255, c.b * 115 / 100), in * 255 / 16);
    }
    const RgbaImage small = fitted(shield, 17, 24);
    for (int i = 1; i < 5; i++) { b.shadow(small, 64 * i - 8, 153, 0.5f, 1); b.put(small, 64 * i - 9, 151); }
    return std::move(b.image);
}

RgbaImage play7(HallStyle style) {
    const int v = style == HALL_GOOD ? 1 : style == HALL_EVIL ? 2 : 0;
    const std::string suffix(1, "abc"[v]), side = "ib-r-" + suffix + ".pcx", mask = "ib-autmask-" + suffix;
    Board b{v ? quilt(several(piece("ib-mb-" + suffix, {0, 442, 172, 38})), 320, 240, 28, 14, 3) : quilt(several(piece(side, {52, 24, 98, 102}, true)), 320, 240, 28, 14, 3)};
    // The map: its frame with what's cut out of it.
    static constexpr int W = 128, H = 114;
    b.shadow({1, 2, W - 1, H - 1}, 0.45f, 2);
    RgbaImage frame = piece(mask, {0, 0, 172, 148});
    std::vector<uint8_t> outside(172 * 148);
    RgbaImage hole = RgbaImage::solid(Color(0, 0, 0, 0), 172, 148);
    for (int y = 0; y < 134; y++) for (int x = 0; x < 166; x++) if (!frame[y][x].a) hole[y][x] = Color(0, 0, 0);
    const RgbaImage slot = piece(side, {66, 133, 40, 14}, true); // Below it, behind the compass.
    for (int y = 0; y < 14; y++) for (int x = 0; x < 40; x++) if (Color &c = frame[133 + y][66 + x]; !c.a) c = slot[y][x];
    const RgbaImage around = fitted(frame, W, H), open = fitted(hole, W, H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        const Color c = around[y][x];
        if (open[y][x].a > 127) { b.image[y][x] = Color(0, 0, 0, 0); continue; }
        if (open[y][x].a) b.image[y][x] = mix(Color(12, 10, 10), Color(c.r, c.g, c.b), c.a / 255.0f); // Its inner edge is black.
        else if (c.a) b.dot(x, y, Color(c.r, c.g, c.b), c.a / 255.0f);
    }
    // Two windows for companions.
    static constexpr Recti WINDOWS[] = {{17, 149, 71, 79}, {18, 148, 71, 80}, {18, 149, 70, 79}};
    const RgbaImage window = fitted(piece(side, WINDOWS[v], true), 42, 54);
    for (int y : {3, 59}) { b.shadow({130, y + 2, 42, 54}, 0.45f, 2); b.put(window, 129, y); }
    // Food and gold.
    RgbaImage strip = piece(side, {3, 313, 166, 27}, true);
    for (int y = 0; y < 27; y++) for (int x = 0; x < 166; x++) { const float in = std::min({x - 2.5f, 163.5f - x, y - 0.5f}); strip[y][x].a = std::clamp(in / 3, 0.0f, 1.0f) * 255; }
    b.put(strip, 3, 114);
    // The books, and the four buttons below them.
    static constexpr Recti BOOKS[] = {{5, 341, 167, 105}, {19, 348, 138, 99}, {20, 349, 137, 98}}, PLACES[] = {{174, 0, 146, 106}, {181, 3, 130, 101}, {181, 3, 130, 101}};
    b.shadow({PLACES[v].x + 1, PLACES[v].y + 2, PLACES[v].w, PLACES[v].h}, 0.45f, 2);
    b.put(fitted(piece(side, BOOKS[v], true), PLACES[v].w, PLACES[v].h), PLACES[v].x, PLACES[v].y);
    for (int i = 0; i < 4; i++) { b.shadow({178 + i * 36, 112, 34, 27}, 0.4f, 1); b.put(piece(side, {(v ? 8 : 7) + i * 42, 449, 35, 28}, i < 3), 177 + i * 36, 110); }
    b.put(fitted(piece("ib-b-" + suffix + ".pcx", {2, 0, 464, 24}), 320, 13), 0, 141);
    return std::move(b.image);
}
} // namespace

RgbaImage ctrHallPlay(HallStyle style) {
    RgbaImage result = style == HALL_SLATE ? play8() : play7(style);
    finish(&result);
    return result;
}
