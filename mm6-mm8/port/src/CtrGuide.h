#pragma once
#include <string>
#include "Library/Geometry/Rect.h"

struct CtrTexture;

/**
 * Explains the controls, as one more book of the game: its text is on the top screen, its chapters are on the bottom one. See CtrRenderer::drawGuide.
 * The last page has the options that only exist on the 3DS.
 */
struct CtrOptions {
    bool gyro = false, reverseX = false, reverseY = false;
    int gyroSpeed = 1; // 0 to 3.
    void load();
    void save() const;
};
extern CtrOptions ctrOptions;

namespace ctrGuide {
inline constexpr int PAGES = 10, CHAPTERS = PAGES - 1; // The options come last, and aren't a chapter.
inline Recti BUTTON = {6, 206, 151, 30}; // On the bottom screen, among the options. MM6 has its own places for all of them, see `ctrPlaceMm6`.
bool isOpen();
bool isOffered(); // Whether there's a button for it at the moment.
void open(int page = 1);
void close();
void input(unsigned down, unsigned held); // Instead of the game.
int page();
inline Recti PREVIOUS = {5, 208, 100, 29}, EXIT = {110, 208, 100, 29}, NEXT = {215, 208, 100, 29}; // On the bottom screen.
inline Recti SETTINGS = {5, 166, 310, 29}, BACK = {5, 208, 205, 29}; // Into the options and out of them.
inline constexpr int OPTIONS = 5;
Recti chapterButton(int chapter);
Recti optionButton(int row);
Recti optionsExit();
std::string optionValue(int row);
extern int row; // Of the options.
}

/** Turns the party by how the console is turned. Call once per frame. */
void ctrGyroLook(float seconds);
