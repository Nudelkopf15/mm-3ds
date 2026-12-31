#include "LodReader.h"

#include <cassert>
#include <utility>
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "Library/Compression/Compression.h"
#include "Library/Snapshots/SnapshotSerialization.h"

#include "Utility/Streams/BlobInputStream.h"
#include "Utility/Exception.h"
#include "Utility/String/Ascii.h"

#include "LodSnapshots.h"
#include "LodEnums.h"

static LodHeader parseHeader(InputStream &stream, LodVersion *version) {
    LodHeader header;
    deserialize(stream, &header, tags::via<LodHeader_MM6>);

    if (header.signature != "LOD")
        throw Exception("File '{}' is not a valid LOD: expected signature '{}', got '{}'", stream.displayPath(), "LOD", ascii::toPrintable(header.signature));

    if (!tryDeserialize(header.version, version))
        throw Exception("File '{}' is not a valid LOD: version '{}' is not recognized", stream.displayPath(), ascii::toPrintable(header.version));

    // While LOD structure itself support multiple directories, all LOD files associated with
    // vanilla MM6/7/8 games use a single directory.
    if (header.numDirectories != 1)
        throw Exception("File '{}' is not a valid LOD: expected a single directory, got '{}' directories", stream.displayPath(), header.numDirectories);

    return header;
}

static LodEntry parseDirectoryEntry(InputStream &stream, LodVersion version, size_t lodSize) {
    LodEntry result;
    deserialize(stream, &result, tags::via<LodEntry_MM6>);

    size_t expectedDataSize = result.numItems * fileEntrySize(version);
    if (result.dataSize < expectedDataSize)
        throw Exception("File '{}' is not a valid LOD: invalid root directory index size, expected at least {} bytes, got {} bytes", stream.displayPath(), expectedDataSize, result.dataSize);

    if (result.dataOffset > lodSize) // Size is not checked, some LODs have it wrong and `LodReader::open` recalculates it.
        throw Exception("File '{}' is not a valid LOD: root directory index points outside the LOD file", stream.displayPath());

    return result;
}

// Reads them one by one, right from what's in the file. Those are the first thing that the game does, and there are many.
template<class Entry, class Callback>
static void forEachFileEntry(const Blob &directory, size_t count, size_t dataSize, Callback &&callback) {
    const char *at = static_cast<const char *>(directory.data());
    if (directory.size() < count * sizeof(Entry))
        throw Exception("File '{}' is not a valid LOD: root directory index is cut off", directory.displayPath());
    for (size_t i = 0; i < count; i++, at += sizeof(Entry)) {
        Entry entry;
        memcpy(&entry, at, sizeof(Entry));
        std::string name(entry.name.data(), strnlen(entry.name.data(), entry.name.size()));
        for (char &c : name) c = ascii::toLower(c);
        if constexpr (requires { entry.numItems; })
            if (entry.numItems != 0)
                throw Exception("File '{}' is not a valid LOD: subdirectories are not supported, but '{}' is a subdirectory", directory.displayPath(), name);
        if (entry.dataOffset + size_t(entry.dataSize) > dataSize)
            throw Exception("File '{}' is not a valid LOD: entry '{}' points outside the LOD file", directory.displayPath(), name);
        callback(std::move(name), size_t(entry.dataOffset), size_t(entry.dataSize));
    }
}


LodReader::LodReader() = default;

LodReader::LodReader(const NativePath &path, LodOpenFlags openFlags) {
    open(path, openFlags);
}

LodReader::LodReader(Blob blob, LodOpenFlags openFlags) {
    open(std::move(blob), openFlags);
}

LodReader::~LodReader() {
    close();
}

void LodReader::open(const NativePath &path, LodOpenFlags openFlags) {
    open(Blob::fromFile(path), openFlags); // Blob::fromFile throws if the file doesn't exist.
}

void LodReader::open(Blob blob, LodOpenFlags openFlags) {
    close();

    size_t expectedSize = sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6); // Header + directory entry.
    if (blob.size() < expectedSize)
        throw Exception("File '{}' is not a valid LOD: expected file size at least {} bytes, got {} bytes", blob.displayPath(), expectedSize, blob.size());

    // Only look at the parts that we need, the blob might be lazily loaded.
    Blob headerBlob = blob.subBlob(0, expectedSize).withDisplayPath(blob.displayPath());
    BlobInputStream lodStream(headerBlob);
    LodVersion version = LOD_VERSION_MM6;
    LodHeader header = parseHeader(lodStream, &version);
    LodEntry rootEntry = parseDirectoryEntry(lodStream, version, blob.size());

    // LODs that come with the Russian version of MM7 are broken.
    rootEntry.dataSize = blob.size() - rootEntry.dataOffset;

    Blob dirBlob = blob.subBlob(rootEntry.dataOffset, rootEntry.numItems * fileEntrySize(version)).withDisplayPath(blob.displayPath());
    LodIndex<LodRegion> files;
    files.reserve(rootEntry.numItems);
    std::vector<std::string> directoryOrder;
    directoryOrder.reserve(rootEntry.numItems);
    auto add = [&](std::string &&name, size_t offset, size_t size) {
        LodRegion region;
        region.offset = rootEntry.dataOffset + offset;
        region.size = size;
        directoryOrder.push_back(name);

        // MM8 entries start with a 64 byte name where MM6 and MM7 have 16 bytes, cut it down so that the formats match.
        if (version == LOD_VERSION_MM8 && region.size >= 64) {
            region.offset += 64 - 16;
            region.size -= 64 - 16;
        }

        // Keeps the first of duplicate entries.
        if (!files.insert(std::move(name), region) && !(openFlags & LOD_ALLOW_DUPLICATES))
            throw Exception("File '{}' is not a valid LOD: contains duplicate entries", blob.displayPath());
    };
    if (version == LOD_VERSION_MM8)
        forEachFileEntry<LodFileEntry_MM8>(dirBlob, rootEntry.numItems, rootEntry.dataSize, add);
    else
        forEachFileEntry<LodEntry_MM6>(dirBlob, rootEntry.numItems, rootEntry.dataSize, add);

    // All good, this is a valid LOD, can update `this`.
    _lod = std::move(blob);
    _info.version = version;
    _info.description = std::move(header.description);
    _info.rootName = std::move(rootEntry.name);
    _files = std::move(files);
    _directoryOrder = std::move(directoryOrder);
}

void LodReader::close() {
    // Double-closing is OK.
    _lod = Blob();
    _info = {};
    _files = {};
    _directoryOrder = {};
}

bool LodReader::exists(std::string_view filename) const {
    assert(isOpen());

    return _files.find(filename);
}

Blob LodReader::read(std::string_view filename) const {
    assert(isOpen());

    const LodRegion *region = _files.find(filename);
    if (!region)
        throw Exception("Entry '{}' doesn't exist in LOD file '{}'", filename, _lod.displayPath());

    return _lod.subBlob(region->offset, region->size).withDisplayPath(displayPath(filename));
}

const LodReader::LodRegion *LodReader::region(std::string_view filename) const {
    return _files.find(filename);
}

std::vector<uint32_t> LodReader::sortedOffsets() {
    std::vector<LodRegion *> regions;
    regions.reserve(_files.size());
    for (auto &[_, region] : _files) regions.push_back(&region);
    std::ranges::sort(regions, {}, &LodRegion::offset);
    std::vector<uint32_t> result;
    result.reserve(regions.size());
    for (LodRegion *region : regions) {
        region->index = static_cast<int>(result.size());
        result.push_back(static_cast<uint32_t>(region->offset));
    }
    return result;
}

std::string LodReader::displayPath(std::string_view filename) const {
    return fmt::format("{}/{}", _lod.displayPath(), filename);
}

std::vector<std::string> LodReader::ls() const {
    assert(isOpen());

    std::vector<std::string> result;
    for (const auto &[name, _] : _files)
        result.push_back(name);
    std::sort(result.begin(), result.end());
    return result;
}

const std::vector<std::string> &LodReader::lsInDirectoryOrder() const {
    assert(isOpen());
    return _directoryOrder;
}

[[nodiscard]] const LodInfo &LodReader::info() const {
    assert(isOpen());

    return _info;
}

bool lod::detect(const Blob &data) {
    if (data.size() < sizeof(LodHeader_MM6) + sizeof(LodEntry_MM6)) // Header + directory entry.
        return false;

    BlobInputStream stream(data);
    LodHeader header;
    deserialize(stream, &header, tags::via<LodHeader_MM6>);

    if (header.signature != "LOD")
        return false;

    LodVersion version;
    if (!tryDeserialize(header.version, &version))
        return false;

    // While LOD structure itself support multiple directories, all LOD files associated with
    // vanilla MM6/7/8 games use a single directory.
    if (header.numDirectories != 1)
        return false;

    return true;
}
