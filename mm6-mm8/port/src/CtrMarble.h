#pragma once
#include "Library/Image/Image.h"
#include "Library/Geometry/Rect.h"

/** Where things are on the bottom screen of MM6 while playing. */
namespace mm6panel {
inline constexpr Recti arch(12, 3, 113, 107), map(12, 21, 113, 88), slot(54, 10, 30, 9);
inline constexpr Recti fields(38, 124, 65, 15); // Food and gold, as wide as each of them needs.
inline constexpr Recti windows[] = {{127, 5, 60, 69}, {127, 78, 60, 69}};
inline constexpr Recti books(190, 4, 117, 80);
inline constexpr int buttonX = 192, buttonStep = 29, buttonY = 87;
inline constexpr int partyX = 13, partyStep = 74, partyY = 159;
inline constexpr Recti mapTile(12, 0, 114, 152), buttonTile(189, 84, 119, 68);
inline int hero(int x) { return x < partyX - 2 ? -1 : (x - (partyX - 2)) / partyStep; }
}

/** The game's own marble with its columns, for the whole bottom screen. While playing there's more on it: the arch around the map, which is transparent, and what belongs to food, gold and buttons. */
RgbaImage ctrMarbleScreen(bool playing);

/** The same without anything else on it, 240 pixels high. */
RgbaImage ctrMarbleGround(int width);
RgbaImage ctrGreenMarble(), ctrRoseMarble(); // 400 x 240.
RgbaImage ctrMarbleCorners(); // Ornaments for the corners of a window, 20 x 20 each.
