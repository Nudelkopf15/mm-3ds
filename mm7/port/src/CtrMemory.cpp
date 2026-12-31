// Large blocks go to the memory for pictures. The game loads maps in pieces of some megabytes, and after a dozen of them there wouldn't be a large enough
// gap left between all the small blocks. Pictures on the other hand can always be thrown away to make room.
// The linker sends all calls here, see --wrap in the Makefile.
#include <3ds.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include "CtrTexture.h"

void (*ctrMemoryFailed)(size_t size) = nullptr; // For tests.
void (*ctrMemoryTaken)(size_t size) = nullptr;

// For tests: finds out who writes behind the end of a block.
bool ctrGuardMemory = false;
void (*ctrGuardBroken)(size_t size, size_t at, bool freed) = nullptr;
#include <malloc.h>

void ctrCheckGuards();
extern "C" {
extern u32 __ctru_linear_heap, __ctru_linear_heap_size;
void *__real_malloc(size_t size);
void __real_free(void *p);
void *__real_realloc(void *p, size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_linearAlloc(size_t size);
void *__real_linearMemAlign(size_t size, size_t alignment);
void __real_linearFree(void *p);

static constexpr size_t LARGE = 96 * 1024, KEPT = 3 * 1024 * 1024;

// The system's functions for this memory aren't made for several threads.
static LightLock lock = 1; // Open.
static Handle owner = 0;
static bool inside = false; // Making room must not end up here again.

void *__wrap_linearAlloc(size_t size) { LightLock_Lock(&lock); void *result = __real_linearAlloc(size); LightLock_Unlock(&lock); return result; }
void *__wrap_linearMemAlign(size_t size, size_t alignment) { LightLock_Lock(&lock); void *result = __real_linearMemAlign(size, alignment); LightLock_Unlock(&lock); return result; }
void __wrap_linearFree(void *p) { if (!p) return; LightLock_Lock(&lock); __real_linearFree(p); LightLock_Unlock(&lock); }

static bool isLinear(const void *p) { u32 at = reinterpret_cast<u32>(p) - __ctru_linear_heap; return at < __ctru_linear_heap_size; }

// Kept for whatever is large and short-lived: The file of a map (up to 3.1 MB) and the picture of the screen for a saved game.
// After hours of playing, there's plenty of free memory, but not in one piece.
static struct Reserve { size_t size, least; char *memory; size_t used; } reserves[] = {{1300 * 1024, 900 * 1024}, {3200 * 1024, 1300 * 1024 + 1}};
static bool reservesOpen = false; // Not for what's loaded in the beginning and stays.
void ctrMemoryStarted() { reservesOpen = true; }
static void *fromReserve(size_t size, bool any = false) {
    if (!reservesOpen) return nullptr;
    for (Reserve &r : reserves) if (r.memory && !r.used && (any || size >= r.least) && size <= r.size) { r.used = size; if (ctrMemoryTaken) ctrMemoryTaken(size); return r.memory; }
    return nullptr;
}
static Reserve *reserveOf(const void *p) {
    for (Reserve &r : reserves) if (p && p == r.memory) return &r;
    return nullptr;
}
// And some for the pictures of monsters, which another thread prepares. That one can't make room.
static constexpr size_t SLOT = 32 * 1024 + 64, SLOTS = 12;
static char *slots = nullptr;
static u32 slotsUsed = 0;
static void *fromSlots(size_t size) {
    if (size > SLOT || !slots) return nullptr;
    void *result = nullptr;
    LightLock_Lock(&lock);
    for (size_t i = 0; i < SLOTS && !result; i++) if (!(slotsUsed >> i & 1)) { slotsUsed |= 1 << i; result = slots + i * SLOT; }
    LightLock_Unlock(&lock);
    return result;
}
static int slotOf(const void *p) { size_t at = static_cast<const char *>(p) - slots; return slots && p >= slots && at < SLOT * SLOTS ? int(at / SLOT) : -1; }

void ctrReserveState(size_t *small, size_t *large) { *small = reserves[0].used; *large = reserves[1].used; }

void ctrMemoryInit() {
    for (Reserve &r : reserves) r.memory = static_cast<char *>(__real_malloc(r.size));
    slots = static_cast<char *>(__real_malloc(SLOT * SLOTS));
    owner = reinterpret_cast<Handle>(getThreadLocalStorage());
}
static bool onMainThread() { return owner && owner == reinterpret_cast<Handle>(getThreadLocalStorage()); }

static void *fromLinear(size_t size, bool makeRoom) {
    void *result = __wrap_linearAlloc(size);
    if (!result && makeRoom && onMainThread() && !inside) {
        inside = true;
        result = CtrTexture::allocate(size);
        inside = false;
    }
    return result;
}

static constexpr u32 GUARD = 0x5AFEB10C;
static u32 *guardOf(void *p) { u32 *end = reinterpret_cast<u32 *>(static_cast<char *>(p) + malloc_usable_size(p)); return end[-2] == GUARD && end[-1] <= malloc_usable_size(p) - 32 ? end - 2 : nullptr; }
static struct { void *p; size_t size; } large[1024]; // Those of 8 KB and more, as the mark itself may be gone.
static void *guarded(size_t size) {
    void *p = __real_malloc(size + 40);
    if (!p) return p;
    u32 *end = reinterpret_cast<u32 *>(static_cast<char *>(p) + malloc_usable_size(p));
    end[-2] = GUARD; end[-1] = size;
    if (size >= 8192) for (auto &l : large) if (!l.p) { l = {p, size}; break; }
    memset(static_cast<char *>(p) + size, 0xA5, reinterpret_cast<char *>(end - 2) - static_cast<char *>(p) - size);
    return p;
}
static void checkGuard(void *p, bool freed) {
    if (!p) return;
    u32 *guard = guardOf(p);
    size_t known = 0;
    for (auto &l : large) if (l.p == p) { known = l.size; if (freed) l.p = nullptr; break; }
    if (!guard && known && ctrGuardBroken) ctrGuardBroken(known, 9999, freed);
    if (!guard) return;
    const size_t size = guard[1];
    for (size_t i = size; static_cast<char *>(p) + i < reinterpret_cast<char *>(guard); i++) if (static_cast<unsigned char *>(p)[i] != 0xA5) { if (ctrGuardBroken) ctrGuardBroken(size, i - size, freed); break; }
    if (freed) guard[0] = 0;
}

void *__wrap_malloc(size_t size) {
    if (ctrGuardMemory && size >= 256 && size < LARGE) if (void *result = guarded(size)) return result;
    if (size >= reserves[0].least && onMainThread()) if (void *result = fromReserve(size)) return result;
    if (size >= LARGE && owner && linearSpaceFree() > size + KEPT) if (void *result = fromLinear(size, false)) return result;
    void *result = __real_malloc(size);
    if (!result && size >= 1024 && owner) result = fromLinear(size, true);
    if (!result && size >= 1024) result = fromSlots(size);
    if (!result && size >= 32 * 1024 && onMainThread()) result = fromReserve(size, true); // Better than failing now.
    if (!result && size && ctrMemoryFailed) ctrMemoryFailed(size);
    return result;
}

void __wrap_free(void *p) {
    if (Reserve *r = reserveOf(p)) r->used = 0;
    else if (int slot = slotOf(p); slot >= 0) { LightLock_Lock(&lock); slotsUsed &= ~(1 << slot); LightLock_Unlock(&lock); }
    else if (isLinear(p)) __wrap_linearFree(p);
    else { if (ctrGuardMemory) checkGuard(p, true); __real_free(p); }
}

void *__wrap_calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return nullptr;
    if (count * size < LARGE && !ctrGuardMemory) if (void *result = __real_calloc(count, size)) return result;
    void *result = __wrap_malloc(count * size);
    if (result) memset(result, 0, count * size);
    return result;
}

void *__wrap_realloc(void *p, size_t size) {
    if (!p) return __wrap_malloc(size);
    Reserve *reserve = reserveOf(p);
    const bool slot = slotOf(p) >= 0;
    if (!isLinear(p) && !reserve && !slot) { if (ctrGuardMemory) checkGuard(p, true); return __real_realloc(p, size); }
    if (slot && size && size <= SLOT) return p;
    if (reserve && size && size <= reserve->size) { reserve->used = size; return p; }
    if (!size) { __wrap_free(p); return nullptr; }
    void *result = __wrap_malloc(size);
    if (!result) return nullptr;
    memcpy(result, p, std::min<size_t>(size, reserve ? reserve->used : slot ? SLOT : linearGetSize(p)));
    __wrap_free(p);
    return result;
}
}

void ctrCheckGuards() { for (auto &l : large) if (l.p) checkGuard(l.p, false); }
