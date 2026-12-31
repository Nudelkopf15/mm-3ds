#pragma once

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include <string>
#include <memory>
#include <optional>

#include "Engine/Graphics/Renderer/TextureRenderId.h"

#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"
#include "Library/Image/Palette.h"

class ImageLoader;

class GraphicsImage {
 public:
    static GraphicsImage *Create(RgbaImage image);
    /** Ours: an image whose texture has `scale` pixels per logical pixel. */
    static GraphicsImage *Create(RgbaImage image, int scale);
    static GraphicsImage *Create(int width, int height);
    static GraphicsImage *Create(Sizei size);
    static GraphicsImage *Create(std::unique_ptr<ImageLoader> loader);

    int width();
    int height();
    Sizei size();

    RgbaImage &rgba();
    int scale() const { return _scale; }  // Texture pixels per logical pixel.

    const std::string &name();

    void release(); // TODO(captainurist): drop

    [[nodiscard]] TextureRenderId renderId();
    void releaseRenderId();
    bool hasTexture() const { return _renderId && _renderId.value() != 0; }

    /** @return Whether `rgba` can load the pixels again. */
    bool isReloadable() const { return !!_loader; }

    /** @return Palette indices, empty if the image doesn't use a palette. */
    GrayscaleImage loadIndices() const;

    /** @return See `ImageLoader`. */
    lod::LodLevels loadLevels();
    const LodReader::LodRegion *levelsRegion() const;
    void finishLevels(lod::LodLevels *levels);

    /** Frees the pixels if they can be loaded again. `rgba` does so when it's called the next time. */
    void dropPixels() {
        if (_loader)
            _rgba.reset();
    }

    /** Frees the pixels of an image that was made from pixels, once it has a texture. Only for images whose `rgba` nobody needs. */
    void keepTextureOnly() {
        _textureOnly = true; // If there's no memory for the texture yet, `renderId` does it later.
        if (_renderId && _renderId.value() != 0)
            _rgba.reset();
    }

 private:
    GraphicsImage();
    ~GraphicsImage(); // Call Release() instead.

 private:
    std::string _name;
    std::unique_ptr<ImageLoader> _loader;
    std::optional<Sizei> _size; // From the loader's loadSize() or from the loaded image, whichever comes first.
    std::optional<RgbaImage> _rgba;
    TextureRenderId _renderId;
    bool _textureOnly = false;
    int _retryIn = 0; // Requests until `renderId` tries again, if there was no memory.
    int _scale = 1;
};

struct GraphicsImageDeleter {
    void operator()(GraphicsImage *image) const {
        image->release();
    }
};

using GraphicsImagePtr = std::unique_ptr<GraphicsImage, GraphicsImageDeleter>;
