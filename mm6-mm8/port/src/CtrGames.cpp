#include "CtrGames.h"
#include "CtrMarble.h"
#include "CtrGuide.h"
#include <algorithm>
#include <vector>
#include "Engine/Party.h"
#include "Engine/EngineGlobals.h"
#include "GUI/UI/UIGame.h"
#include "Utility/GameVariant.h"

static constexpr CtrPanelPart STONE = {{673, 240, 36, 200}, {0, 0, 320, 240}}; // See CtrRenderer::drawBorder.
static constexpr int SHIELDS[] = {0, 110, 208, 305, 403};

int ctrHeroes() { return isMm8() ? std::clamp(int(pParty->pCharacters.size()), 1, 5) : 4; }

Recti ctrPortrait(int i) {
    static constexpr int MM7[] = {26, 141, 254, 369}, MM6[] = {18, 131, 244, 356};
    if (isMm8()) return {MM8_PORTRAIT_X[i] - 7, 388, 69, 92}; // With all of the light in its corner.
    if (isMm6()) return {MM6[i], 377, 67, 90};
    return {MM7[i], 381, 73, 92};
}

int ctrHeroAt(int x) {
    const int i = isMm6() ? mm6panel::hero(x) : x / (isMm8() ? 64 : 80);
    return x >= 0 && i < ctrHeroes() ? i : -1;
}

void ctrPlaceHall() {
    if (isMm8()) { ctrPad = {16, 15, 122, 84}; ctrZoom = {137, 0, 21, 115}; ctrHirelings = {}; ctrPurse = {0, 117, 197, 22}; ctrDrop = {48, 66, 58, 22}; }
    ctrGuide::BUTTON = isMm8() ? Recti(214, 160, 92, 25) : Recti(234, 162, 76, 25); ctrGuide::PREVIOUS = {16, 168, 100, 34}; ctrGuide::EXIT = {119, 198, 82, 42}; ctrGuide::NEXT = {204, 168, 100, 34};
    ctrGuide::SETTINGS = {165, 128, 139, 26}; ctrGuide::BACK = {16, 197, 190, 32};
}

void ctrPlaceMm6() {
    ctrPad = mm6panel::arch;
    ctrZoom = {}; // At both sides of the arch, see `mm6Fixed`.
    ctrHirelings = {127, 4, 61, 144};
    ctrPurse = {12, 112, 113, 38};
    ctrDrop = {39, 84, 58, 22};
    ctrGuide::BUTTON = {251, 148, 56, 41}; ctrGuide::PREVIOUS = {16, 170, 100, 34}; ctrGuide::EXIT = {122, 196, 76, 44}; ctrGuide::NEXT = {204, 170, 100, 34};
    ctrGuide::SETTINGS = {165, 128, 139, 26}; ctrGuide::BACK = {16, 196, 190, 34};
}

static constexpr int MM6_BARS[] = {92, 205, 318, 431};

// Everybody with their bars and the light, but without the marble around them: portraits and lights are ovals, see `CtrRenderer::fromCanvas`.
void ctrMm6Hero(std::vector<CtrPanelPart> *parts, int i, int x, int y) {
    const Recti from = ctrPortrait(i);
    parts->push_back({{MM6_BARS[i] - 2, 379, 21, 90}, {x + 55, y, 17, 74}}); // With the hollow in the marble that they are in.
    parts->push_back({from, {x, y, 55, 74}});
    parts->push_back({{from.x + 59, 377, 10, 13}, {x + 46, y - 1, 9, 12}});
}
static void addMm6Party(std::vector<CtrPanelPart> *parts) { for (int i = 0; i < 4; i++) ctrMm6Hero(parts, i, mm6panel::partyX + i * mm6panel::partyStep, mm6panel::partyY); }

static constexpr CtrPanelPart mm6Fixed[] = {
    STONE,
    {{ctrPanelMap.x, ctrPanelMap.y, mm6panel::map.w, mm6panel::map.h}, mm6panel::map}, // Under the arch, and all others on top of it: see `CtrRenderer::drawPanel`.
    {{489, 146, 68, 78}, mm6panel::windows[0]}, {{559, 146, 68, 78}, mm6panel::windows[1]}, // Hirelings.
    {{488, 258, 139, 95}, mm6panel::books},
    // Only for the stylus, see `CtrRenderer::drawMm6Extras`.
    {{498, 41, 16, 16}, {12, 18, 30, 32}}, {{596, 41, 16, 16}, {95, 18, 30, 32}}, // Zoom.
    {{492, 398, 27, 62}, {190, 86, 29, 64}}, {{526, 398, 27, 62}, {219, 86, 29, 64}}, {{560, 398, 28, 62}, {248, 86, 29, 64}}, {{594, 398, 27, 62}, {277, 86, 31, 64}},
};

static std::vector<CtrPanelPart> mm6Parts;
static std::span<const CtrPanelPart> mm6All() {
    if (mm6Parts.empty()) {
        addMm6Party(&mm6Parts);
        mm6Parts.insert(mm6Parts.begin(), std::begin(mm6Fixed), std::end(mm6Fixed) - 6);
        mm6Parts.insert(mm6Parts.end(), std::end(mm6Fixed) - 6, std::end(mm6Fixed));
    }
    return mm6Parts;
}

int ctrTouchOnly(std::span<const CtrPanelPart> parts) { return !mm6Parts.empty() && parts.data() == mm6Parts.data() ? 6 : 0; }

// A small picture of a character, 45 pixels high. The bars keep their width, otherwise no two of them look the same.
static void addSmall(std::vector<CtrPanelPart> *parts, int i, int x, int y) {
    if (isMm6()) {
        parts->push_back({ctrPortrait(i), {x, y, 34, 45}});
        parts->push_back({{MM6_BARS[i], 380, 17, 87}, {x + 35, y + 1, 17, 43}});
    } else {
        parts->push_back({ctrPortrait(i), {x, y, 34, 45}});
        parts->push_back({{MM8_PORTRAIT_X[i] + 65, 428, 11, 52}, {x + 35, y + 6, 11, 38}});
    }
}

// Five places as in the game, those without a character have a shield. The pictures always are as large as in the game.
static Pointi mm8Face(int i) { return {3 + i * 64, 153}; }
Recti ctrMm8Bar(int i, bool mana) {
    const Pointi at = mm8Face(i);
    return {at.x, at.y + 81 + mana * 5, 59, 3};
}
static void addMm8Party(std::vector<CtrPanelPart> *parts) {
    for (int i = 0; i < ctrHeroes(); i++) parts->push_back({ctrPortrait(i), {mm8Face(i) - Pointi(7, 1), Sizei(69, 92)}});
}

std::span<const CtrPanelPart> ctrGameParts() {
    if (isMm6()) return mm6All();
    static std::vector<CtrPanelPart> parts;
    parts = {STONE, {ctrPanelMap, ctrPad}, {{623, 374, 15, 17}, {137, 0, 21, 30}}, {{623, 459, 15, 17}, {137, 85, 21, 30}}}; // The bright sun and the dark sun. How it's drawn: CtrHall.inl.
    addMm8Party(&parts);
    return parts;
}

std::span<const CtrPanelButton> ctrGameButtons() {
    static constexpr CtrPanelButton mm8Buttons[] = {
        {PANEL_BOOK, "", "", "", {160, 0, 53, 57}}, {PANEL_QUESTS, "", "", "", {213, 0, 53, 57}}, {PANEL_MAP, "", "", "", {266, 0, 54, 57}},
        {PANEL_REST, "", "", "", {160, 58, 53, 58}}, {PANEL_QUICK, "", "", "", {213, 58, 53, 58}}, {PANEL_MENU, "", "", "", {266, 58, 54, 58}}}; // See `CtrRenderer::drawMm8Extras`.
    if (isMm8()) return mm8Buttons;
    return {};
}

std::span<const CtrPanelPart> ctrGamePlayParts() {
    static std::vector<CtrPanelPart> parts;
    parts = {{ctrMainArea, {0, 0, 320, 240}}};
    for (int i = 0; i < ctrHeroes(); i++) addSmall(&parts, i, 4 + i * (isMm6() ? 56 : 50), 192);
    return parts;
}

std::span<const CtrPanelPart> ctrGameInfoParts() {
    static constexpr CtrPanelPart mm6[] = {{ctrInfoMap, {8, 8, 148, 138}}, {{490, 147, 65, 78}, {164, 8, 56, 67}}, {{560, 147, 65, 78}, {164, 79, 56, 67}}, {{489, 260, 135, 89}, {240, 8, 135, 80}}, {{483, 353, 148, 31}, {234, 92, 148, 31}}};
    static constexpr CtrPanelPart mm8[] = {{ctrInfoMap, {8, 8, 148, 138}}, {Recti(ctrFigure, Sizei(64, 64)), {190, 14, 64, 64}}, {Recti(ctrSkull, Sizei(64, 64)), {300, 14, 64, 64}}, {Recti(ctrPurse8, Sizei(170, 29)), {192, 92, 170, 29}}};
    if (isMm8()) return mm8;
    return mm6;
}

std::span<const CtrPanelPart> ctrGameTalkParts(bool answers) {
    static std::vector<CtrPanelPart> parts;
    parts = {STONE};
    if (isMm6()) { // Two panels, and the characters as large as they always are.
        if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG) parts.push_back({{ctrPanelMap.x, ctrPanelMap.y, mm6panel::map.w, mm6panel::map.h}, mm6panel::map});
        else if (answers) { parts.push_back({{485, 1, 144, 146}, {14, 4, 144, 146}}); parts.push_back({{485, 146, 144, 146}, {162, 4, 144, 146}}); }
        else parts.push_back({{484, 0, 146, 148}, {87, 4, 146, 148}});
        addMm6Party(&parts);
        return parts;
    }
    if (current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG) parts.push_back({ctrPanelMap, ctrPad});
    else {
        parts.push_back({{478, 0, 154, 142}, {4, 3, 154, 142}});
        if (answers) parts.push_back({{478, 145, 154, 142}, {162, 3, 154, 142}});
    }
    addMm8Party(&parts);
    return parts;
}

Recti ctrGoodsArea() { return !isMm8() || current_screen_type == SCREEN_CHEST ? Recti(8, 8, 460, 344) : current_screen_type == SCREEN_CHEST_INVENTORY ? Recti(4, 28, 460, 344) : Recti(8, 23, 460, 344); }

// Many windows of MM8 cover the whole picture.
std::span<const CtrPanelPart> ctrGamePageParts() {
    static constexpr CtrPanelPart whole[] = {{{0, 0, 640, 480}, {0, 0, 320, 240}}};
    if (isMm8() && current_screen_type != SCREEN_CHARACTERS && current_screen_type != SCREEN_GAME) return whole;
    return ctrViewParts;
}

std::span<const CtrPanelPart> ctrGameBookParts() {
    static constexpr CtrPanelPart mm6[] = {{{8, 10, 460, 342}, {0, 0, 320, 240}}, // The rows above are the frame of the game.
         {{301, 332, 55, 17}, {176, 223, 55, 17}}, {{360, 332, 55, 17}, {233, 223, 55, 17}}};
    static constexpr CtrPanelPart mm8[] = {{{0, 0, 640, 480}, {0, 0, 320, 240}}, {{2, 379, 34, 46}, {0, 154, 32, 42}}, {{2, 430, 34, 44}, {0, 198, 32, 42}}}; // Its two buttons, a bit larger.
    if (isMm6()) return mm6;
    return mm8;
}

// Portraits in two rows, the party and the three buttons below them. The top screen shows who it is.
std::span<const CtrPanelPart> ctrInnParts(bool top) {
    static constexpr CtrPanelPart above[] = {{{184, 40, 268, 254}, {6, 0, 268, 240}}, {{467, 23, 173, 343}, {279, 0, 121, 240}}};
    if (top) return above;
    static std::vector<CtrPanelPart> parts;
    parts = {STONE};
    const int waiting = int(pParty->mm8InnCharacters.size());
    for (int i = 0; i < 8; i++) parts.push_back({{i % 2 ? 97 : 32, 46 + 75 * (i / 2), 63, 73}, {28 + i % 4 * 67, 3 + i / 4 * 76, 63, 73}});
    if (waiting > 8) { parts.push_back({{8, 45, 17, 17}, {2, 26, 24, 24}}); parts.push_back({{8, 324, 17, 17}, {2, 102, 24, 24}}); }
    for (int i = 0, n = ctrHeroes(); i < n; i++) parts.push_back({ctrPortrait(i), {4 + i * 47, 168, 44, 58}});
    const bool dismiss = pParty->hasActiveCharacter() && pParty->activeCharacterIndex() > 0;
    for (int i = 0; i < 3; i++) if (i == 0 ? waiting > 0 : i == 2 || dismiss) parts.push_back({{520, i == 0 ? 380 : i == 1 ? 420 : 450, 75, 26}, {242, 157 + i * 27, 75, 26}});
    return parts;
}
