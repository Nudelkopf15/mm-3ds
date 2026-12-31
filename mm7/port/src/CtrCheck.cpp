#ifdef _GLIBCXX_ASSERTIONS
// Test builds: looks through every list of commands before the GPU gets it, as a wrong one makes the console hang.
#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

extern "C" {
extern u32 __ctru_linear_heap, __ctru_linear_heap_size;
void __real_GPUCMD_Split(u32 **addr, u32 *size);
void __wrap_GPUCMD_Split(u32 **addr, u32 *size);
}
int ctrCheckedFrame = 0;
static u32 regs[0x300];
static int told = 0;
static u32 most = 0, *lastEnd = nullptr, sum = 0;

static bool valid(u32 physical, u32 bytes) {
    const u32 linear = osConvertVirtToPhys(reinterpret_cast<void *>(__ctru_linear_heap));
    return physical >= linear && physical + bytes <= linear + __ctru_linear_heap_size || physical >= 0x18000000 && physical + bytes <= 0x18600000;
}
#define TELL(...) do { if (told++ < 60) { printf("GPU KAPUTT: " __VA_ARGS__); printf(" (Bild %d)\n", ctrCheckedFrame); fflush(stdout); } } while (0)

static void checkDraw(bool indexed) {
    static constexpr u32 bits[] = {32, 24, 16, 16, 16, 16, 16, 8, 8, 8, 4, 4, 4, 8};
    static constexpr struct { int dim, addr, type; } units[] = {{0x82, 0x85, 0x8E}, {0x92, 0x95, 0x96}, {0x9A, 0x9D, 0x9E}};
    for (int i = 0; i < 3; i++) if (regs[0x80] & BIT(i)) {
        const u32 h = regs[units[i].dim] & 0xFFFF, w = regs[units[i].dim] >> 16, type = regs[units[i].type] & 15, at = regs[units[i].addr] << 3;
        if (w < 8 || h < 8 || w > 1024 || h > 1024 || (w & (w - 1)) || (h & (h - 1)) || type > 13) TELL("Textur %d: %lux%lu Art %lu", i, w, h, type);
        else if (!valid(at, w * h * bits[type] / 8) || at & 127) TELL("Textur %d: Adresse %08lx, %lux%lu Art %lu", i, at, w, h, type);
    }
    if ((regs[0x65] & 3) == 3) {
        const u32 x0 = regs[0x66] & 0xFFFF, y0 = regs[0x66] >> 16, x1 = regs[0x67] & 0xFFFF, y1 = regs[0x67] >> 16;
        if (x0 > x1 || y0 > y1 || x1 >= 1024 || y1 >= 1024) TELL("Ausschnitt %lu %lu bis %lu %lu", x0, y0, x1, y1);
    }
    if (regs[0x68] >> 16 >= 1024 || (regs[0x68] & 0xFFFF) >= 1024) TELL("Bildfeld %08lx", regs[0x68]);
    const u32 count = regs[0x228], first = regs[0x22A], base = regs[0x200] << 3;
    if (!count || count > 0xFFFFF) TELL("%lu Ecken", count);
    if (indexed) return;
    const u32 stride = regs[0x205] >> 16 & 0xFF, at = base + regs[0x203];
    if (!(regs[0x205] >> 28)) return; // Sent directly.
    if (!valid(at + first * stride, count * stride)) { TELL("Ecken: Adresse %08lx, ab %lu, %lu Stueck zu %lu", at, first, count, stride); return; }
    if (stride != 24) return; // Pictures and figures.
    const float *v = reinterpret_cast<const float *>(at - osConvertVirtToPhys(reinterpret_cast<void *>(__ctru_linear_heap)) + __ctru_linear_heap) + first * 6;
    if (at >= 0x18000000 && at < 0x18600000) return;
    for (u32 i = 0; i < count; i++, v += 6) for (int k = 0; k < 5; k++)
        if (!std::isfinite(v[k]) || std::abs(v[k]) > (k < 2 ? 17000 : k == 2 ? 1e6f : 4000)) { TELL("Ecke %lu von %lu: %g %g %g, %g %g", i, count, v[0], v[1], v[2], v[3], v[4]); return; }
}

void __wrap_GPUCMD_Split(u32 **addr, u32 *size) {
    if (gpuCmdBuf != lastEnd) { sum = 0; }
    for (u32 at = 0; at + 1 < gpuCmdBufOffset;) {
        const u32 value = gpuCmdBuf[at], header = gpuCmdBuf[at + 1], more = header >> 20 & 0x7FF, step = header >> 31;
        u32 reg = header & 0xFFFF;
        if (reg + step * more >= 0x300 || at + 2 + more > gpuCmdBufOffset) { TELL("Befehl %08lx %08lx bei %lu von %lu", value, header, at, gpuCmdBufOffset); break; }
        u32 mask = 0; for (int b = 0; b < 4; b++) if (header >> (16 + b) & 1) mask |= 0xFFu << b * 8;
        for (u32 k = 0; k <= more; k++) {
            const u32 v = k ? gpuCmdBuf[at + 1 + k] : value;
            regs[reg] = (regs[reg] & ~mask) | (v & mask);
            if (reg == 0x22E || reg == 0x22F) checkDraw(reg == 0x22F);
            reg += step;
        }
        at += (2 + more + 1) & ~1u;
    }
    sum += gpuCmdBufOffset;
    if (sum > most * 11 / 10) { most = sum; printf("GPU Befehle hoechstens %lu Woerter, frei %lu\n", most, gpuCmdBufSize - gpuCmdBufOffset); }
    __real_GPUCMD_Split(addr, size);
    lastEnd = gpuCmdBuf;
}
#endif
