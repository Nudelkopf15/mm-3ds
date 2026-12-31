#pragma once
#include "Library/Image/Image.h"
#include "Library/Geometry/Rect.h"

// What the pages of MM7 and MM8 are made of, see CtrHall.inl. All of it is put together from the game's own pictures.

/** MM7 changes its look with the alignment of the party. */
enum HallStyle { HALL_NEUTRAL, HALL_GOOD, HALL_EVIL, HALL_SLATE };

enum HallStuff {
    HALL_GROUND, // 400 x 240, like the next ones.
    HALL_SECOND, // Sandstone in MM7, green slate in MM8.
    HALL_PAPER,
    HALL_LEATHER, // For what's to be read.
    HALL_MENU, // The parchment behind the menus of MM8, with its edges.
    HALL_PIECES, // Buttons and frames, see below.
    HALL_STUFFS
};

RgbaImage ctrHallStuff(HallStyle style, HallStuff stuff);
RgbaImage ctrHallShelf(); // The books of MM7, 140 x 86.
RgbaImage ctrHallApple(); // Its food.
RgbaImage ctrHallTitle(); // "Create Character" of MM8, 196 x 28.

/** Where they are in `HALL_PIECES`, which is 512 x 256. */
namespace hallpiece {
inline constexpr Recti edgeTop(0, 0, 512, 10), edgeLow(0, 10, 512, 10), edgeLeft(132, 24, 11, 224), edgeRight(146, 24, 10, 224), frame(0, 60, 71, 81);
inline constexpr Recti corner(int i) { return {i * 32, 24, 32, 32}; } // Upper left, upper right, lower left, lower right.
inline constexpr Recti plate7(160, 24, 154, 37), exit7(318, 24, 76, 30), plate8(160, 24, 83, 30), exit8(246, 24, 83, 30);
inline constexpr Recti tab(int i, bool lit = false) { return {160 + i * 64, lit ? 92 : 64, 62, lit ? 24 : 26}; } // In MM8 both have 24 rows, and MM7 has no lit ones.
inline constexpr Recti middle(160, 118, 216, 46), red(160, 168, 235, 79), redMiddle(171, 182, 210, 50), small(398, 168, 99, 34), field(0, 150, 60, 40); // MM8.
}

RgbaImage ctrHallPlay(HallStyle style); // All of the bottom screen while playing, 320 x 240. The map is behind it, where it's transparent.

/** Where things are on it. */
namespace hallplay {
inline constexpr Recti map8(16, 15, 122, 84), compass8(64, 99, 36, 9);
inline constexpr Recti fields8[] = {{3, 117, 76, 21}, {83, 117, 112, 21}, {199, 117, 118, 21}}; // Food, gold, and the time.
}
