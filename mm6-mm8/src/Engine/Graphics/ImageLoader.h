#pragma once

#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodFormats.h"
#include <string>
#include <functional>

#include "Library/Color/Color.h"
#include "Library/Image/Image.h"

class LodSpriteCache;
class LodTextureCache;
class LodReader;

class ImageLoader {
 public:
    virtual ~ImageLoader() = default;
    const std::string &GetResourceName() const { return this->resource_name; }

    virtual bool Load(RgbaImage *rgbaImage) = 0;

    /** @return Size of what `Load` makes. Without unpacking it, if possible. */
    virtual Sizei loadSize() { RgbaImage image; Load(&image); return image.size(); }
    /** @return Palette indices, empty if the image doesn't use a palette. */
    virtual GrayscaleImage loadIndices() { return {}; }
    /** For the world: palette indices in all sizes, and the final colors. No pixels if some of it is see-through, or if it comes from somewhere else. */
    virtual lod::LodLevels loadLevels() { return {}; }
    /** Where `loadLevels` reads it, for doing that in the background. Null if it can't. */
    virtual const LodReader::LodRegion *levelsRegion() { return nullptr; }
    /** What is left to do then: the final colors, or no pixels if some of it is see-through. */
    virtual void finishLevels(lod::LodLevels *) {}
    /**
     * For pictures that are too large to be unpacked in one piece.
     *
     * @param part                      Called with at most 1024 lines at a time, from top to bottom.
     * @return                          Whether this picture is one of them.
     */
    virtual bool loadInParts(const std::function<void(RgbaImageView lines)> &) { return false; }
    int scale() const { return _scale; }
    /** Ours: the texture holds palette indices, not colours (sprites), its transparent texels must stay as they are. */
    virtual bool paletted() const { return false; }

 protected:
    std::string resource_name;
    int _scale = 1;  // Ours: texture pixels per logical pixel, 2 for HD replacements and scaled sprites.
};

class Paletted_Img_Loader : public ImageLoader {
 public:
    inline Paletted_Img_Loader(LodTextureCache *lod, std::string_view filename) {
        this->resource_name = filename;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual Sizei loadSize() override;

 protected:
    LodTextureCache *lod = nullptr;
};

class ColorKey_LOD_Loader : public ImageLoader {
 public:
    inline ColorKey_LOD_Loader(LodTextureCache *lod, std::string_view filename, Color colorkey) {
        this->resource_name = filename;
        this->colorkey = colorkey;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual Sizei loadSize() override;

 protected:
    Color colorkey;
    LodTextureCache *lod = nullptr;
};

class Image16bit_LOD_Loader : public ImageLoader {
 public:
    /**
     * @param allowHd                   Ours: whether an HD replacement may be used. Minimaps are read pixel by pixel
     *                                  at their original size, they keep it.
     */
    inline Image16bit_LOD_Loader(LodTextureCache *lod, std::string_view filename, bool allowHd = true) {
        this->resource_name = filename;
        this->lod = lod;
        this->allowHd = allowHd;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual Sizei loadSize() override;

 protected:
    LodTextureCache *lod = nullptr;
    bool allowHd = true;
};

class Alpha_LOD_Loader : public ImageLoader {
 public:
    inline Alpha_LOD_Loader(LodTextureCache *lod, std::string_view filename) {
        this->resource_name = filename;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual Sizei loadSize() override;

 protected:
    LodTextureCache *lod = nullptr;
};

class Buff_LOD_Loader : public ImageLoader {
 public:
    inline Buff_LOD_Loader(LodTextureCache *lod, std::string_view filename) {
        this->resource_name = filename;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;

 protected:
    LodTextureCache *lod = nullptr;
};

class PCX_Loader : public ImageLoader {
 protected:
    bool InternalLoad(const Blob &data, RgbaImage *rgbaImage);
};

class PCX_LOD_Raw_Loader : public PCX_Loader {
 public:
    inline PCX_LOD_Raw_Loader(LodReader *lod, std::string_view filename) {
        this->resource_name = filename;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;

 protected:
    LodReader *lod = nullptr;
};

class PCX_LOD_Compressed_Loader : public PCX_Loader {
 public:
    // TODO(captainurist): this is the next level of ugly, redo.
    template<class Lod>
    inline PCX_LOD_Compressed_Loader(Lod *lod, std::string_view filename, Color colorkey) {
        this->colorkey = colorkey;
        resource_name = filename;
        blob_func = [this, lod] {
            return lod->LoadCompressedTexture(resource_name);
        };
        begin_func = [this, lod] {
            return lod->beginningOf(resource_name);
        };
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual bool loadInParts(const std::function<void(RgbaImageView lines)> &part) override;
    virtual Sizei loadSize() override;

 protected:
    std::function<Blob()> blob_func, begin_func;
    Color colorkey;
};

class Bitmaps_LOD_Loader : public ImageLoader {
 public:
    inline Bitmaps_LOD_Loader(LodTextureCache *lod, std::string_view filename) {
        this->resource_name = filename;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual Sizei loadSize() override;
    virtual lod::LodLevels loadLevels() override;
    virtual const LodReader::LodRegion *levelsRegion() override;
    virtual void finishLevels(lod::LodLevels *levels) override;

 protected:
    LodTextureCache *lod = nullptr;
};

class Bitmaps_GEN_Loader : public ImageLoader {
 public:
    explicit inline Bitmaps_GEN_Loader(std::string_view filename) {
        this->resource_name = filename;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
};

class Sprites_LOD_Loader : public ImageLoader {
 public:
    inline Sprites_LOD_Loader(LodSpriteCache *lod, std::string_view filename) {
        this->resource_name = filename;
        this->lod = lod;
    }

    virtual bool Load(RgbaImage *rgbaImage) override;
    virtual Sizei loadSize() override;
    virtual GrayscaleImage loadIndices() override;
    virtual bool paletted() const override { return true; }

 protected:
    LodSpriteCache *lod = nullptr;
};
