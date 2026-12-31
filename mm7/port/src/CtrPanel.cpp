#include "CtrPanel.h"
#include "CtrRenderer.h"
#include "GUI/UI/UICredits.h"
#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include "Arcomage/Arcomage.h"
#include "Engine/Engine.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Objects/NPC.h"
#include "Engine/Party.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "GUI/GUIWindow.h"
#include "GUI/UI/UIHouses.h"
#include "GUI/UI/UISpell.h"
#include "GUI/GUIProgressBar.h"
#include "Engine/Spells/CastSpellInfo.h"

int CtrPanel::frame = 0;
bool CtrPanel::resting = false;
int CtrPanel::pressed = -1, CtrPanel::target = -1;
Pointi CtrPanel::carried = {-1, -1};
uint64_t CtrPanel::pointerUntil = 0;
bool CtrPanel::pointerVisible() { if (!pointerUntil) return false; if (svcGetSystemTick() >= pointerUntil && !aiming()) { pointerUntil = 0; return false; } return layout() == LAYOUT_GAME && !holding(); }
bool CtrPanel::holding() { return pParty && pParty->pPickedItem.itemId != ITEM_NULL && layout() == LAYOUT_GAME; }
int CtrPanel::chosen = -1;
int CtrPanel::hero = -1, CtrPanel::locked = -1, CtrPanel::over = -1;
Pointi CtrPanel::aimAt = {-1, -1};
bool CtrPanel::awakes() { return pGUIWindow_CastTargetedSpell && pGUIWindow_CastTargetedSpell->spellInfo()->uSpellID == SPELL_DARK_REANIMATE; }
std::vector<std::pair<float, int>> CtrPanel::seen;
bool CtrPanel::aiming() { return pGUIWindow_CastTargetedSpell && current_screen_type == SCREEN_GAME && mode != 1 && layout() == LAYOUT_GAME; }
bool CtrPanel::aimsAtHeroes() { return aiming() && (dynamic_cast<TargetedSpellUI_Character *>(pGUIWindow_CastTargetedSpell.get()) || dynamic_cast<TargetedSpellUI_ActorOrCharacter *>(pGUIWindow_CastTargetedSpell.get())); }
bool CtrPanel::aimsAtActors() { // Healing somebody else is nothing anybody wants, but it would happen all the time by mistake.
    return aiming() && (dynamic_cast<TargetedSpellUI_Actor *>(pGUIWindow_CastTargetedSpell.get()) || awakes() && dynamic_cast<TargetedSpellUI_ActorOrCharacter *>(pGUIWindow_CastTargetedSpell.get()));
}
bool CtrPanel::nextTarget(int step) {
    if (seen.empty()) return false;
    std::ranges::sort(seen);
    auto now = std::ranges::find(seen, target, &std::pair<float, int>::second);
    int i = now == seen.end() ? 0 : std::clamp<int>(int(now - seen.begin()) + step, 0, int(seen.size()) - 1);
    locked = seen[i].second;
    return true;
}
int CtrPanel::info = -1;

extern InputAction currently_selected_action_for_binding;

std::vector<Recti> CtrPanel::choices() {
    std::vector<Recti> result;
    const CtrPanelLayout l = layout();
    if (l != LAYOUT_TITLE && l != LAYOUT_SAVES && l != LAYOUT_STATS && l != LAYOUT_SKILLS && l != LAYOUT_BOOKS && l != LAYOUT_AWARDS && l != LAYOUT_REST && l != LAYOUT_QUICK && l != LAYOUT_PARTY && l != LAYOUT_OPTIONS && l != LAYOUT_CREDITS) return result;
    if (l == LAYOUT_OPTIONS && current_screen_type == SCREEN_KEYBOARD_OPTIONS && currently_selected_action_for_binding != INPUT_ACTION_INVALID) return result; // The next one is what it's for.
    for (const CtrPanelButton &button : buttons()) result.push_back(button.screen);
    for (const CtrPanelPart &part : pageParts()) if (l != LAYOUT_OPTIONS || part.canvas.h != 17) result.push_back(part.screen); // Not the sliders themselves.
    return result;
}

bool CtrPanel::looking = false, CtrPanel::touched = false;
Pointi CtrPanel::stylus = {-1, -1};
int CtrPanel::mode = 0;

static constexpr const char *MODE_FILE = "/3ds/mm7/layout3ds.txt";

void CtrPanel::setMode(int value) {
    mode = value;
    if (FILE *f = fopen(MODE_FILE, "w")) { fprintf(f, "%d\n", mode); fclose(f); }
}

void CtrPanel::loadMode() {
    if (FILE *f = fopen(MODE_FILE, "r")) { if (fscanf(f, "%d", &mode) != 1 || mode < 0 || mode > 1) mode = 0; fclose(f); }
}


bool CtrPanel::mayRest() {
    static int last = 0;
    extern bool isHoldingMouseRightButton();
    if (current_screen_type != SCREEN_GAME || layout() != LAYOUT_GAME || frame - last > 1 || pGUIWindow_CastTargetedSpell || isHoldingMouseRightButton() || holding() || pressed >= 0 || GetCurrentMenuID() != MENU_NONE) {
        last = frame;
        return false;
    }
    return true;
}

static bool asking() { return current_screen_type == SCREEN_CHANGE_LOCATION || current_screen_type == SCREEN_INPUT_BLV; } // Whether to go to another map.
bool CtrPanel::hears() { return pGUIWindow_BranchlessDialogue != nullptr && !asking() && layout() == LAYOUT_TALK; }
static bool onlyListening() { // Also to somebody who has nothing to choose from.
    return pGUIWindow_BranchlessDialogue != nullptr || asking() || current_screen_type == SCREEN_NPC_DIALOGUE && pDialogueWindow && pDialogueWindow->pNumPresenceButton == 0;
}
CtrPanelLayout CtrPanel::layout() {
    const bool record = current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_SHOP_INVENTORY; // The latter while buying.
    if (pArcomageGame && pArcomageGame->_gameInProgress) return LAYOUT_CARDS;
    if ((current_screen_type == SCREEN_LOADGAME || current_screen_type == SCREEN_SAVEGAME) && pGUIWindow_CurrentMenu && (pGUIWindow_CurrentMenu->eWindowType == WINDOW_LOAD || pGUIWindow_CurrentMenu->eWindowType == WINDOW_SAVE) &&
        !(pGameLoadingUI_ProgressBar && pGameLoadingUI_ProgressBar->IsActive())) return LAYOUT_SAVES;
    if (engine && GUICredits::shown && current_screen_type == SCREEN_CREATORS) return LAYOUT_CREDITS;
    if (engine && GetCurrentMenuID() == MENU_MAIN && current_screen_type != SCREEN_LOADGAME && !(pGameLoadingUI_ProgressBar && pGameLoadingUI_ProgressBar->IsActive()) &&
        std::ranges::any_of(lWindowList, [](GUIWindow *window) { return window->eWindowType == WINDOW_MAIN_MENU; })) return LAYOUT_TITLE;
    if (engine && current_screen_type == SCREEN_PARTY_CREATION && pGUIWindow_CurrentMenu && pGUIWindow_CurrentMenu->eWindowType == WINDOW_PARTY_CREATION && pParty && !(pGameLoadingUI_ProgressBar && pGameLoadingUI_ProgressBar->IsActive())) return LAYOUT_PARTY;
    if (!engine || !pParty || uGameState != GAME_STATE_PLAYING && uGameState != GAME_STATE_STARTING_NEW_GAME && current_screen_type != SCREEN_HOUSE || uCurrentlyLoadedLevelType == LEVEL_NULL ||
        pGameLoadingUI_ProgressBar && pGameLoadingUI_ProgressBar->IsActive())
        return LAYOUT_NONE;
    if (current_screen_type == SCREEN_GAME) {
        if (uGameState != GAME_STATE_PLAYING) return LAYOUT_NONE;
        if (looking) return LAYOUT_LOOK;
        if (pGUIWindow_CastTargetedSpell && mode == 1) return LAYOUT_TARGET;
        return mode == 1 ? LAYOUT_VIEW : LAYOUT_GAME;
    }
    if (current_screen_type == SCREEN_CASTING && pGUIWindow_CastTargetedSpell && current_character_screen_window == WINDOW_CHARACTER_INVENTORY && pParty->hasActiveCharacter()) return LAYOUT_INVENTORY; // A spell for an item.
    if (record && current_character_screen_window == WINDOW_CHARACTER_INVENTORY && !pGUIWindow_CastTargetedSpell && pParty->hasActiveCharacter()) return LAYOUT_INVENTORY;
    if (record && current_character_screen_window == WINDOW_CHARACTER_STATS && !pGUIWindow_CastTargetedSpell && pParty->hasActiveCharacter()) return LAYOUT_STATS;
    if (record && current_character_screen_window == WINDOW_CHARACTER_SKILLS && !pGUIWindow_CastTargetedSpell && pParty->hasActiveCharacter()) return LAYOUT_SKILLS;
    if ((current_screen_type == SCREEN_CHEST || current_screen_type == SCREEN_CHEST_INVENTORY) && pParty->hasActiveCharacter()) return LAYOUT_CHEST;
    if (pGUIWindow_CastTargetedSpell) return LAYOUT_NONE; // The other parts of the window are needed.
    if (asking() || current_screen_type == SCREEN_BRANCHLESS_NPC_DIALOG) return LAYOUT_TALK;
    if (current_screen_type == SCREEN_NPC_DIALOGUE)
        return LAYOUT_TALK;
    if (current_screen_type == SCREEN_HOUSE && window_SpeakInHouse) {
        DialogueId dialogue = window_SpeakInHouse->currentDialogue(); // Goods have to be touched.
        bool goods = dialogue == DIALOGUE_SHOP_BUY_STANDARD || dialogue == DIALOGUE_SHOP_BUY_SPECIAL || dialogue == DIALOGUE_SHOP_SELL || dialogue == DIALOGUE_SHOP_IDENTIFY ||
            dialogue == DIALOGUE_SHOP_REPAIR || dialogue == DIALOGUE_SHOP_6 || dialogue == DIALOGUE_GUILD_BUY_BOOKS;
        return goods && pParty->hasActiveCharacter() ? LAYOUT_SHOP : LAYOUT_TALK;
    }
    if (current_screen_type == SCREEN_SPELL_BOOK) return LAYOUT_BOOK;
    if (pGUIWindow_CurrentMenu) {
        const WindowType type = pGUIWindow_CurrentMenu->eWindowType;
        if (current_screen_type == SCREEN_BOOKS && (type == WINDOW_QUEST_BOOK || type == WINDOW_AUTONOTES_BOOK || type == WINDOW_MAPS_BOOK || type == WINDOW_CALENDAR_BOOK || type == WINDOW_JOURNAL_BOOK)) return LAYOUT_BOOKS;
        if (record && current_character_screen_window == WINDOW_CHARACTER_AWARDS && pParty->hasActiveCharacter()) return LAYOUT_AWARDS;
        if (current_screen_type == SCREEN_REST) return LAYOUT_REST;
        if (type == WINDOW_GAME_MENU || type == WINDOW_GAME_OPTIONS || type == WINDOW_VIDEO_OPTIONS || type == WINDOW_KEY_MAPPING_OPTIONS) return LAYOUT_OPTIONS;
        if (current_screen_type == SCREEN_QUICK_REFERENCE) return LAYOUT_QUICK;
        if (type == WINDOW_LLOYDS_BEACON) return LAYOUT_BEACON;
        if (type == WINDOW_TOWN_PORTAL) return LAYOUT_PORTAL;
    }
    if (record && current_character_screen_window != WINDOW_CHARACTER_INVENTORY || current_screen_type == SCREEN_BOOKS || current_screen_type == SCREEN_REST ||
        current_screen_type == SCREEN_MENU || current_screen_type == SCREEN_OPTIONS || current_screen_type == SCREEN_KEYBOARD_OPTIONS || current_screen_type == SCREEN_VIDEO_OPTIONS || current_screen_type == SCREEN_SAVEGAME || current_screen_type == SCREEN_LOADGAME)
        return LAYOUT_PAGE;
    return LAYOUT_NONE;
}

extern std::array<ArcomagePlayer, 2> am_Players;
extern int current_player_num;

// The cards sit in one row in the game, see `DrawCards` in Arcomage.cpp. Here they are put into two, almost twice as large.
static std::span<const CtrPanelPart> cardParts() {
    static CtrPanelPart parts[11];
    int n = 0, cards = 0, slots = 0;
    parts[n++] = {{673, 240, 36, 200}, {0, 0, 320, 240}}; // Stone.
    const auto &hand = am_Players[current_player_num & 1].cards_at_hand;
    for (int i = 0; i < 10; i++) if (hand[i] != -1) { cards++; slots = i + 1; }
    int spacing = (640 - 96 * cards) / (cards + 1), columns = std::max(3, (slots + 1) / 2), cell = 320 / columns, w = std::min(cell - 6, 88), h = w * 4 / 3;
    for (int i = 0; i < slots; i++) {
        int x = spacing + i * (96 + spacing);
        if (hand[i] == -1 || x + 100 > 640) continue;
        const auto &shift = am_Players[current_player_num & 1].card_shift[i]; // They never lie quite straight.
        parts[n++] = {{x + shift.x, 327 + shift.y, 96, 128}, {i % columns * cell + (cell - w) / 2, i / columns * 120 + (120 - h) / 2, w, h}};
    }
    return {parts, size_t(n)};
}


std::span<const CtrPanelPart> CtrPanel::parts() {
    switch (layout()) {
    case LAYOUT_CARDS: return cardParts();
    case LAYOUT_TALK:
        if (hears()) { // All as usual, but without the books and the buttons below them.
            static const std::vector<CtrPanelPart> rest = [] { std::vector<CtrPanelPart> result; for (const CtrPanelPart &part : ctrPanelParts) if (!ctrBooks.contains(part.screen.center()) || part.screen.isEmpty()) result.push_back(part); return result; }();
            return rest;
        }
        return pageParts();
    case LAYOUT_LOOK: case LAYOUT_PAGE: return ctrViewParts;
    case LAYOUT_BOOK: return ctrBookParts;
    case LAYOUT_CHEST: case LAYOUT_SHOP: case LAYOUT_BOOKS: case LAYOUT_AWARDS: case LAYOUT_REST: case LAYOUT_QUICK: case LAYOUT_PARTY: case LAYOUT_OPTIONS: case LAYOUT_CREDITS:
    case LAYOUT_SAVES: case LAYOUT_STATS: case LAYOUT_SKILLS: case LAYOUT_INVENTORY: case LAYOUT_TITLE: case LAYOUT_BEACON: case LAYOUT_PORTAL: return pageParts();
    case LAYOUT_VIEW: case LAYOUT_TARGET: return ctrPlayParts;
    default: {
        FlatHirelings hirelings;
        hirelings.Prepare();
        if (layout() != LAYOUT_GAME || hirelings.Size() <= 2) return ctrPanelParts;
        static std::vector<CtrPanelPart> more(std::begin(ctrPanelParts), std::end(ctrPanelParts));
        if (more.size() == std::size(ctrPanelParts)) more.insert(more.end(), std::begin(ctrMoreHirelings), std::end(ctrMoreHirelings));
        return more;
    }
    }
}

std::span<const CtrPanelButton> CtrPanel::buttons() {
    switch (layout()) {
    case LAYOUT_TALK: return CtrRenderer::hallTalkButtons();
    case LAYOUT_TITLE: return ctrTitleButtons;
    case LAYOUT_VIEW: return ctrPlayButtons;
    case LAYOUT_TARGET: return ctrTargetButtons;
    default: return {};
    }
}

int CtrPanel::buttonAt(Pointi p) {
    std::span<const CtrPanelButton> all = buttons();
    for (size_t i = 0; i < all.size(); i++) if (all[i].screen.contains(p)) return int(i);
    return -1;
}

Pointi CtrPanel::toCanvas(Pointi p) {
    std::span<const CtrPanelPart> all = parts();
    for (size_t i = all.size(); i-- > 0;) if (const CtrPanelPart &part = all[i]; part.screen.contains(p)) // The last one is on top.
        return {part.canvas.x + (p.x - part.screen.x) * part.canvas.w / part.screen.w, part.canvas.y + (p.y - part.screen.y) * part.canvas.h / part.screen.h};
    return {-1, -1};
}
