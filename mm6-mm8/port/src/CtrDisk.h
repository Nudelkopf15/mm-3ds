#pragma once
#include "Library/Geometry/Size.h"
#include <functional>
#include <string>
#include <cstdint>
#include <string>
struct CtrDisk { int reads = 0, opens = 0, writes = 0; uint64_t bytes = 0, ticks = 0; };
extern CtrDisk ctrDisk;
extern std::string ctrTestFolder; // For logs.
extern std::string ctrFolder; // Of the game that runs, "/3ds/mm6" for example.
const char *ctrPath(const char *name); // Of a file in there. Good until the fourth call after this one.
void ctrMark(const char *what); // Startup times, also written to /3ds/mm7/start3ds.txt.

/** Tells in the log what took longer than 30 ms. */
struct CtrTimed {
    const char *what; std::string name; uint64_t start;
    CtrTimed(const char *what, std::string name = {});
    ~CtrTimed();
};

struct CtrTexture;
bool ctrIsPainting(const std::string &name);
Sizei ctrKeptSize(const std::string &name); // Empty if it isn't there yet.
CtrTexture *ctrKeptPainting(const std::string &name, const std::function<CtrTexture *()> &make);
