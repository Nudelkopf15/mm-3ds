#pragma once

#include <string_view>

#include "Utility/Memory/Blob.h"

#include "Library/Image/Palette.h"
#include "Library/Lod/LodReader.h"

/**
 * This class provides access to everything in `/data` folder.
 */
class ResourceManager {
 public:
    ResourceManager();
    ~ResourceManager();

    void open();

    Blob eventsData(std::string_view filename);
    Blob eventsText(std::string_view filename) { return eventsData(filename); }

    /** @return Where in `sprites.lod` a sprite is, or null if there is no such sprite. */
    const LodReader::LodRegion *spriteRegion(std::string_view filename) const;
    /** @return A palette of bitmaps.lod, or a gray one. */
    Palette palette(int id) const;

 private:
    LodReader _eventsLodReader;
};
