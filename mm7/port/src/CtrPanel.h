#pragma once
// What the bottom screen shows: parts of the game's picture at a useful size, plus buttons made of the game's own graphics.
#include <cstdint>
#include <span>
#include <vector>
#include "Library/Geometry/Rect.h"

struct CtrPanelPart { Recti canvas, screen; };
enum CtrPanelAction { PANEL_ATTACK, PANEL_SPELL, PANEL_USE, PANEL_BOOK, PANEL_CHARACTER, PANEL_MAP, PANEL_QUESTS, PANEL_REST, PANEL_VIEW, PANEL_TURNS, PANEL_MENU, PANEL_BACK, PANEL_GUIDE, PANEL_YES };
struct CtrPanelButton { CtrPanelAction action; const char *label, *key, *icon; Recti screen; };

inline constexpr Recti ctrMainArea = {8, 8, 460, 344}; // The view, or the main part of a window.

inline constexpr Recti ctrPanelMap = {756, 242, 101, 87}; // On the canvas.
inline constexpr Recti ctrPad = {15, 13, 101, 87}; // The map, which moves the pointer on the top screen. Or what's in the hand.
inline constexpr Recti ctrZoom = {28, 98, 76, 17}; // Compass and zoom, below the map.
inline constexpr Recti ctrHirelings = {128, 0, 45, 114};
inline constexpr Recti ctrPurse = {0, 115, 172, 26}; // Food & gold.
inline constexpr Recti ctrDrop = {36, 74, 58, 22}; // Throws away what's in the hand.
// What can be touched. How it's drawn: see CtrHall.inl.
inline constexpr CtrPanelPart ctrPanelParts[] = {
    {{673, 240, 36, 200}, {0, 0, 0, 0}},
    {ctrPanelMap, ctrPad},
    {{520, 137, 14, 11}, {28, 98, 26, 17}}, {{575, 137, 14, 11}, {74, 98, 30, 17}}, // Zoom.
    {{493, 152, 55, 73}, {129, 3, 42, 54}}, {{563, 152, 55, 73}, {129, 59, 42, 54}}, // Hirelings.
    {{474, 340, 166, 111}, {174, 0, 146, 108}}, // The books.
    {{476, 451, 34, 26}, {176, 109, 36, 31}}, {{518, 451, 34, 26}, {212, 109, 36, 31}}, {{560, 451, 34, 26}, {248, 109, 36, 31}}, {{602, 451, 34, 26}, {284, 109, 36, 31}}, // The four buttons below them.
    {{20, 377, 88, 100}, {0, 149, 80, 91}}, {{135, 377, 88, 100}, {80, 149, 80, 91}}, {{250, 377, 88, 100}, {160, 149, 80, 91}}, {{365, 377, 88, 100}, {240, 149, 80, 91}}, // Characters.
};
inline constexpr CtrPanelPart ctrMoreHirelings[] = {{{469, 178, 13, 26}, {130, 91, 19, 21}}, {{626, 178, 13, 26}, {151, 91, 19, 21}}}; // To see the other ones.

// The world, as large as possible.
inline constexpr CtrPanelPart ctrViewParts[] = {{ctrMainArea, {0, 0, 320, 240}}};

// To play on the bottom screen: the world, small portraits on top of it, and hardly anything else. The rest is on the top screen, see CtrRenderer::drawInfo.
inline constexpr CtrPanelPart ctrPlayParts[] = {{ctrMainArea, {0, 0, 320, 240}},
    {{8, 376, 115, 104}, {4, 193, 50, 45}}, {{123, 376, 115, 104}, {58, 193, 50, 45}}, {{238, 376, 115, 104}, {112, 193, 50, 45}}, {{353, 376, 115, 104}, {166, 193, 50, 45}}};
inline constexpr CtrPanelButton ctrPlayButtons[] = {{PANEL_VIEW, "", "", "own-swap", {278, 0, 42, 32}}};
inline constexpr CtrPanelButton ctrTargetButtons[] = {{PANEL_BACK, "Cancel", "B", "", {240, 0, 80, 26}}};
inline constexpr Recti ctrInfoMap = {756, 242, 148, 138}; // On the canvas.

inline constexpr CtrPanelButton ctrTitleButtons[] = {{PANEL_VIEW, "", "", "", {6, 197, 44, 37}}, {PANEL_GUIDE, "", "", "", {270, 197, 44, 37}}};

inline constexpr Recti ctrBooks = {174, 0, 146, 141};
inline constexpr Recti ctrTalkTop = {8, 40, 460, 276};

inline constexpr Recti ctrWideView = {8, 42, 460, 276}; // What's shown of the world on the top screen.
inline constexpr CtrPanelPart ctrCardsTop = {{0, 0, 640, 326}, {0, 18, 400, 204}}; // Arcomage without the cards in the hand, which are on the bottom.

// The spell book has two more buttons in the corner of the picture.
inline constexpr CtrPanelPart ctrBookParts[] = {{{673, 240, 36, 200}, {0, 0, 320, 240}}, {ctrMainArea, {21, 0, 278, 208}}, {{470, 446, 170, 34}, {75, 208, 170, 32}}};

enum CtrPanelLayout { LAYOUT_NONE, LAYOUT_GAME, LAYOUT_TALK, LAYOUT_VIEW, LAYOUT_LOOK, LAYOUT_TARGET, LAYOUT_PAGE, LAYOUT_BOOK, LAYOUT_CARDS, LAYOUT_SAVES, LAYOUT_STATS, LAYOUT_SKILLS, LAYOUT_INVENTORY, LAYOUT_TITLE, LAYOUT_CHEST, LAYOUT_SHOP, LAYOUT_BOOKS, LAYOUT_AWARDS, LAYOUT_REST, LAYOUT_QUICK, LAYOUT_PARTY, LAYOUT_OPTIONS, LAYOUT_CREDITS, LAYOUT_BEACON, LAYOUT_PORTAL }; // The last two: Lloyd's Beacon and Town Portal.

struct CtrPanel {
    static CtrPanelLayout layout();
    static bool hears(); // Somebody speaks outdoors, and there's nothing to answer.
    static std::span<const CtrPanelPart> parts();
    static std::span<const CtrPanelPart> pageParts(); // For those in CtrPages.cpp. Only used for touches.
    static std::span<const CtrPanelButton> buttons();
    static int mode; // Which of the layouts the player wants: map & buttons, or world & characters. Kept between sessions.
    static void setMode(int value);
    static void loadMode();
    static bool infoOnTop() { CtrPanelLayout l = layout(); return l == LAYOUT_VIEW || l == LAYOUT_TARGET || l == LAYOUT_LOOK; }
    static int frame; // Counts pictures.
    static bool mayRest(); // Whether the bottom screen may keep its picture for one frame. It only needs half of the pictures, and that saves some milliseconds.
    static bool resting;
    static bool isPage() { CtrPanelLayout l = layout(); return l >= LAYOUT_SAVES; } // Drawn by CtrPages.cpp.
    static int chosen; // One of `choices`, moved with the d-pad. -1 as long as nobody uses it.
    static std::vector<Recti> choices(); // On the bottom screen: buttons first, then parts.
    static void partyTouch(Pointi screen, bool again); // While creating a party, see CtrPages.cpp.
    static bool touched; // Taps last a bit longer than they really do, so that one sees which button it was.
    static Pointi stylus; // Where it was the last time, on the bottom screen.
    static bool looking; // The same, as long as SELECT is held.
    static bool holding(); // An item, while the bottom screen is the panel. It's shown there then.
    static Pointi carried; // Where the stylus drags it, or (-1, -1).
    static uint64_t pointerUntil; // The pointer on the top screen goes away when it hasn't been used for a while.
    static bool pointerVisible();
    enum { INFO_WANTED = -2 };
    static int info; // Actor whose details are shown, or -1.
    static int target; // Actor that gets attacked, or -1.
    // While a spell waits for its target, both screens stay as they are.
    static bool aiming();
    static bool aimsAtHeroes(), aimsAtActors();
    static int hero; // One of the party that would get it, chosen with the d-pad. -1 as long as nobody uses it.
    static Pointi aimAt; // Where the stylus holds the cross for a spell on the bottom screen, or (-1, -1).
    static int over; // Who of the party is under it, or -1.
    static bool awakes(); // Reanimate, which works on what is dead.
    static int locked; // Actor that was chosen with the d-pad, or -1.
    static std::vector<std::pair<float, int>> seen; // All that could be the target, with their places from left to right.
    static bool nextTarget(int step);
    static int pressed; // Button, or -1.
    static bool active() { return layout() != LAYOUT_NONE; }
    static int buttonAt(Pointi screen);
    /** @return Position on the canvas, or (-1, -1) if there's nothing. */
    static Pointi toCanvas(Pointi screen);
};
