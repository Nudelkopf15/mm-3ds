// The pages of the bottom screen are made of the stone that MM7 has for its windows. MM6 and MM8 get the same from their own pictures:
// what MM7 calls "leather" and "loadsave", with everything at the same places.
#include <algorithm>
#include <memory>
#include <string>
#include "CtrStone.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/ImageLoader.h"
#include "Utility/GameVariant.h"

namespace {
Color shade(Color c, int by) { return Color(std::clamp(c.r + by, 0, 255), std::clamp(c.g + by, 0, 255), std::clamp(c.b + by, 0, 255)); }

/** Fills an area with a piece of a picture. Every other one is mirrored, so there are no seams. */
void tile(RgbaImage &to, const Recti &r, const RgbaImage &from, const Recti &piece, int by = 0) {
    for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
        int u = x % (2 * piece.w), v = y % (2 * piece.h);
        if (u >= piece.w) u = 2 * piece.w - 1 - u;
        if (v >= piece.h) v = 2 * piece.h - 1 - v;
        to[r.y + y][r.x + x] = shade(from[piece.y + v][piece.x + u], by);
    }
}

void raise(RgbaImage &to, const Recti &r, int width, int light, int dark) { // Bright from the upper left, dark at the lower right.
    for (int i = 0; i < width; i++) {
        for (int x = i; x < r.w - i; x++) { Color &a = to[r.y + i][r.x + x], &b = to[r.y + r.h - 1 - i][r.x + x]; a = shade(a, light); b = shade(b, -dark); }
        for (int y = i + 1; y < r.h - 1 - i; y++) { Color &a = to[r.y + y][r.x + i], &b = to[r.y + y][r.x + r.w - 1 - i]; a = shade(a, light); b = shade(b, -dark); }
    }
}

} // namespace

// Fills a picture with overlapping pieces from random places of another one, which fade into each other: neither seams nor a pattern.
void ctrQuilt(RgbaImage &to, const RgbaImage &from, const Recti &source, Sizei piece, int overlap) {
    unsigned seed = 12345;
    auto random = [&](int n) { seed = seed * 1103515245 + 12345; return n > 1 ? int(seed >> 16) % n : 0; };
    for (int py = 0; py < int(to.height()); py += piece.h - overlap) for (int px = 0; px < int(to.width()); px += piece.w - overlap) {
        const int u = source.x + random(source.w - piece.w + 1), v = source.y + random(source.h - piece.h + 1);
        for (int y = 0; y < piece.h && py + y < int(to.height()); y++) for (int x = 0; x < piece.w && px + x < int(to.width()); x++) {
            const int ax = px && x < overlap ? (x + 1) * 256 / (overlap + 1) : 256, ay = py && y < overlap ? (y + 1) * 256 / (overlap + 1) : 256, a = ax * ay >> 8;
            Color &c = to[py + y][px + x]; const Color n = from[v + y][u + x];
            c = Color(c.r + ((n.r - c.r) * a >> 8), c.g + ((n.g - c.g) * a >> 8), c.b + ((n.b - c.b) * a >> 8));
        }
    }
}

namespace {
class StoneLoader : public ImageLoader {
 public:
    explicit StoneLoader(bool frame) : _frame(frame) { resource_name = frame ? "ctr-frame" : "ctr-stone"; }
    virtual Sizei loadSize() override { return _frame ? Sizei(460, 344) : Sizei(480, 344); }
    virtual bool Load(RgbaImage *image) override {
        GraphicsImage *makeme = assets->getImage_PCXFromIconsLOD("makeme.pcx");
        const RgbaImage &source = makeme->rgba();
        const Recti stone = isMm6() ? Recti(170, 126, 144, 228) : Recti(226, 221, 204, 186), slab = isMm6() ? Recti(84, 26, 60, 66) : Recti(72, 214, 118, 32);
        *image = RgbaImage::uninitialized(loadSize().w, loadSize().h);
        if (isMm6()) { // It has some stone of its own for windows.
            GraphicsImage *leather = assets->getImage_Solid("leather");
            tile(*image, Recti({}, loadSize()), leather->rgba(), Recti(0, 0, leather->width(), leather->height()), 0);
            leather->dropPixels();
        } else ctrQuilt(*image, source, Recti(4, 437, 632, 41), Sizei(60, 41), 14); // The green stone that its bars are made of.
        if (_frame) {
            raise(*image, Recti({}, loadSize()), 3, 70, 30);
            tile(*image, {240, 296, 98, 36}, source, slab, isMm6() ? -20 : 14);
            raise(*image, {240, 296, 98, 36}, 2, 60, 60);
            GraphicsImage *title = assets->getImage_PCXFromIconsLOD("title.pcx");
            const RgbaImage &painting = title->rgba();
            const Recti from = isMm6() ? Recti(4, 14, 416, 108) : Recti(40, 26, 566, 147), to(16, 14, 430, 112);
            for (int y = 0; y < to.h; y++) for (int x = 0; x < to.w; x++) (*image)[to.y + y][to.x + x] = painting[from.y + y * from.h / to.h][from.x + x * from.w / to.w];
            title->dropPixels();
        }
        makeme->dropPixels();
        return true;
    }

 private:
    bool _frame;
};
} // namespace

GraphicsImage *ctrStone(bool frame) {
    static GraphicsImage *images[2] = {};
    if (!images[frame]) images[frame] = GraphicsImage::Create(std::make_unique<StoneLoader>(frame));
    return images[frame];
}
