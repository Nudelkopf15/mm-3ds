#include "CtrSprites.h"
#include <utility>
#include <algorithm>
#include <cstring>
#include <deque>
#include <libdeflate.h>

namespace {
/** Direct access to a file. Every thread needs its own. */
struct File {
    Handle handle = 0;
    bool open(const std::string &path) {
        std::string p = path;
        if (size_t colon = p.find(":/"); colon != std::string::npos) p = p.substr(colon + 1);
        FS_Archive archive;
        if (R_FAILED(FSUSER_OpenArchive(&archive, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, "")))) return false;
        std::vector<u16> wide(p.size() + 1);
        for (size_t i = 0; i < p.size(); i++) wide[i] = u8(p[i]);
        FS_Path name = {PATH_UTF16, u32(wide.size() * 2), wide.data()};
        Result result = FSUSER_OpenFile(&handle, archive, name, FS_OPEN_READ, 0);
        FSUSER_CloseArchive(archive);
        if (R_FAILED(result)) handle = 0;
        return handle != 0;
    }
    bool read(uint32_t offset, void *to, uint32_t size) {
        u32 count = 0;
        return handle && R_SUCCEEDED(FSFILE_Read(handle, &count, offset, to, size)) && count == size;
    }
    void close() { if (handle) FSFILE_Close(handle); handle = 0; }
};

struct Header { char name[12]; uint32_t dataSize; uint16_t width, height, palette, unknown, emptyLines, flags; uint32_t unpackedSize; };
struct Line { int16_t begin, end; uint32_t offset; };
static_assert(sizeof(Header) == 32 && sizeof(Line) == 8);

// Without the checksum, that would take as long as a fifth of the rest.
libdeflate_result unpack(libdeflate_decompressor *inflater, const uint8_t *from, size_t size, void *to, size_t toSize, size_t *got) {
    if (size < 6 || (from[0] & 15) != 8 || (from[0] << 8 | from[1]) % 31 || from[1] & 32) return LIBDEFLATE_BAD_DATA;
    return libdeflate_deflate_decompress(inflater, from + 2, size - 2, to, toSize, got);
}

struct Decoder {
    File file;
    libdeflate_decompressor *inflater = nullptr;
    std::vector<uint8_t> packed, unpacked; // Kept, as allocating memory takes time, too.

    CtrDecodedSprite decode(CtrSpriteRegion region, const uint16_t *colors) {
        CtrDecodedSprite result;
        if (region.size < sizeof(Header) || region.size > 4 * 1024 * 1024) return result;
        if (packed.size() < region.size) packed.resize(region.size);
        if (!file.read(region.offset, packed.data(), region.size)) return result;
        Header header;
        memcpy(&header, packed.data(), sizeof(header));
        int w = header.width, h = header.height;
        size_t before = sizeof(Header) + h * sizeof(Line);
        if (!w || !h || w > 2048 || h > 2048 || before + header.dataSize > region.size) return result;
        const Line *lines = reinterpret_cast<const Line *>(packed.data() + sizeof(Header));
        const uint8_t *data = packed.data() + before;
        size_t size = header.dataSize;
        if (header.unpackedSize) {
            if (header.unpackedSize > 4 * 1024 * 1024) return result;
            if (unpacked.size() < header.unpackedSize) unpacked.resize(header.unpackedSize);
            if (!inflater) inflater = libdeflate_alloc_decompressor();
            size_t got = 0;
            if (!inflater || unpack(inflater, data, size, unpacked.data(), header.unpackedSize, &got) != LIBDEFLATE_SUCCESS || got != header.unpackedSize) return result;
            data = unpacked.data();
            size = got;
        }

        auto fit = [](int size) { int r = 8; while (r * 1.45f < size && r < 128) r *= 2; return size > 340 ? 256 : r; };
        int tw = fit(w), th = fit(h);
        result.pixels.reset(new (std::nothrow) uint16_t[size_t(tw) * th]);
        if (!result.pixels) return result;
        result.width = w; result.height = h; result.storedWidth = tw; result.storedHeight = th;

        uint16_t left[256], right[256]; // Two samples per pixel.
        for (int x = 0; x < tw; x++) { left[x] = (4 * x + 1) * w / (4 * tw); right[x] = (4 * x + 3) * w / (4 * tw); }
        static uint8_t rows[2][2][2048 + 4]; // One pair for each thread.
        uint8_t *a = rows[this != first][0], *b = rows[this != first][1];
        auto row = [&](int y, uint8_t *to, int &lo, int &hi) { // Outside of the line, everything is transparent.
            Line line = lines[y];
            memset(to, 0, w);
            if (line.begin < 0 || line.end > w || line.begin >= line.end || line.offset > size || line.offset + line.end - line.begin > size) return;
            memcpy(to + line.begin, data + line.offset, line.end - line.begin);
            lo = std::min<int>(lo, line.begin); hi = std::max<int>(hi, line.end);
        };
        static constexpr uint8_t order[8] = {0, 1, 4, 5, 16, 17, 20, 21};
        memset(result.pixels.get(), 0, size_t(tw) * th * 2);
        for (int y = 0; y < th; y++) {
            int lo = w, hi = 0;
            row((4 * y + 1) * h / (4 * th), a, lo, hi);
            row((4 * y + 3) * h / (4 * th), b, lo, hi);
            if (lo >= hi) continue;
            int from = std::max(0, lo * tw / w - 1) & ~7, to = std::min(tw, (hi * tw / w + 9) & ~7);
            uint16_t *out = result.pixels.get() + (y & ~7) * tw + order[y & 7] * 2 + from * 8;
            for (int tx = from; tx < to; tx += 8, out += 64) for (int x = 0; x < 8; x++) {
                unsigned p = a[left[tx + x]], q = b[right[tx + x]];
                if (!(p | q)) continue;
                uint32_t c = colors[p], d = colors[q];
                if (!p) c = d;
                else if (q) c = (c & d) + (((c ^ d) & 0xF7BC) >> 1); // The average of all channels at once.
                out[order[x]] = c;
            }
        }
        return result;
    }
    void close() { file.close(); if (inflater) libdeflate_free_decompressor(inflater); inflater = nullptr; }
    static Decoder *first;
};
Decoder mainDecoder, threadDecoder;
Decoder *Decoder::first = &mainDecoder;

struct Request { int id; CtrSpriteRegion region; const CtrSpriteColors *colors; };

LightLock lock;
LightEvent wake;
Thread thread = nullptr;
volatile bool stop = false;
bool picturesOpen = false; // The thread can also be there just for the music.
std::deque<Request> urgentRequests, requests;
std::vector<ctrSprites::Result> done;
struct PictureRequest { int id; CtrSpriteRegion region; };
std::deque<PictureRequest> pictureRequests;
std::vector<ctrSprites::Picture> picturesDone;
File pictureFile;
int nextId = 1;

std::vector<uint32_t> sizeOffsets;
size_t sizeCount = 0; // Found so far.
std::vector<ctrSprites::Size> allSizes;
volatile bool sizesReady = false, sizesWanted = false;
std::string sizesPath;
uint32_t sizesArchive = 0;
struct SizesHeader { char magic[4]; uint32_t archive, count; };

void findSome() { // Headers are all over the archive, so this takes some seconds. In small steps, to not be in the way of anything else.
    for (int i = 0; i < 8 && sizeCount < sizeOffsets.size(); i++, sizeCount++) {
        Header header = {};
        if (!threadDecoder.file.read(sizeOffsets[sizeCount], &header, sizeof(header))) { sizesWanted = false; return; }
        allSizes[sizeCount] = {header.width, header.height};
    }
    if (sizeCount < sizeOffsets.size()) return;
    sizesWanted = false;
    sizesReady = true;
    if (FILE *file = fopen(sizesPath.c_str(), "wb")) {
        SizesHeader header = {{'S', 'I', 'Z', '1'}, sizesArchive, u32(allSizes.size())};
        bool ok = fwrite(&header, sizeof(header), 1, file) == 1 && fwrite(allSizes.data(), sizeof(allSizes[0]), allSizes.size(), file) == allSizes.size();
        fclose(file);
        if (!ok) remove(sizesPath.c_str());
    }
}

struct PictureHeader { char name[16]; uint32_t firstSize, dataSize; uint16_t width, height; int16_t unknown[6]; uint32_t unpackedSize, flags; };
static_assert(sizeof(PictureHeader) == 48);

ctrSprites::Picture unpackPicture(CtrSpriteRegion region) {
    ctrSprites::Picture result;
    std::vector<uint8_t> &packed = threadDecoder.packed;
    if (region.size < sizeof(PictureHeader) + 768 || region.size > 1024 * 1024) return result;
    if (packed.size() < region.size) packed.resize(region.size);
    if (!pictureFile.read(region.offset, packed.data(), region.size)) return result;
    PictureHeader header;
    memcpy(&header, packed.data(), sizeof(header));
    if (sizeof(header) + header.dataSize + 768 != region.size || !header.width || !header.height) return result;
    const size_t size = header.unpackedSize ? header.unpackedSize : header.dataSize;
    if (size > 1024 * 1024 || size < size_t(header.width) * header.height) return result;
    result.levels.reset(new (std::nothrow) uint8_t[size]);
    if (!result.levels) return result;
    if (header.unpackedSize) {
        size_t got = 0;
        if (!threadDecoder.inflater) threadDecoder.inflater = libdeflate_alloc_decompressor();
        if (!threadDecoder.inflater || unpack(threadDecoder.inflater, packed.data() + sizeof(header), header.dataSize, result.levels.get(), size, &got) != LIBDEFLATE_SUCCESS || got != size) { result.levels.reset(); return result; }
    } else {
        memcpy(result.levels.get(), packed.data() + sizeof(header), size);
    }
    result.size = size; result.width = header.width; result.height = header.height; result.flags = header.flags;
    memcpy(result.palette, packed.data() + region.size - 768, 768);
    return result;
}

void run(void *) {
    while (!stop) {
        auto *also = ctrSprites::alsoDoes;
        if (also) also(true); // Then a picture, if one is wanted, and only then what has time.
        Request request = {};
        PictureRequest picture = {};
        LightLock_Lock(&lock);
        if (urgentRequests.empty() && !pictureRequests.empty()) {
            picture = pictureRequests.front(); pictureRequests.pop_front();
            LightLock_Unlock(&lock);
            ctrSprites::Picture result = unpackPicture(picture.region);
            result.id = picture.id;
            LightLock_Lock(&lock);
            picturesDone.push_back(std::move(result));
            LightLock_Unlock(&lock);
            continue;
        }
        std::deque<Request> &queue = !urgentRequests.empty() ? urgentRequests : requests;
        if (!queue.empty()) { request = std::move(queue.front()); queue.pop_front(); }
        LightLock_Unlock(&lock);
        if (!request.id) {
            if (sizesWanted) { findSome(); svcSleepThread(1000000); }
            else if (also) { if (!also(false)) LightEvent_WaitTimeout(&wake, 15000000); }
            else LightEvent_WaitTimeout(&wake, 100000000);
            continue;
        }
        CtrDecodedSprite sprite = threadDecoder.decode(request.region, request.colors->colors);
        LightLock_Lock(&lock);
        done.push_back({request.id, std::move(sprite)});
        ctrSprites::stats.decoded++;
        LightLock_Unlock(&lock);
    }
}
} // namespace

ctrSprites::Stats ctrSprites::stats;
bool (*ctrSprites::alsoDoes)(bool late) = nullptr;

bool ctrSprites::startWorker() {
    if (thread) return true;
    static bool tried = false;
    if (std::exchange(tried, true) && !stop) return false;
    LightLock_Init(&lock);
    LightEvent_Init(&wake, RESET_ONESHOT);
    stop = false;
    useSystemCore();
    thread = threadCreate(&run, nullptr, 48 * 1024, 0x3F, 1, false); // Behind everything else there: Every call to the system waits for that core, too.
    printf("Bilder und Musik auf Kern 1: %s\n", thread ? "ja" : "nein");
    if (!thread) { // Why? Ask the kernel itself.
        static u32 stack[256] __attribute__((aligned(8)));
        for (int priority : {0x3F, 0x30, 0x20}) { Handle h = 0; const ::Result r = svcCreateThread(&h, [](void *) { svcExitThread(); }, 0, stack + 256, priority, 1); printf("  Kernel, Prioritaet %X: %08lX\n", priority, r); if (R_SUCCEEDED(r)) { svcWaitSynchronization(h, 100000000ll); svcCloseHandle(h); break; } }
    }
    return thread;
}

bool ctrSprites::open(const std::string &path) {
    if (picturesOpen) return thread;
    if (!mainDecoder.file.open(path) || !threadDecoder.file.open(path)) { mainDecoder.close(); threadDecoder.close(); return false; }
    threadDecoder.packed.resize(128 * 1024); threadDecoder.unpacked.resize(256 * 1024); // Enough for all of them. Later on, there might not be such a large gap, and only the main thread can make one.
    if (!startWorker()) thread = threadCreate(&run, nullptr, 24 * 1024, 0x31, 0, false); // At least while the GPU is busy.
    picturesOpen = thread;
    return thread;
}

void ctrSprites::close() {
    if (thread) {
        stop = true;
        LightEvent_Signal(&wake);
        threadJoin(thread, 3000000000ull);
        thread = nullptr;
    }
    picturesOpen = false;
    pictureFile.close();
    mainDecoder.close();
    threadDecoder.close();
}

void ctrSprites::useSystemCore() {
    static bool done = false;
    if (done) return;
    done = true;
    // The rest is for the system. With 80, the calls to it took so long that everything stuttered.
    for (int percent : {50, 30, 20, 10}) {
        const ::Result r = APT_SetAppCpuTimeLimit(percent);
        u32 now = 0;
        const ::Result g = APT_GetAppCpuTimeLimit(&now);
        printf("Systemkern %d %%: %08lX, gilt %lu (%08lX)\n", percent, r, now, g);
        if (R_SUCCEEDED(r)) break;
    }
}

bool ctrSprites::isOpen() { return thread && picturesOpen; }

CtrDecodedSprite ctrSprites::decode(CtrSpriteRegion region, const CtrSpriteColors &colors) { stats.urgent++; return mainDecoder.decode(region, colors.colors); }

int ctrSprites::request(CtrSpriteRegion region, const CtrSpriteColors *colors, bool urgent) {
    LightLock_Lock(&lock);
    int id = nextId++;
    (urgent ? urgentRequests : requests).push_back({id, region, colors});
    LightLock_Unlock(&lock);
    LightEvent_Signal(&wake);
    return id;
}

bool ctrSprites::openPictures(const std::string &path) { return pictureFile.handle || pictureFile.open(path); }

int ctrSprites::requestPicture(CtrSpriteRegion region) {
    if (!thread || !picturesOpen || !pictureFile.handle) return 0;
    LightLock_Lock(&lock);
    const int id = nextId++;
    pictureRequests.push_back({id, region});
    LightLock_Unlock(&lock);
    LightEvent_Signal(&wake);
    return id;
}

std::vector<ctrSprites::Picture> ctrSprites::takePictures() {
    std::vector<Picture> result;
    LightLock_Lock(&lock);
    result.swap(picturesDone);
    LightLock_Unlock(&lock);
    return result;
}

bool ctrSprites::cancel(int id) {
    LightLock_Lock(&lock);
    size_t count = std::erase_if(urgentRequests, [&](const Request &r) { return r.id == id; }) + std::erase_if(requests, [&](const Request &r) { return r.id == id; });
    LightLock_Unlock(&lock);
    return count;
}

void ctrSprites::cancelAll() {
    LightLock_Lock(&lock);
    urgentRequests.clear();
    requests.clear();
    done.clear();
    LightLock_Unlock(&lock);
}

std::vector<ctrSprites::Result> ctrSprites::take(int most) {
    std::vector<Result> result;
    if (done.empty()) return result; // A glance without the lock is fine, there's always a next time.
    LightLock_Lock(&lock);
    int count = std::min<int>(most, done.size());
    result.assign(std::make_move_iterator(done.begin()), std::make_move_iterator(done.begin() + count));
    done.erase(done.begin(), done.begin() + count);
    LightLock_Unlock(&lock);
    return result;
}

int ctrSprites::waiting() { return urgentRequests.size() + requests.size(); }

void ctrSprites::findSizes(std::vector<uint32_t> offsets, const std::string &cachePath, uint32_t archiveSize) {
    if (!thread || sizesReady || sizesWanted || offsets.empty()) return;
    allSizes.resize(offsets.size());
    if (FILE *file = fopen(cachePath.c_str(), "rb")) {
        SizesHeader header;
        sizesReady = fread(&header, sizeof(header), 1, file) == 1 && !memcmp(header.magic, "SIZ1", 4) && header.archive == archiveSize && header.count == offsets.size() &&
            fread(allSizes.data(), sizeof(allSizes[0]), allSizes.size(), file) == allSizes.size();
        fclose(file);
        if (sizesReady) return;
    }
    sizeOffsets = std::move(offsets);
    sizesPath = cachePath;
    sizesArchive = archiveSize;
    __dmb();
    sizesWanted = true;
    LightEvent_Signal(&wake);
}

const std::vector<ctrSprites::Size> *ctrSprites::sizes() { return sizesReady ? &allSizes : nullptr; }

bool ctrInflate(const void *from, size_t size, void *to, size_t toSize) {
    static libdeflate_decompressor *inflater = libdeflate_alloc_decompressor(); // Only used by the main thread.
    size_t got = 0;
    return inflater && unpack(inflater, static_cast<const uint8_t *>(from), size, to, toSize, &got) == LIBDEFLATE_SUCCESS && got == toSize;
}
