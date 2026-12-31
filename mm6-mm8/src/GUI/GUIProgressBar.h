#pragma once

#include <algorithm>

#include <array>

#include <cstdint>

class GraphicsImage;

class GUIProgressBar {
 public:
    enum class Type {
        TYPE_None = 0,
        TYPE_Fullscreen = 1,
        TYPE_Box = 2
    };
    using enum Type;

    bool Initialize(Type type);
    void Reset(uint8_t uMaxProgress);
    void Progress();
    void Release();
    void Draw();

    bool IsActive();

    [[nodiscard]] Type type() const { return uType; }

    /** Goes on to this part of what's left between `from` and the end. */
    void advance(int from, float share) { // Never past the end, as it wouldn't get there.
        const int to = share >= 1 ? int(uProgressMax) : int(from + (int(uProgressMax) - from) * share);
        while (uType == TYPE_Fullscreen && int(uProgressCurrent) < std::min(to, int(uProgressMax))) Progress();
    }
    [[nodiscard]] int current() const { return uProgressCurrent; }

    int percent() const {
        return 100 * uProgressCurrent / uProgressMax;
    }

 protected:
    int uX = 0;
    int uY = 0;
    int uWidth = 0;
    int uHeight = 0;

    uint8_t uProgressMax = 0;
    uint8_t uProgressCurrent = 0;
    Type uType = TYPE_None;

    GraphicsImage *progressbar_dungeon = nullptr;  // struct Texture_MM7 pBardata;
    GraphicsImage *progressbar_loading = nullptr;  // struct Texture_MM7 pLoadingProgress;
    GraphicsImage *loading_bg = nullptr;
    std::array<GraphicsImage *, 5> mm6Fight = {}; // MM6 only: a fireball flies from a sorceress to a demon instead of a bar.
    int turnHourIconId = 0;
};

extern GUIProgressBar *pGameLoadingUI_ProgressBar;
