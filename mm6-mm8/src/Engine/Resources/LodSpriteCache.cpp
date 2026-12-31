#include "LodSpriteCache.h"

#include <vector>
#include <utility>
#include <string>

#include "Engine/AssetsManager.h" // TODO(captainurist): dependency doesn't belong here

#include "Library/LodFormats/LodFormats.h"

#include "Utility/String/Ascii.h"
#include "Utility/MapAccess.h"
#include "Library/Logger/Logger.h"

#include "../../../port/src/CtrDisk.h"
#include "../../../port/src/CtrSprites.h"

void ctrMissing(const char *kind, const std::string &name); // In CtrDisk.cpp.
LodSpriteCache *pSprites_LOD = nullptr;
LodSpriteCache *pSprites_LOD_mm6 = nullptr;
LodSpriteCache *pSprites_LOD_mm8 = nullptr;

LodSpriteCache::LodSpriteCache() = default;

LodSpriteCache::~LodSpriteCache() {
    for (auto &[_, sprite] : _spriteByName)
        sprite.Release();
}

bool LodSpriteCache::open(Blob blob) {
    _reader.open(std::move(blob));
    std::string path = _reader.displayPath("");
    path.pop_back(); // The slash.
    if (ctrSprites::open(path))
        ctrSprites::findSizes(_reader.sortedOffsets(), ctrPath("spritesizes.bin"), _reader.archiveSize());
    else
        MM_WARNING("Sprites can't be read in the background.");
    return true;
}

void LodSpriteCache::reserveLoadedSprites() {  // final init
    _reservedCount = _spritesInOrder.size();
}

void LodSpriteCache::releaseUnreserved() {
    while (_spritesInOrder.size() > _reservedCount) {
        const std::string &name = _spritesInOrder.back();
        _spriteByName[name].Release();
        _spriteByName.erase(name);
        _spritesInOrder.pop_back();
    }
}

Sprite *LodSpriteCache::loadSprite(std::string_view pContainerName) {
    std::string name = ascii::toLower(pContainerName);

    Sprite *result = valuePtr(_spriteByName, name);
    if (result)
        return result;

    if (!_reader.exists(name)) {
        ctrMissing("Figur", name);
        return nullptr;
    }

    Sizei size = this->size(name);

    Sprite &sprite = _spriteByName[name];
    sprite.pName = pContainerName;
    sprite.uWidth = size.w;
    sprite.uHeight = size.h;
    sprite.texture = assets->getSprite(pContainerName); // TODO(captainurist): very weird dependency here.
    _spritesInOrder.push_back(name);
    return &sprite;
}

Sizei LodSpriteCache::size(std::string_view name) const {
    const LodReader::LodRegion *region = _reader.region(name);
    if (!region)
        return {};
    if (const auto *sizes = ctrSprites::sizes()) // Reading 40 headers for every new animation would take a while.
        return {(*sizes)[region->index].width, (*sizes)[region->index].height};
    return lod::decodeSpriteSize(_reader.read(name));
}

Blob LodSpriteCache::read(std::string_view pContainer) const {
    return _reader.read(pContainer);
}
