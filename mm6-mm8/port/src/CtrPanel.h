#pragma once
// What the bottom screen shows: parts of the game's picture at a useful size, plus buttons made of the game's own graphics.
#include <cstdint>
#include <span>
#include <vector>
#include "Library/Geometry/Rect.h"

struct CtrPanelPart { Recti canvas, screen; };
enum CtrPanelAction { PANEL_ATTACK, PANEL_SPELL, PANEL_USE, PANEL_BOOK, PANEL_CHARACTER, PANEL_MAP, PANEL_QUESTS, PANEL_REST, PANEL_VIEW, PANEL_TURNS, PANEL_MENU, PANEL_BACK, PANEL_GUIDE, PANEL_SCROLL, PANEL_QUICK, PANEL_YES };
struct CtrPanelButton { CtrPanelAction action; const char *label, *key, *icon; Recti screen; };

inline constexpr Recti ctrMainArea = {8, 8, 460, 344}; // The view, or the main part of a window.

inline constexpr Recti ctrPanelMap = {756, 242, 102, 111}; // On the canvas.
inline constexpr Sizei ctrMapSize6 = {113, 88}; // As it is under the arch of MM6.
inline constexpr Sizei ctrMapSize8 = {122, 84}; // In the frame of MM8.
inline constexpr Recti ctrPad7 = {3, 3, 102, 111}; // MM7 and MM8.
inline Recti ctrPad = ctrPad7; // The map, which moves the pointer on the top screen. Or what's in the hand.
inline Recti ctrZoom = {8, 99, 92, 15}; // Compass and zoom, over the lower edge of the map.
inline Recti ctrHirelings = {108, 0, 44, 116};
inline Recti ctrPurse = {0, 117, 153, 32}; // Food & gold.
inline Recti ctrDrop = {42, 88, 58, 22}; // Throws away what's in the hand.
inline constexpr CtrPanelPart ctrPanelParts[] = {
    // Nearly all of it at its own size, so that nothing gets blurred.
    {{673, 240, 36, 200}, {0, 0, 320, 240}}, // Stone, see CtrRenderer::drawBorder.
    {ctrPanelMap, ctrPad7},
    {{516, 134, 76, 15}, {16, 99, 76, 15}}, // Compass and zoom.
    {{485, 151, 65, 78}, {108, 3, 44, 52}}, {{561, 151, 65, 78}, {108, 58, 44, 52}}, // Hirelings.
    {{472, 309, 38, 32}, {0, 117, 38, 32}}, {{522, 309, 31, 32}, {38, 117, 31, 32}}, {{553, 309, 84, 32}, {69, 117, 84, 32}}, // Food & gold, without the empty middle.
    {{470, 0, 169, 9}, {151, 0, 169, 9}}, {{470, 340, 169, 140}, {151, 9, 169, 140}}, // The books, and the four buttons below them.
    {{22, 381, 77, 92}, {0, 149, 77, 92}}, {{102, 381, 3, 92}, {77, 149, 3, 92}}, // Characters, a bit closer together.
    {{137, 381, 77, 92}, {80, 149, 77, 92}}, {{217, 381, 3, 92}, {157, 149, 3, 92}},
    {{250, 381, 77, 92}, {160, 149, 77, 92}}, {{331, 381, 3, 92}, {237, 149, 3, 92}},
    {{365, 381, 77, 92}, {240, 149, 77, 92}}, {{447, 381, 3, 92}, {317, 149, 3, 92}},
};

// The world, as large as possible.
inline constexpr CtrPanelPart ctrViewParts[] = {{ctrMainArea, {0, 0, 320, 240}}};

// To play on the bottom screen: the world, small portraits on top of it, and hardly anything else. The rest is on the top screen, see CtrRenderer::drawInfo.
inline constexpr CtrPanelPart ctrPlayParts[] = {{ctrMainArea, {0, 0, 320, 240}},
    {{8, 376, 115, 104}, {4, 193, 50, 45}}, {{123, 376, 115, 104}, {58, 193, 50, 45}}, {{238, 376, 115, 104}, {112, 193, 50, 45}}, {{353, 376, 115, 104}, {166, 193, 50, 45}}};
inline constexpr CtrPanelButton ctrPlayButtons[] = {{PANEL_VIEW, "", "", "own-swap", {278, 0, 42, 32}}};
inline constexpr CtrPanelButton ctrTargetButtons[] = {{PANEL_BACK, "Cancel", "B", "", {240, 0, 80, 26}}};
inline constexpr Recti ctrInfoMap = {756, 242, 148, 138}; // On the canvas.

inline constexpr CtrPanelButton ctrTitleButtons[] = {{PANEL_VIEW, "", "", "", {6, 197, 44, 37}}, {PANEL_GUIDE, "", "", "", {270, 197, 44, 37}}};

// While talking: who it is, answers and characters. The scene and the text are on the top screen. Text keeps its size.
inline constexpr CtrPanelPart ctrTalkParts[] = {
    {{673, 240, 36, 200}, {0, 0, 320, 240}}, // Stone.
    {{476, 149, 160, 186}, {160, 0, 160, 186}}, // Answers.
    {{476, 0, 160, 149}, {0, 0, 160, 149}}, // Who it is.
    {{8, 376, 115, 104}, {26, 150, 50, 45}}, {{123, 376, 115, 104}, {84, 150, 50, 45}}, {{238, 376, 115, 104}, {26, 195, 50, 45}}, {{353, 376, 115, 104}, {84, 195, 50, 45}}, // Characters.
};
inline constexpr CtrPanelPart ctrListenParts[] = { // Without answers.
    {{673, 240, 36, 200}, {0, 0, 320, 240}},
    {{476, 0, 160, 149}, {80, 0, 160, 149}},
    {{8, 376, 115, 104}, {38, 150, 58, 52}}, {{123, 376, 115, 104}, {100, 150, 58, 52}}, {{238, 376, 115, 104}, {162, 150, 58, 52}}, {{353, 376, 115, 104}, {224, 150, 58, 52}},
};
inline constexpr CtrPanelButton ctrTalkButtons[] = {{PANEL_BACK, "Back", "", "", {162, 190, 156, 48}}};
inline constexpr CtrPanelButton ctrAskButtons[] = {{PANEL_YES, "OK", "", "", {6, 204, 151, 34}}, {PANEL_BACK, "Cancel", "", "", {163, 204, 151, 34}}}; // Ways into and out of a map.
inline constexpr CtrPanelButton ctrListenButtons[] = {{PANEL_BACK, "Continue", "", "", {80, 204, 160, 34}}};
inline constexpr Recti ctrTalkTop = {8, 40, 460, 276};

inline constexpr Recti ctrWideView = {8, 42, 460, 276}; // What's shown of the world on the top screen.
inline constexpr CtrPanelPart ctrCardsTop = {{0, 0, 640, 326}, {0, 18, 400, 204}}; // Arcomage without the cards in the hand, which are on the bottom.

// The spell book has two more buttons in the corner of the picture.
inline constexpr CtrPanelPart ctrBookParts[] = {{ctrMainArea, {21, 0, 278, 208}}, {{470, 446, 170, 34}, {75, 208, 170, 32}},
    {{673, 240, 36, 240}, {0, 0, 21, 240}}, {{673, 240, 36, 240}, {299, 0, 21, 240}}, {{673, 440, 36, 32}, {21, 208, 54, 32}}, {{673, 440, 36, 32}, {245, 208, 54, 32}}}; // Stone around it, see CtrRenderer::drawBorder.

enum CtrPanelLayout { LAYOUT_NONE, LAYOUT_GAME, LAYOUT_TALK, LAYOUT_VIEW, LAYOUT_LOOK, LAYOUT_TARGET, LAYOUT_PAGE, LAYOUT_BOOK, LAYOUT_CARDS, LAYOUT_INN, LAYOUT_SAVES, LAYOUT_STATS, LAYOUT_SKILLS, LAYOUT_INVENTORY, LAYOUT_TITLE, LAYOUT_CHEST, LAYOUT_SHOP, LAYOUT_BOOKS, LAYOUT_AWARDS, LAYOUT_REST, LAYOUT_QUICK, LAYOUT_PARTY, LAYOUT_OPTIONS, LAYOUT_CREDITS, LAYOUT_BEACON, LAYOUT_PORTAL }; // The last two: Lloyd's Beacon and Town Portal.

struct CtrPanel {
    static CtrPanelLayout layout();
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
