#include "LodTextureCache.h"

#include <memory>
#include <utility>
#include <string>

#include "Library/LodFormats/LodFormats.h"

#include "Utility/String/Ascii.h"
#include "Utility/MapAccess.h"

void ctrMissing(const char *kind, const std::string &name); // In CtrDisk.cpp.
LodTextureCache *pIcons_LOD = nullptr;
LodTextureCache *pIcons_LOD_mm6 = nullptr;
LodTextureCache *pIcons_LOD_mm8 = nullptr;

LodTextureCache *pBitmaps_LOD = nullptr;
LodTextureCache *pBitmaps_LOD_mm6 = nullptr;
LodTextureCache *pBitmaps_LOD_mm8 = nullptr;

/** The Temple of the Moon in MM6 asks for "drttyl", which is a typo. */
static std::string realName(std::string_view name) {
    std::string result = ascii::toLower(name);
    return result == "drttyl" ? "dirttyl" : result;
}

LodTextureCache::LodTextureCache() = default;
LodTextureCache::~LodTextureCache() = default;

void LodTextureCache::open(Blob blob) {
    _reader.open(std::move(blob));
}

void LodTextureCache::openOverride(Blob blob) {
    _overrideReader = std::make_unique<LodReader>();
    _overrideReader->open(std::move(blob));
}

const LodReader &LodTextureCache::readerFor(std::string_view pContainer) const {
    return _overrideReader && _overrideReader->exists(pContainer) ? *_overrideReader : _reader;
}

void LodTextureCache::reserveLoadedTextures() {}

void LodTextureCache::releaseUnreserved() {
    for (auto &entry : _last) entry = {};
}

LodImage *LodTextureCache::loadTexture(std::string_view pContainer, bool useDummyOnError) {
    std::string name = realName(pContainer);

    for (auto &[known, image] : _last)
        if (image && known == name)
            return image.get();

    auto image = std::make_unique<LodImage>();
    if (LoadTextureFromLOD(image.get(), name)) {
        auto &entry = _last[_next++ % KEPT];
        entry = {name, std::move(image)};
        return entry.second.get();
    }

    ctrMissing("Bild", name);
    return useDummyOnError ? loadTexture("pending", false) : nullptr;
}

lod::LodLevels LodTextureCache::levels(std::string_view pContainer) const {
    std::string name = realName(pContainer);
    const LodReader &reader = readerFor(name);
    return reader.exists(name) ? lod::decodeImageLevels(reader.read(name)) : lod::LodLevels();
}

const LodReader::LodRegion *LodTextureCache::region(std::string_view pContainer) const {
    const std::string name = realName(pContainer);
    return &readerFor(name) == &_reader ? _reader.region(name) : nullptr;
}

std::string LodTextureCache::path() const {
    std::string result = _reader.displayPath("");
    result.pop_back(); // The slash.
    return result;
}

Sizei LodTextureCache::textureSize(std::string_view pContainer) const {
    std::string name = realName(pContainer);
    if (!readerFor(name).exists(name))
        ctrMissing("Bild", name);
    for (const char *wanted : {name.c_str(), "pending"})
        if (const LodReader &reader = readerFor(wanted); reader.exists(wanted))
            return lod::decodeImageSize(reader.read(wanted));
    return {};
}

Blob LodTextureCache::LoadCompressedTexture(std::string_view pContainer) {
    return lod::decodeMaybeCompressed(readerFor(pContainer).read(pContainer));
}

Blob LodTextureCache::beginningOf(std::string_view pContainer) {
    return lod::decodeBeginning(readerFor(pContainer).read(pContainer), 128);
}

Blob LodTextureCache::read(std::string_view pContainer) {
    return readerFor(pContainer).read(pContainer);
}

bool LodTextureCache::LoadTextureFromLOD(LodImage *pOutTex, std::string_view pContainer) {
    const LodReader &reader = readerFor(pContainer);
    if (!reader.exists(pContainer))
        return false;

    *pOutTex = lod::decodeImage(reader.read(pContainer));
    return true;
}
