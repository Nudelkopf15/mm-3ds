#pragma once
#include <string>
#include <3ds.h>
#include <citro3d.h>
#include <cstdint>
#include "Library/Geometry/Size.h"
#include "Library/Geometry/Rect.h"
#include "Library/Image/Image.h"
#include "Library/Image/Palette.h"

class GraphicsImage;

/**
 * GPU texture. 3DS textures must have power of two sizes, so the image sits in the top left corner of a larger one, and
 * `u` & `v` convert from pixels into texture coordinates.
 */
struct CtrTexture {
    C3D_Tex tex;
    Sizei size;
    Sizei stored; // Size in the texture, differs from `size` if the image was scaled.
    size_t bytes = 0;
    GraphicsImage *owner = nullptr; // Set if the texture can be thrown away and made again.
    int lastUse = 0; // Frame number.
    int bornAt = -1; // Same, if it came late.
    uint8_t bands[8][2] = {}; // For sprites: where each eighth of the rows has something, in 16ths of the texture. There's no point in drawing what is empty.
    bool hasBands = false;
    Recti shape; // Where in it the thing is, for those that were cut out.
    int groupedAt = 0, group = 0; // While figures are put into order.
    void findBands();
    CtrTexture *below = nullptr; // Rows past the first 1024, as that's the most that the GPU can do. Only used by the cards of Arcomage.
    [[nodiscard]] float u(float x) const { return x * stored.w / (size.w * float(tex.width)); }
    [[nodiscard]] float v(float y) const { return 1.0f - y * stored.h / (size.h * float(tex.height)); }

    /** Picks the smallest suitable 16-bit format. Returns null if out of memory. Alpha of palette images: index 0 is transparent. */
    static CtrTexture *create(RgbaImageView image, const Palette *palette = nullptr);
    /** For videos, 16-bit without alpha, filtered. */
    static CtrTexture *createEmpty(int width, int height);
    /** For sprites. Scaled so that no memory is wasted on the power of two sizes, or on details that these screens can't show. */
    static CtrTexture *createSprite(GrayscaleImageView indices, const Palette &palette);
    /** From 16-bit pixels, row by row. */
    static CtrTexture *createPicture(const uint16_t *pixels, int width, int height);
    static CtrTexture *createSprite(const struct CtrDecodedSprite &sprite);
    /** For the 3D world: repeats or clamps, is filtered and has smaller versions for the distance. */
    static CtrTexture *createForWorld(RgbaImageView image, bool repeat);
    /** From palette indices, with the smaller sizes behind them. Several times as fast. Null if the size is unusual, then it takes the other one. */
    static CtrTexture *createForWorld(const uint8_t *levels, int w, int h, int count, const Palette &palette, bool repeat);
    /** Finished pictures on the card: unpacking the large ones again on every start takes seconds. Null if there is none. */
    static CtrTexture *load(const std::string &file, const std::string &key);
    static Sizei sizeOf(const std::string &file, const std::string &key);
    void save(const std::string &file, const std::string &key) const;
    static void destroy(CtrTexture *texture);
    /** Called when GPU memory has run out. Has to free some and return true, or return false if there is nothing to free. */
    static bool (*makeRoom)();
    static void (*makeAllRoom)(); // Throws away everything that the current picture doesn't need. For maps.
    /** Same as `linearAlloc`, but makes room if needed. */
    static void *allocate(size_t bytes);
    static size_t totalBytes;
    static int totalCount;
};
