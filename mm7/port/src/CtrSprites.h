#pragma once
#include <3ds.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/**
 * Reads sprites on the other CPU core. Reading, unpacking and scaling one takes about 10 ms, and a fight needs lots of new ones in no time,
 * so doing that between two pictures would make the game stutter.
 *
 * Doesn't use anything of the engine, as that isn't made for several threads.
 */
struct CtrSpriteRegion { uint32_t offset = 0, size = 0; }; // In sprites.lod.
struct CtrSpriteColors { uint16_t colors[256]; }; // As the GPU wants them, the first one is transparent.

struct CtrDecodedSprite {
    int width = 0, height = 0; // Of the original.
    int storedWidth = 0, storedHeight = 0; // Powers of two.
    std::unique_ptr<uint16_t[]> pixels; // In the order of the GPU. Null if something went wrong.
};

namespace ctrSprites {
bool open(const std::string &path); // Of sprites.lod. Starts the thread.
void close(); // Must be called before the program ends.
bool isOpen();
bool startWorker(); // The system allows a single thread on the other core, so the music has to share it.
extern bool (*alsoDoes)(bool late); // Does a small piece of something else, if there is any: with `late` only if it can't wait. True if it did.
void useSystemCore(); // Asks the system for as much time on the second core as possible.
CtrDecodedSprite decode(CtrSpriteRegion region, const CtrSpriteColors &colors); // Right now.
int request(CtrSpriteRegion region, const CtrSpriteColors *colors, bool urgent); // In the background. `colors` must stay valid. Returns a number for `take`.
bool cancel(int id); // False if it has been started already, or even is done.
void cancelAll();
struct Result { int id; CtrDecodedSprite sprite; };
std::vector<Result> take(int most); // What's done.
int waiting(); // Number of open requests.

/** Pictures of the world are unpacked there as well, while a map is loaded. */
struct Picture { int id = 0, width = 0, height = 0; uint32_t flags = 0; std::unique_ptr<uint8_t[]> levels; size_t size = 0; uint8_t palette[768]; }; // No `levels` if something went wrong.
bool openPictures(const std::string &path); // Of bitmaps.lod.
int requestPicture(CtrSpriteRegion region); // 0 if that isn't possible.
std::vector<Picture> takePictures();

/** Width and height of all sprites, in the order of `regions`. Found out in the background once, then kept in a file. Null while there's nothing yet. */
struct Size { uint16_t width, height; };
void findSizes(std::vector<uint32_t> offsets, const std::string &cachePath, uint32_t archiveSize);
const std::vector<Size> *sizes();

struct Stats { int decoded = 0, urgent = 0; float share = 0; };
extern Stats stats;
} // namespace ctrSprites

/** Same as zlib's `uncompress`, but about twice as fast. False if the data is damaged. */
bool ctrInflate(const void *from, size_t size, void *to, size_t toSize);
