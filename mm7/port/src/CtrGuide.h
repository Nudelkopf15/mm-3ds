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
inline constexpr Recti BUTTON = {234, 162, 76, 25}; // On the bottom screen, among the options.
bool isOpen();
bool isOffered(); // Whether there's a button for it at the moment.
void open(int page = 1);
void close();
void input(unsigned down, unsigned held); // Instead of the game.
int page();
inline constexpr Recti PREVIOUS = {16, 168, 100, 34}, EXIT = {119, 198, 82, 42}, NEXT = {204, 168, 100, 34}; // On the bottom screen.
inline constexpr Recti SETTINGS = {165, 128, 139, 26}, BACK = {16, 197, 190, 32}; // Into the options and out of them.
inline constexpr int OPTIONS = 5;
Recti chapterButton(int chapter);
Recti optionButton(int row);
Recti optionsExit();
std::string optionValue(int row);
extern int row; // Of the options.
}

/** Turns the party by how the console is turned. Call once per frame. */
void ctrGyroLook(float seconds);
