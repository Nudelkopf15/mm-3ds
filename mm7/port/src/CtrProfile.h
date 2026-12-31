#pragma once
// Where the time goes, without the time of nested sections. Costs next to nothing.
#ifdef __3DS__
#include <cstdint>

struct CtrProfile {
    const char *name;
    uint64_t ticks = 0;
    CtrProfile *next;
    static CtrProfile *all, *current;
    static bool enabled; // Asking for the time takes some, too.
    explicit CtrProfile(const char *name) : name(name), next(all) { all = this; }
};

class CtrProfileScope {
 public:
    explicit CtrProfileScope(CtrProfile *section);
    ~CtrProfileScope();
 private:
    CtrProfile *_outer;
};

#define CTR_PROFILE_JOIN2(a, b) a##b
#define CTR_PROFILE_JOIN(a, b) CTR_PROFILE_JOIN2(a, b)
#define CTR_PROFILE(name) static CtrProfile CTR_PROFILE_JOIN(profile, __LINE__)(name); CtrProfileScope CTR_PROFILE_JOIN(scope, __LINE__)(&CTR_PROFILE_JOIN(profile, __LINE__))
#else
#define CTR_PROFILE(name)
#endif
