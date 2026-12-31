// How much is read from the SD card. The emulator reads it in no time, the console takes a millisecond or more each time.
#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "CtrDisk.h"
#include "CtrLog.h"

CtrDisk ctrDisk;
std::string ctrFolder = "/3ds/mm7", ctrTestFolder = "/3ds/mm7test";

const char *ctrPath(const char *name) {
    static std::string paths[4]; static unsigned next = 0;
    std::string &path = paths[next++ % 4];
    path = ctrFolder + "/" + name;
    return path.c_str();
}

// What a single access took too long for, with its file: shown in the next line of the log.
static struct { Handle handle; char name[40]; } names[48];
static char slow[200];
static void isSlow(char kind, Handle handle, u64 begin, u32 size) {
    const int ms = int((svcGetSystemTick() - begin) / CPU_TICKS_PER_MSEC);
    if (ms < 200) return;
    const char *name = "?";
    for (const auto &n : names) if (n.handle == handle) name = n.name;
    const size_t used = strlen(slow);
    snprintf(slow + used, sizeof slow - used, " | %c %s %u KB %d ms", kind, name, unsigned(size / 1024), ms);
}

// Finding a free place on a big card takes more than five seconds, for every new file. So whoever writes a file anew gets the
// place that it already has: it's only shortened once it's closed.
static struct { Handle handle; u64 end; bool used; } again[8];
static LightLock againLock = 1; // Same as LightLock_Init.
static auto *findAgain(Handle handle) { for (auto &a : again) if (a.used && a.handle == handle) return &a; return static_cast<decltype(&again[0])>(nullptr); }

extern "C" {
Result __real_FSFILE_SetSize(Handle handle, u64 size);
Result __real_FSFILE_GetSize(Handle handle, u64 *size);
Result __real_FSFILE_Close(Handle handle);
Result __wrap_FSFILE_SetSize(Handle handle, u64 size) {
    LightLock_Lock(&againLock);
    auto *known = findAgain(handle);
    if (known) known->end = size;
    else if (size == 0) for (auto &a : again) if (!a.used) { a = {handle, 0, true}; known = &a; break; }
    LightLock_Unlock(&againLock);
    return known ? 0 : __real_FSFILE_SetSize(handle, size);
}
Result __wrap_FSFILE_GetSize(Handle handle, u64 *size) {
    LightLock_Lock(&againLock);
    auto *known = findAgain(handle);
    if (known) *size = known->end;
    LightLock_Unlock(&againLock);
    return known ? 0 : __real_FSFILE_GetSize(handle, size);
}
Result __wrap_FSFILE_Close(Handle handle) {
    LightLock_Lock(&againLock);
    u64 end = 0; auto *known = findAgain(handle);
    if (known) { end = known->end; known->used = false; }
    LightLock_Unlock(&againLock);
    if (u64 size = 0; known && R_SUCCEEDED(__real_FSFILE_GetSize(handle, &size)) && size != end) __real_FSFILE_SetSize(handle, end);
    return __real_FSFILE_Close(handle);
}
Result __real_FSFILE_Read(Handle handle, u32 *bytesRead, u64 offset, void *buffer, u32 size);
Result __real_FSFILE_Write(Handle handle, u32 *bytesWritten, u64 offset, const void *buffer, u32 size, u32 flags);
Result __real_FSUSER_OpenFile(Handle *out, FS_Archive archive, FS_Path path, u32 openFlags, u32 attributes);
Result __wrap_FSFILE_Read(Handle handle, u32 *bytesRead, u64 offset, void *buffer, u32 size) {
    u64 begin = svcGetSystemTick(); Result r = __real_FSFILE_Read(handle, bytesRead, offset, buffer, size);
    isSlow('L', handle, begin, size);
    ctrDisk.reads++; ctrDisk.bytes += size; ctrDisk.ticks += svcGetSystemTick() - begin; return r;
}
Result __wrap_FSFILE_Write(Handle handle, u32 *bytesWritten, u64 offset, const void *buffer, u32 size, u32 flags) {
    u64 begin = svcGetSystemTick(); Result r = __real_FSFILE_Write(handle, bytesWritten, offset, buffer, size, flags);
    if (R_SUCCEEDED(r)) { LightLock_Lock(&againLock); if (auto *known = findAgain(handle)) known->end = std::max<u64>(known->end, offset + *bytesWritten); LightLock_Unlock(&againLock); }
    isSlow('S', handle, begin, size);
    ctrDisk.writes++; ctrDisk.ticks += svcGetSystemTick() - begin; return r;
}
Result __wrap_FSUSER_OpenFile(Handle *out, FS_Archive archive, FS_Path path, u32 openFlags, u32 attributes) {
    u64 begin = svcGetSystemTick(); Result r = __real_FSUSER_OpenFile(out, archive, path, openFlags, attributes);
    static int next = 0;
    auto &n = names[next = (next + 1) % 48]; n.handle = R_SUCCEEDED(r) ? *out : 0;
    char all[200] = {}; if (path.type == PATH_UTF16) for (u32 i = 0; i < path.size / 2 && i < 199; i++) all[i] = char(static_cast<const u16 *>(path.data)[i]); else if (path.type == PATH_ASCII) snprintf(all, sizeof all, "%s", static_cast<const char *>(path.data)); else snprintf(all, sizeof all, "Archiv %x", unsigned(archive));
    const size_t length = strlen(all); snprintf(n.name, sizeof n.name, "%s", all + (length > 39 ? length - 39 : 0));
    isSlow('O', n.handle, begin, 0);
    ctrDisk.opens++; ctrDisk.ticks += svcGetSystemTick() - begin; return r;
}
}

void ctrMark(const char *what) {
    static u64 start = 0, last = 0; static CtrDisk before;
    u64 now = svcGetSystemTick(); if (!start) start = last = now;
    char line[400]; snprintf(line, sizeof line, "%6.2f s  +%5.2f  %-22s SD %5.2f s: %d reads %u KB, %d opens, %d writes%s\n", (now - start) / CPU_TICKS_PER_MSEC / 1000, (now - last) / CPU_TICKS_PER_MSEC / 1000, what,
        (ctrDisk.ticks - before.ticks) / CPU_TICKS_PER_MSEC / 1000, ctrDisk.reads - before.reads, unsigned((ctrDisk.bytes - before.bytes) / 1024), ctrDisk.opens - before.opens, ctrDisk.writes - before.writes, slow); slow[0] = 0;
    before = ctrDisk; last = now;
    static FILE *file = fopen(ctrLogStartFile(), "w"); // To find out what takes long on a real console.
    if (file) { fputs(line, file); fflush(file); }
    fputs(line, stdout); fflush(stdout);
}

// For tests: each missing file is named once.
#include <set>
#include <string>
void ctrMissing(const char *kind, const std::string &name) {
    static std::set<std::string> known;
    if (known.size() < 400 && known.insert(kind + name).second) { printf("FEHLT %s <%s>\n", kind, name.c_str()); fflush(stdout); }
}

CtrTimed::CtrTimed(const char *what, std::string name) : what(what), name(std::move(name)), start(svcGetSystemTick()) {}
CtrTimed::~CtrTimed() { if (const double ms = (svcGetSystemTick() - start) / CPU_TICKS_PER_MSEC; ms > 30) printf("  DAUER %s %s %.0f ms\n", what, name.c_str(), ms); }
