#pragma once
// Where the three games have things in their picture. The windows of the bottom screen are the same for all of them, made of each game's own graphics.
#include <span>
#include "CtrPanel.h"

int ctrHeroes(); // Places for characters: four, or up to five in MM8.
int ctrHeroAt(int x); // Whose portrait is there on the bottom screen while playing, or -1.
void ctrPlaceHall(); // The same for MM7 and MM8.
void ctrPlaceMm6(); // Moves the places in CtrPanel.h to those of MM6.
int ctrTouchOnly(std::span<const CtrPanelPart> parts); // How many of the last ones aren't copied from the canvas.
Recti ctrMm8Bar(int i, bool mana); // Where its bars are on the bottom screen.
Recti ctrPortrait(int i);
void ctrMm6Hero(std::vector<CtrPanelPart> *parts, int i, int x, int y); // With their bars and the light. // On the canvas, without the bars.
std::span<const CtrPanelPart> ctrGameParts(); // The panel of the game itself, except for MM7.
std::span<const CtrPanelButton> ctrGameButtons();
std::span<const CtrPanelPart> ctrGamePlayParts(); // The world with small portraits.
std::span<const CtrPanelPart> ctrGameInfoParts(); // The other screen for that one.
std::span<const CtrPanelPart> ctrGameTalkParts(bool answers);
std::span<const CtrPanelPart> ctrGamePageParts(); // A window as it is.
std::span<const CtrPanelPart> ctrGameBookParts(); // The spell book.
std::span<const CtrPanelPart> ctrInnParts(bool top); // Where MM8 hires its heroes.
Recti ctrGoodsArea(); // Shops and chests on the canvas.

// MM8 has its food, gold and so on in a bar above the view. That's next to the view here, where MM7 has its books.
inline constexpr Pointi ctrFigure = {470, 0}, ctrSkull = {536, 0}, ctrPurse8 = {470, 66}, ctrCompass8 = {475, 99};
