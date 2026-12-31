#pragma once
#include <cstdint>
#include <memory>
#include "Library/Platform/Null/NullPlatform.h"
class CtrPlatform : public NullPlatform {
 public:
    CtrPlatform();
    virtual std::unique_ptr<PlatformWindow> createWindow() override;
    virtual std::unique_ptr<PlatformEventLoop> createEventLoop() override;
    virtual int64_t tickCount() const override;
};

[[noreturn]] void ctrQuit(); // Saves the settings and ends the program right away.


/** @return What to press for it, like "L+X", or "-" if nothing on a 3DS sends that key. */
const char *ctrKeyName(PlatformKey key);
