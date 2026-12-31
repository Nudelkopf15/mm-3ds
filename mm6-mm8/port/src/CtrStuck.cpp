// When the GPU doesn't finish a picture, the console seems to be dead, and nothing tells why. This writes down what it was busy with, and restarts the console, instead of having the player hold the power button.
#include <3ds.h>
#include <cstdio>
#include <string>

#include "CtrLog.h"

extern "C" void (*C3Di_stuck)(int seconds, gxCmdQueue_s *queue); // Added to citro3d.
std::string ctrStuckWhere(); // What the game was doing, see CtrRenderer.cpp.

static void stuck(int seconds, gxCmdQueue_s *queue) {
    if (seconds == 3) {
        printf("\nGPU HAENGT: Eintrag %d (fertig %d) von %d\n", queue->curEntry, queue->lastEntry, queue->numEntries);
        for (int i = 0; i < queue->numEntries; i++) { printf(" GX %d:", i); for (u32 d : queue->entries[i].data) printf(" %08lx", d); printf("\n"); }
        static constexpr struct { u32 at; const char *name; } regs[] = {{0x400010, "Fuellen 0"}, {0x40001C, "Fuellen 0 Stand"}, {0x400020, "Fuellen 1"}, {0x40002C, "Fuellen 1 Stand"}, {0x400034, "Beschaeftigt"}, {0x400468, "Bild oben"}, {0x400470, "Format oben"}, {0x400568, "Bild unten"}, {0x400570, "Format unten"}, {0x400C00, "Kopieren von"}, {0x400C04, "nach"}, {0x400C18, "Kopieren Stand"}, {0x4018E0, "Liste"}, {0x4018E8, "ab"}, {0x4018F0, "laeuft"}};
        for (const auto &r : regs) { u32 value = 0; GSPGPU_ReadHWRegs(r.at, &value, 4); printf(" %s %08lx", r.name, value); }
        printf("\n%s\n", ctrStuckWhere().c_str());
        fflush(stdout);
        const int at = queue->lastEntry < queue->numEntries ? queue->lastEntry : queue->numEntries - 1;
        for (int i = at; i >= 0 && i >= at - 1; i--) if (const u32 *d = queue->entries[i].data; (d[0] & 0xFF) == 1) { // A list of commands.
            if (FILE *file = fopen((ctrLogFolder() + "/haenger" + std::to_string(at - i) + ".bin").c_str(), "wb")) { fwrite(reinterpret_cast<const void *>(d[1]), 1, d[2], file); fclose(file); }
        }
    }
    if (seconds == 6) {
        ctrLogFinish();
        APT_HardwareResetAsync();
        svcSleepThread(10'000'000'000ll);
    }
}

void ctrWatchGpu() { C3Di_stuck = &stuck; }
