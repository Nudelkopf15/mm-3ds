#include "CtrLog.h"
#include <3ds.h>
#include <sys/iosupport.h>
#include <cstdio>
#include <cstring>
#include <unistd.h>

static std::string folder, startFile, waiting[2]; // For each of the two files, what's not written yet.
static LightLock lock;
static LightEvent more;
static volatile bool quit = false;
static bool inBackground = false;
static Thread thread = nullptr;

static int open(struct _reent *, void *file, const char *path, int, int) { *static_cast<int *>(file) = strstr(path, "start") ? 1 : 0; return 0; }
static int close(struct _reent *, void *) { return 0; }
static ssize_t write(struct _reent *, void *file, const char *text, size_t size) {
    LightLock_Lock(&lock);
    std::string &to = waiting[*static_cast<int *>(file)];
    if (to.size() < 256 * 1024) to.append(text, size);
    LightLock_Unlock(&lock);
    LightEvent_Signal(&more);
    return size;
}
static int fstat(struct _reent *, void *, struct stat *info) { memset(info, 0, sizeof *info); info->st_mode = S_IFCHR; return 0; }
static devoptab_t device = {};

static void keepOldOnes() { // The file of the oldest one becomes the new one, see CtrDisk.cpp.
    auto name = [](int i) { return folder + (i ? "/spiel-" + std::to_string(i + 1) : "/spiel") + ".txt"; };
    int n = 0;
    while (n < 5 && !access(name(n).c_str(), F_OK)) n++;
    if (n < 2) { if (n) rename(name(0).c_str(), name(1).c_str()); return; }
    const std::string oldest = folder + "/spiel-alt.txt";
    remove(oldest.c_str());
    rename(name(n - 1).c_str(), oldest.c_str());
    for (int i = n - 1; i > 0; i--) rename(name(i - 1).c_str(), name(i).c_str());
    rename(oldest.c_str(), name(0).c_str());
}

static void run(void *) {
    keepOldOnes();
    FILE *files[2] = {fopen((folder + "/spiel.txt").c_str(), "w"), fopen(startFile.c_str(), "w")};
    for (bool last = false; !last;) {
        last = quit;
        for (int i = 0; i < 2; i++) {
            LightLock_Lock(&lock);
            std::string text = std::move(waiting[i]);
            waiting[i].clear();
            LightLock_Unlock(&lock);
            if (text.empty() || !files[i]) continue;
            static constexpr char END[] = "\n=== ENDE (danach nur noch Altes) ===\n";
            fwrite(text.data(), 1, text.size(), files[i]);
            const long at = ftell(files[i]);
            if (!last) fwrite(END, 1, sizeof END - 1, files[i]); // Written over next time.
            fflush(files[i]);
            if (!last) fseek(files[i], at, SEEK_SET);
        }
        if (!last && !quit) { LightEvent_WaitTimeout(&more, 1000000000); svcSleepThread(200000000); }
    }
    for (FILE *file : files) if (file) fclose(file);
}

void ctrLogStart(const std::string &where, const std::string &start, bool background) {
    folder = where;
    startFile = start;
    inBackground = background;
    if (background) {
        LightLock_Init(&lock);
        LightEvent_Init(&more, RESET_ONESHOT);
        device.name = "log";
        device.structSize = sizeof(int);
        device.open_r = open;
        device.close_r = close;
        device.write_r = write;
        device.fstat_r = fstat;
        if (AddDevice(&device) >= 0) thread = threadCreate(&run, nullptr, 16 * 1024, 0x3F, 0, false);
        inBackground = thread != nullptr;
    }
    if (!inBackground) keepOldOnes();
    freopen(inBackground ? "log:spiel" : (folder + "/spiel.txt").c_str(), "w", stdout);
    setvbuf(stdout, nullptr, _IOFBF, 8192);
}

const char *ctrLogStartFile() { return inBackground ? "log:start" : startFile.c_str(); }

const std::string &ctrLogFolder() { return folder; }

void ctrLogFinish() {
    fflush(stdout);
    if (!thread) return;
    quit = true;
    LightEvent_Signal(&more);
    threadJoin(thread, 15000000000);
    thread = nullptr;
}
