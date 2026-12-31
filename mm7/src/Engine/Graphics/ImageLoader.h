#pragma once

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include <string>
#include <string_view>

#include "Library/Geometry/Size.h"
#include "Library/Image/Image.h"

class ResourceManager;

class ImageLoader {
 public:
    ImageLoader(ResourceManager *resources, std::string_view name) : _resources(resources), _name(name) {}
    virtual ~ImageLoader() = default;

    const std::string &name() const { return _name; }

    /**
     * @return                          Loaded image, or an empty image if loading failed.
     */
    virtual RgbaImage loadRgba() = 0;

    /**
     * @return                          Size of the image `loadRgba()` returns, read without loading it. Empty exactly
     *                                  when `loadRgba()` fails.
     */
    virtual Sizei loadSize() = 0;
    /** @return Palette indices, empty if the image doesn't use a palette. */
    virtual GrayscaleImage loadIndices() { return {}; }
    /** For the world: palette indices in all sizes, and the final colors. No pixels if some of it is see-through, or if it comes from somewhere else. */
    virtual lod::LodLevels loadLevels() { return {}; }
    /** Where `loadLevels` reads it, for doing that in the background. Null if it can't. */
    virtual const LodReader::LodRegion *levelsRegion() { return nullptr; }
    /** What is left to do then: the final colors, or no pixels if some of it is see-through. */
    virtual void finishLevels(lod::LodLevels *) {}

 protected:
    ResourceManager *resources() const { return _resources; }

 private:
    ResourceManager *_resources;
    std::string _name;
};

class Icon_LOD_Loader : public ImageLoader {
 public:
    using ImageLoader::ImageLoader;

    virtual RgbaImage loadRgba() override;
    virtual Sizei loadSize() override;
};

class Buff_LOD_Loader : public ImageLoader {
 public:
    using ImageLoader::ImageLoader;

    virtual RgbaImage loadRgba() override;
    virtual Sizei loadSize() override;
};

class Bitmaps_LOD_Loader : public ImageLoader {
 public:
    using ImageLoader::ImageLoader;

    virtual RgbaImage loadRgba() override;
    virtual Sizei loadSize() override;
    virtual lod::LodLevels loadLevels() override;
    virtual const LodReader::LodRegion *levelsRegion() override;
    virtual void finishLevels(lod::LodLevels *levels) override;
};

class Bitmaps_GEN_Loader : public ImageLoader {
 public:
    using ImageLoader::ImageLoader;

    virtual RgbaImage loadRgba() override;
    virtual Sizei loadSize() override;
};

class Sprites_LOD_Loader : public ImageLoader {
 public:
    using ImageLoader::ImageLoader;

    virtual RgbaImage loadRgba() override;
    virtual Sizei loadSize() override;
    virtual GrayscaleImage loadIndices() override;
};
