#pragma once

#include <3ds.h>
#include <cmath>
#include <vector>

#include "Library/Geometry/BBox.h"

// Bounding boxes of an indoor map, packed for fast search. The faces themselves are large and all over the memory,
// and walking monsters ask thousands of times per picture what's near them. The boxes of a map never change.
class CtrSectors {
 public:
    struct Box {
        s16 x1, x2, y1, y2, z1, z2;
        u16 id, floor;

        [[nodiscard]] bool touches(const Box &o) const { return x1 <= o.x2 && x2 >= o.x1 && y1 <= o.y2 && y2 >= o.y1 && z1 <= o.z2 && z2 >= o.z1; }
        [[nodiscard]] bool around(int x, int y, int margin) const { return x >= x1 - margin && x <= x2 + margin && y >= y1 - margin && y <= y2 + margin; }
    };
    struct Sector {
        std::vector<Box> solid; // Floors, walls and ceilings, without portals.
        std::vector<Box> ground; // Floors, and those portals that one can fall through or walk over, `floor` for the former.
    };

    static void reset();
    static const Sector &of(int sector);
    static const std::vector<Box> &all(); // The sectors themselves.

    // For questions: Touches a box exactly if `box` does.
    static Box question(const BBoxf &box) {
        auto low = [](float f) { return s16(std::max(-32768, floorOf(f) + (float(floorOf(f)) != f))); };
        auto high = [](float f) { return s16(std::min(32767, floorOf(f))); };
        return {low(box.x1), high(box.x2), low(box.y1), high(box.y2), low(box.z1), high(box.z2), 0, 0};
    }

 private:
    static int floorOf(float f) { int i = int(f); return i - (float(i) > f); }
    static void update();
};
