// Test program: runs the real OpenEnroth code on a 3DS, without graphics and sound.
#include <3ds.h>
#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdarg>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "Application/Startup/GameStarter.h"
#include "Library/Lod/LodReader.h"
#include "Library/Lod/LodWriter.h"
#include "Library/Platform/Interface/Platform.h"
#include "Utility/System/Fs.h"

extern "C" { u32 __stacksize__ = 1024 * 1024; u32 __ctru_linear_heap_size = 4 * 1024 * 1024; }

static FILE *report;
static void out(const char *fmt, ...) {
    char b[512]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    fputs(b, stdout); if (report) { fputs(b, report); fflush(report); }
    gfxFlushBuffers();
}
static double usedMb() { return mallinfo().uordblks / 1048576.0; }

// Writes a 40 MB archive, then reads single entries from it. Only works if the archive isn't loaded as a whole.
static void archiveTest() {
    const char *path = "/3ds/mm7test/test.lod";
    constexpr int N = 640, SIZE = 64 * 1024;
    {
        std::string data[2]; for (int k = 0; k < 2; k++) for (int i = 0; i < SIZE; i++) data[k] += char((i * 31 + k * 97) >> 3);
        LodInfo info; info.version = LOD_VERSION_MM7; info.description = "test"; info.rootName = "test";
        LodWriter w(path, info);
        for (int i = 0; i < N; i++) w.write("e" + std::to_string(i), Blob::view(data[i & 1]));
        w.close();
    }
    double before = usedMb(); LodReader r{PathView(path)}; double open = usedMb(), peak = 0; bool good = true;
    u64 t = svcGetSystemTick(); int n = 0;
    for (int i = 0; i < N; i += 13, n++) {
        Blob b = r.read("e" + std::to_string(i)); std::string_view s = b.str();
        good &= s.size() == SIZE; for (int j = 0; j < SIZE && good; j += 997) good &= s[j] == char((j * 31 + (i & 1) * 97) >> 3);
        peak = std::max(peak, usedMb());
    }
    double ms = (svcGetSystemTick() - t) / (SYSCLOCK_ARM11 / 1000.0);
    out("Archiv %d MB: %s\n", int(fs::stat(path).size >> 20), good ? "OK" : "FEHLER");
    out(" Index %.2f MB, max %.2f MB\n %.1f ms je 64 KB\n", open - before, peak - before, ms / n);
    r.close(); fs::remove(path);
}

int main(int, char **) {
    gfxInitDefault(); PrintConsole top, bottom;
    consoleInit(GFX_TOP, &top); consoleInit(GFX_BOTTOM, &bottom);
    chdir("sdmc:/"); mkdir("/3ds", 0777); mkdir("/3ds/mm7test", 0777); mkdir("/3ds/mm7", 0777);
    report = fopen("/3ds/mm7test/logic.txt", "w");
    bool rom = R_SUCCEEDED(romfsInit());
    out("MM7 Logiktest v1\n\nEingebaute Daten: %s\nBelegt beim Start: %.2f MB\n", rom ? "OK" : "FEHLER", usedMb());
    out("Heap gesamt: %.1f MB\n", envGetHeapSize() / 1048576.0);
    try { archiveTest(); } catch (const std::exception &e) { out("Archivtest: %s\n", e.what()); }
    consoleSelect(&top);
    std::string error;
    try {
        GameStarterOptions o; o.dataPath = "/3ds/mm7"; o.userPath = "/3ds/mm7/user"; o.ramFsUserData = true;
        o.headless = true; o.quickStart = true; o.exitAfterStart = true;
        u64 t = svcGetSystemTick(); GameStarter g(o);
        consoleSelect(&bottom);
        out("Engine gestartet: %.1f s\nBelegt: %.1f MB\n", (svcGetSystemTick() - t) / double(SYSCLOCK_ARM11), usedMb());
        consoleSelect(&top); g.run();
        consoleSelect(&bottom); out("Hauptmenue erreicht.\nBelegt: %.1f MB\n", usedMb());
    } catch (const std::exception &e) { error = e.what(); } catch (...) { error = "unbekannt"; }
    consoleSelect(&bottom);
    if (!error.empty()) out("\nEngine-Start beendet mit:\n%s\n", error.c_str());
    out("\nFertig.\n"); printf("START = Beenden\n");
    while (aptMainLoop()) { gspWaitForVBlank(); hidScanInput(); if (hidKeysDown() & KEY_START) break; }
    if (report) fclose(report);
    romfsExit(); gfxExit(); return 0;
}
