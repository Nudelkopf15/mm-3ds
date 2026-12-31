#include "CtrProfile.h"
#include <3ds.h>
#include <utility>

CtrProfile *CtrProfile::all = nullptr;
static CtrProfile rest("Rest");
CtrProfile *CtrProfile::current = &rest;
static u64 mark = 0;
bool CtrProfile::enabled = false;

// For tests: goes through all blocks of the heap, to find out which part of the program destroys them.
bool ctrCheckHeap = false, ctrCheckAll = false;
#include <cstring>
extern "C" char *fake_heap_start;
extern "C" void *sbrk(ptrdiff_t);
extern "C" void __malloc_lock(struct _reent *);
extern "C" void __malloc_unlock(struct _reent *);
#include <cstdio>
#include <reent.h>
static void check(const char *before, const char *after) {
    static int every = 0;
    if (strcmp(after, "Eingabe") && !(ctrCheckAll && ++every % 2)) return; // Once per picture is enough to find out whether there is a problem at all.
    __malloc_lock(_REENT);
    char *end = static_cast<char *>(sbrk(0)), *p = fake_heap_start, *last = nullptr;
    while (reinterpret_cast<uintptr_t>(p) % 8) p++;
    bool bad = false;
    while (p < end - 8) {
        uint32_t size = *reinterpret_cast<uint32_t *>(p + 4) & ~3u;
        if (size < 16 || size % 8 || p + size > end) { bad = true; break; }
        last = p; p += size;
    }
    __malloc_unlock(_REENT);
    if (!bad) return;
    ctrCheckHeap = false;
    printf("HEAP KAPUTT in %s (danach %s): Block %p, davor %p, Laenge %u\n", before, after, p, last, unsigned(p - last));
    for (char *q : {last, p - 64 > last ? p - 64 : last, p}) { printf("%p:", q); for (int i = 0; i < 24; i++) printf(" %08lx", static_cast<unsigned long>(reinterpret_cast<uint32_t *>(q)[i])); printf("\n"); }
    fflush(stdout);
    svcBreak(USERBREAK_PANIC);
}

static void change(CtrProfile *to) {
    if (ctrCheckHeap) check(CtrProfile::current->name, to->name);
    if (!CtrProfile::enabled) { mark = 0; CtrProfile::current = to; return; }
    u64 now = svcGetSystemTick();
    if (mark) CtrProfile::current->ticks += now - mark;
    mark = now;
    CtrProfile::current = to;
}
CtrProfileScope::CtrProfileScope(CtrProfile *section) : _outer(CtrProfile::current) { change(section); }
CtrProfileScope::~CtrProfileScope() { change(_outer); }
