#include "CtrSectors.h"

#include "Engine/Graphics/Indoor.h"

static std::vector<CtrSectors::Sector> sectors;
static std::vector<CtrSectors::Box> boxes;
static const void *madeFor = nullptr; static size_t madeSize = 0;

static CtrSectors::Box pack(const BBoxf &b, int id, bool floor) { return {s16(b.x1), s16(b.x2), s16(b.y1), s16(b.y2), s16(b.z1), s16(b.z2), u16(id), floor}; }

void CtrSectors::reset() { sectors.clear(); boxes.clear(); madeFor = nullptr; }

void CtrSectors::update() {
    if (madeFor == pIndoor->faces.data() && madeSize == pIndoor->faces.size() && sectors.size() == pIndoor->sectors.size()) return;
    sectors.clear(); boxes.clear();
    sectors.resize(pIndoor->sectors.size());
    for (size_t i = 0; i < sectors.size(); i++) {
        const BLVSector &from = pIndoor->sectors[i]; Sector &to = sectors[i];
        boxes.push_back(pack(from.boundingBox, i, false));
        to.solid.reserve(from.floorIds.size() + from.wallIds.size() + from.ceilingIds.size());
        for (const auto &ids : {from.floorIds, from.wallIds, from.ceilingIds})
            for (int id : ids) if (const BLVFace &face = pIndoor->faces[id]; !face.isPortal()) to.solid.push_back(pack(face.boundingBox, id, false));
        for (int id : from.floorIds) to.ground.push_back(pack(pIndoor->faces[id].boundingBox, id, true));
        for (int id : from.portalIds) if (const BLVFace &face = pIndoor->faces[id]; face.polygonType == POLYGON_Floor || face.polygonType == POLYGON_InBetweenFloorAndWall) to.ground.push_back(pack(face.boundingBox, id, false));
    }
    madeFor = pIndoor->faces.data(); madeSize = pIndoor->faces.size();
}

const CtrSectors::Sector &CtrSectors::of(int sector) { update(); return sectors[sector]; }
const std::vector<CtrSectors::Box> &CtrSectors::all() { update(); return boxes; }
