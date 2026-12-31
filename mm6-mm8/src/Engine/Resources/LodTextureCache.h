#pragma once

#include "Library/LodFormats/LodFormats.h"
#include <array>
#include <string>
#include <utility>
#include <memory>
#include <unordered_map>
#include <vector>

#include "Library/Geometry/Size.h"
#include "Library/Lod/LodReader.h"
#include "Library/LodFormats/LodImage.h"

#include "Utility/Memory/Blob.h"

struct LodImage;
class LodReader;

class LodTextureCache {
 public:
    LodTextureCache();
    ~LodTextureCache();

    void open(Blob blob);

    /**
     * Adds a LOD that is looked into before the one passed to `open`.
     *
     * @param blob                      Contents of the LOD file, e.g. the language LOD of MM8.
     */
    void openOverride(Blob blob);

    void reserveLoadedTextures();
    void releaseUnreserved();

    LodImage *loadTexture(std::string_view pContainer, bool useDummyOnError = true);

    /** @return Size of a texture, without unpacking it. */
    Sizei textureSize(std::string_view pContainer) const;
    /** @return Palette indices in all sizes, see `lod::decodeImageLevels`. */
    lod::LodLevels levels(std::string_view pContainer) const;
    /** @return Where it is in the file, or null if it is in the other one. */
    const LodReader::LodRegion *region(std::string_view pContainer) const;
    std::string path() const;
    Blob beginningOf(std::string_view pContainer); // Enough for the header of a picture.
    size_t archiveSize() const { return _reader.archiveSize(); }

    Blob LoadCompressedTexture(std::string_view pContainer); // TODO(captainurist): doesn't belong here.
    Blob read(std::string_view pContainer); // TODO(captainurist): doesn't belong here.

 private:
    bool LoadTextureFromLOD(LodImage *pOutTex, std::string_view pContainer);
    const LodReader &readerFor(std::string_view pContainer) const;

 private:
    LodReader _reader;
    std::unique_ptr<LodReader> _overrideReader;
    // Only the last ones, the images of the engine load their pixels again if they have to.
    static constexpr size_t KEPT = 4;
    std::array<std::pair<std::string, std::unique_ptr<LodImage>>, KEPT> _last;
    size_t _next = 0;
};

extern LodTextureCache *pIcons_LOD;
extern LodTextureCache *pIcons_LOD_mm6;
extern LodTextureCache *pIcons_LOD_mm8;

extern LodTextureCache *pBitmaps_LOD;
extern LodTextureCache *pBitmaps_LOD_mm6;
extern LodTextureCache *pBitmaps_LOD_mm8;
