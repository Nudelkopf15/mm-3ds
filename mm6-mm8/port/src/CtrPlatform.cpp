#include "CtrLog.h"
// Buttons, touch screen and clock of the 3DS. The touch screen acts as a mouse for the half size picture that it shows.
#include "Utility/GameVariant.h"
#include "CtrSprites.h"
#include "CtrGuide.h"
#include "Io/KeyboardActionMapping.h"
#include <array>
#include "Utility/Streams/OutputStream.h"
#include "Application/GameConfig.h"
#include "Engine/Resources/EngineFileSystem.h"
#include "CtrAudio.h"
#include <unistd.h>
#include "CtrPlatform.h"
#include <3ds.h>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <span>
#include <vector>
#include <utility>
#include "CtrPanel.h"
#include "GUI/UI/UIBranchlessDialogue.h"
#include "CtrGames.h"
#include "CtrRenderer.h"
#include "Engine/Engine.h"
#include "Engine/Objects/Actor.h"
#include "Engine/Objects/SpriteObject.h"
#include "Engine/Graphics/Vis.h"
#include "Engine/Party.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "GUI/GUIButton.h"
#include "GUI/UI/UISaveLoad.h"
#include "GUI/GUIMessageQueue.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/EngineGlobals.h"
#include "GUI/GUIWindow.h"
#include "Io/KeyboardInputHandler.h"
#include "Library/Platform/Interface/PlatformEventHandler.h"
#include "Library/Platform/Interface/PlatformEventLoop.h"
#include "Library/Platform/Interface/PlatformEvents.h"
#include "Library/Platform/Interface/PlatformWindow.h"

const char *ctrAnswer = nullptr;
bool ctrAnyParty = false;
static PlatformWindow *currentWindow = nullptr;

// Without L. There's no second stick on an Old 3DS, so left & right on the circle pad turn instead of strafing.

static constexpr std::pair<u32, PlatformKey> normalKeys[] = {
    {KEY_A, PlatformKey::KEY_GAMEPAD_A}, {KEY_B, PlatformKey::KEY_GAMEPAD_B}, {KEY_X, PlatformKey::KEY_GAMEPAD_X}, {KEY_Y, PlatformKey::KEY_GAMEPAD_Y},
    {KEY_R, PlatformKey::KEY_GAMEPAD_R1}, {KEY_START, PlatformKey::KEY_GAMEPAD_START},
    {KEY_DLEFT, PlatformKey::KEY_GAMEPAD_LEFT}, {KEY_DLEFT, PlatformKey::KEY_GAMEPAD_RIGHT}, // Both together switch backwards.
    {KEY_DRIGHT, PlatformKey::KEY_GAMEPAD_RIGHT}, {KEY_DUP, PlatformKey::KEY_GAMEPAD_UP}, {KEY_DDOWN, PlatformKey::KEY_GAMEPAD_DOWN},
    {KEY_CPAD_UP, PlatformKey::KEY_GAMEPAD_LEFTSTICK_UP}, {KEY_CPAD_DOWN, PlatformKey::KEY_GAMEPAD_LEFTSTICK_DOWN},
    {KEY_CPAD_LEFT, PlatformKey::KEY_GAMEPAD_RIGHTSTICK_LEFT}, {KEY_CPAD_RIGHT, PlatformKey::KEY_GAMEPAD_RIGHTSTICK_RIGHT},
};
// With L held.
static constexpr std::pair<u32, PlatformKey> shiftedKeys[] = {
    {KEY_CPAD_UP, PlatformKey::KEY_GAMEPAD_LEFTSTICK_UP}, {KEY_CPAD_DOWN, PlatformKey::KEY_GAMEPAD_LEFTSTICK_DOWN},
    {KEY_CPAD_LEFT, PlatformKey::KEY_GAMEPAD_LEFTSTICK_LEFT}, {KEY_CPAD_RIGHT, PlatformKey::KEY_GAMEPAD_LEFTSTICK_RIGHT},
    {KEY_DUP, PlatformKey::KEY_GAMEPAD_RIGHTSTICK_UP}, {KEY_DDOWN, PlatformKey::KEY_GAMEPAD_RIGHTSTICK_DOWN},
    {KEY_DLEFT, PlatformKey::KEY_Q}, {KEY_DRIGHT, PlatformKey::KEY_N}, // Quests and notes, see the keyboard's defaults.
    {KEY_X, PlatformKey::KEY_GAMEPAD_R2}, {KEY_B, PlatformKey::KEY_GAMEPAD_L2}, {KEY_Y, PlatformKey::KEY_GAMEPAD_R3}, // Fly up & down, land.
    {KEY_A, PlatformKey::KEY_I}, {KEY_R, PlatformKey::KEY_Z}, {KEY_START, PlatformKey::KEY_GAMEPAD_GUIDE}, // Passes the turn.
};

const char *ctrKeyName(PlatformKey key) {
    static constexpr std::pair<u32, std::array<const char *, 2>> names[] = {{KEY_A, {"A", "L+A"}}, {KEY_B, {"B", "L+B"}}, {KEY_X, {"X", "L+X"}}, {KEY_Y, {"Y", "L+Y"}}, {KEY_R, {"R", "L+R"}}, {KEY_START, {"START", "L+START"}},
        {KEY_DLEFT, {"Left", "L+Left"}}, {KEY_DRIGHT, {"Right", "L+Right"}}, {KEY_DUP, {"Up", "L+Up"}}, {KEY_DDOWN, {"Down", "L+Down"}},
        {KEY_CPAD_UP, {"Pad Up", "L+Pad Up"}}, {KEY_CPAD_DOWN, {"Pad Down", "L+Pad Dn"}}, {KEY_CPAD_LEFT, {"Pad Left", "L+Pad Lt"}}, {KEY_CPAD_RIGHT, {"Pad Right", "L+Pad Rt"}}};
    if (key == PlatformKey::KEY_NONE) return "-";
    if (key == PlatformKey::KEY_GAMEPAD_BACK) return "SELECT";
    if (key == PlatformKey::KEY_GAMEPAD_RIGHT) return "Right"; // The left one sends it, too.
    for (int shifted = 0; shifted < 2; shifted++)
        for (auto [bit, k] : shifted ? std::span<const std::pair<u32, PlatformKey>>(shiftedKeys) : std::span<const std::pair<u32, PlatformKey>>(normalKeys)) if (k == key)
            for (auto &[b, name] : names) if (b == bit) return name[shifted];
    return "-";
}

void ctrQuit() {
    if (engine && engine->config && ufs) try { engine->config->save(ufs->openForWriting("openenroth.ini").get()); } catch (...) {}
    ctrSprites::close();
    ctrAudioExit();
    ctrLogFinish();
    if (!aptShouldClose()) C3D_Fini(); // Waits for the picture that's still being drawn. When closed from the HOME menu it's long done, and the GPU isn't ours.
    gfxExit();
    _exit(0); // The system takes everything back at once. Tidying up piece by piece took minutes.
}

extern InputAction currently_selected_action_for_binding;
extern bool ctrNewSkill(Pointi at, Pointi before), ctrNewGoods(Pointi at, Pointi before); // CtrPages.cpp

class CtrEventLoop : public PlatformEventLoop {
 public:
    virtual void exec(PlatformEventHandler *handler) override {
        _quit = false;
        while (!_quit) { processMessages(handler); svcSleepThread(1000000); }
    }
    virtual void quit() override { _quit = true; }
    virtual void waitForMessages() override { gspWaitForVBlank(); }

    virtual void processMessages(PlatformEventHandler *handler) override {
        if (!aptMainLoop() && !_closing) {
            _closing = true;
            ctrQuit(); // Closed from the HOME menu. The GPU isn't ours anymore, so drawing even one more frame would wait forever.
        }
        askForText();
        hidScanInput();
        u32 down = hidKeysDown(), up = hidKeysUp(), held = hidKeysHeld();
        // Even a short tap shows the button that it's for: it lasts a tenth of a second at least.
        static u64 tapSince = 0; static touchPosition tap;
        static constexpr double TAP = 100;
        if (down & KEY_TOUCH) tapSince = svcGetSystemTick();
        if (held & KEY_TOUCH) hidTouchRead(&tap);
        else if (tapSince && svcGetSystemTick() - tapSince < TAP * CPU_TICKS_PER_MSEC) { held |= KEY_TOUCH; up &= ~KEY_TOUCH; }
        else tapSince = 0;
        CtrPanel::touched = held & KEY_TOUCH;
        if (ctrGuide::isOpen() || (down & KEY_TOUCH) && offersGuide() && !_pressed.size()) {
            if (ctrGuide::isOpen()) ctrGuide::input(down, held);
            else ctrGuide::open();
            _swallow = true;
            return;
        }
        if (_swallow) { // Whatever closed the guide must not do anything else.
            if (held) return;
            _swallow = false;
        }
        static u64 lastLook = 0;
        u64 look = svcGetSystemTick();
        ctrGyroLook((look - std::exchange(lastLook, look)) / CPU_TICKS_PER_MSEC / 1000);
        if (down & KEY_SELECT) { _selectUsed = false; _selectStart = svcGetSystemTick(); }
        bool longSelect = svcGetSystemTick() - _selectStart > 250 * CPU_TICKS_PER_MSEC;
        CtrPanel::looking = (held & KEY_SELECT) && longSelect || (held & KEY_TOUCH) && CtrPanel::looking; // Doesn't change under a finger.
        if ((held & KEY_SELECT) && (held & KEY_L) && (down & (KEY_L | KEY_SELECT))) { // Measurements on & off.
            CtrRenderer::overlayVisible = !CtrRenderer::overlayVisible;
            _selectUsed = true;
            down &= ~KEY_L;
        }
        choose(handler, down, held);
        aim(handler, down);
        // Changing the meaning of a button that's already held would be confusing, so L only counts for later ones.
        bool binding = currently_selected_action_for_binding != INPUT_ACTION_INVALID; // A new button for something is being chosen.
        bool shifted = (held & KEY_L) && (current_screen_type == SCREEN_GAME || binding);
        if (current_screen_type != SCREEN_GAME && uCurrentlyLoadedLevelType != LEVEL_NULL && !binding) { // Same as on PS2: the shoulder buttons switch characters in shops.
            if (down & KEY_L) _shoulderUsed = false; // Held while touching it's a right click, otherwise it switches characters.
            down &= ~KEY_L;
            if ((held & KEY_L) && (held & KEY_TOUCH)) _shoulderUsed = true;
            if ((up & KEY_L) && !_shoulderUsed) { _shoulderUsed = true; for (PlatformKey key : {PlatformKey::KEY_GAMEPAD_LEFT, keyboardActionMapping->gamepadKeyFor(INPUT_ACTION_NEXT_CHAR)}) sendKey(handler, EVENT_GAMEPAD_KEY_PRESS, key); for (PlatformKey key : {PlatformKey::KEY_GAMEPAD_LEFT, keyboardActionMapping->gamepadKeyFor(INPUT_ACTION_NEXT_CHAR)}) sendKey(handler, EVENT_GAMEPAD_KEY_RELEASE, key); }
            if (down & KEY_R) down |= KEY_DRIGHT;
            down &= ~(KEY_L | KEY_R);
            if (held & KEY_R) held |= KEY_DRIGHT;
        }
        // Loading takes a while and the first frames after it are long. Whoever still walks from before would end up somewhere else.
        if (u64 now = svcGetSystemTick(); std::exchange(_lastInput, now) + 700 * CPU_TICKS_PER_MSEC < now && _lastInput) {
            for (auto [_, key] : _pressed) sendKey(handler, EVENT_GAMEPAD_KEY_RELEASE, key);
            _pressed.clear();
        }
        for (size_t i = 0; i < _pressed.size();) {
            if (held & _pressed[i].first) { i++; continue; }
            PlatformKey key = _pressed[i].second;
            _pressed.erase(_pressed.begin() + i);
            sendKey(handler, EVENT_GAMEPAD_KEY_RELEASE, key);
        }
        for (auto [bit, key] : shifted ? std::span<const std::pair<u32, PlatformKey>>(shiftedKeys) : std::span<const std::pair<u32, PlatformKey>>(normalKeys)) {
            if (!(down & bit)) continue;
            _pressed.push_back({bit, key});
            sendKey(handler, EVENT_GAMEPAD_KEY_PRESS, key);
        }

        // SELECT held while touching is a right click. On its own it's a normal button, sent once it's let go.
        if ((up & KEY_SELECT) && !_selectUsed && !longSelect) {
            sendKey(handler, EVENT_GAMEPAD_KEY_PRESS, PlatformKey::KEY_GAMEPAD_BACK);
            sendKey(handler, EVENT_GAMEPAD_KEY_RELEASE, PlatformKey::KEY_GAMEPAD_BACK);
        }

        if (auto *renderer = dynamic_cast<CtrRenderer *>(render)) renderer->touching = (held & KEY_TOUCH) && _touched >= 12; // Not for short taps.
        // Things are clicked once the finger is lifted, so that it can be moved to the right spot first. The top screen shows it bigger.
        if (held & KEY_TOUCH) {
            const touchPosition touch = tap;
            Pointi screen(touch.px, touch.py), pos(touch.px * 2, touch.py * 2);
            _lastScreen = CtrPanel::stylus = screen;
            if (down & KEY_TOUCH) { _onPanel = CtrPanel::active(); _touched = 0; _onlyShown = false; _lookAround = shifted && uGameState == GAME_STATE_PLAYING; _lookFrom = screen; }
            if (down & KEY_TOUCH) { _heldAt = screen; _heldSince = svcGetSystemTick(); }
            if (_pad == PAD_INFO) return;
            if (_lookAround && _heldSince) {
                // L and dragging looks around. L and holding still shows the details of whoever is in front, or under the pointer.
                if (std::abs(screen.x - _heldAt.x) + std::abs(screen.y - _heldAt.y) > 6) _heldSince = 0;
                else if (svcGetSystemTick() - _heldSince > 200 * CPU_TICKS_PER_MSEC) {
                    _pad = PAD_INFO;
                    if (CtrPanel::layout() != LAYOUT_GAME || CtrPanel::holding()) { _heldSince = 0; _pad = PAD_NONE; return; }
                    if (screen.y >= 149) { const Recti face = ctrPortrait(std::max(0, ctrHeroAt(std::min(screen.x, isMm8() ? ctrHeroes() * 64 - 1 : 300)))); moveTo(handler, {face.x + face.w / 2, 420}); } // A character.
                    else if (!isMm8() && ctrHirelings.contains(screen)) moveTo(handler, {screen.y < (isMm6() ? 76 : 56) ? 516 : 597, 190});
                    else if (ctrPurse.contains(screen)) moveTo(handler, {556, 270}); // Spells that are active.
                    else if (ctrPad.contains(screen)) {
                        if (!CtrPanel::pointerVisible()) moveTo(handler, ctrWideView.center());
                        CtrPanel::info = CtrPanel::INFO_WANTED;
                    } else { _heldSince = 0; _pad = PAD_NONE; return; }
                    _button = BUTTON_RIGHT;
                    sendMouse(handler, EVENT_MOUSE_BUTTON_PRESS, _button, {});
                }
                _lookFrom = screen;
                return;
            }
            if (_lookAround) { // Like with a mouse: L & the stylus.
                if (current_screen_type != SCREEN_GAME) return;
                _lookRest.x += (_lookFrom.x - screen.x) * 2; // A quarter turn is about the width of the screen.
                _lookRest.y += (_lookFrom.y - screen.y) * 2;
                _lookFrom = screen;
                pParty->_viewYaw = (pParty->_viewYaw + _lookRest.x + 2048) & 2047;
                pParty->_viewPitch = std::clamp(int(pParty->_viewPitch) + _lookRest.y, -256, 256);
                _lookRest = {};
                return;
            }
            if (CtrPanel::layout() == LAYOUT_GAME && !CtrPanel::aiming() && (isMm6() ? Recti(12, 113, 27, 38) : Recti(0, 117, 38, 32)).contains(screen)) { // Holding the apple starts the measurements.
                static u64 since = 0;
                if (down & KEY_TOUCH) since = svcGetSystemTick();
                else if (since && svcGetSystemTick() - since > 1500 * CPU_TICKS_PER_MSEC) { since = 0; CtrRenderer::probeStart = 1; }
                return;
            }
            if (_letGo > 0) { if (--_letGo == 0) letGo(); return; }
            if ((down & KEY_TOUCH) && (CtrPanel::aimsAtHeroes() || CtrPanel::aimsAtActors())) _pad = PAD_AIM;
            if (_pad == PAD_AIM) { // The cross follows the stylus. The spell is cast where it's let go.
                aimWith(handler, screen);
                _trail[_touched++ % 4] = screen;
                return;
            }
            if (CtrPanel::layout() == LAYOUT_GAME && (down & KEY_TOUCH) && ctrPad.contains(screen) && (!(isMm6() ? screen.y < 50 && (screen.x < 42 || screen.x >= 95) : ctrZoom.contains(screen)) || CtrPanel::holding())) {
                _pad = CtrPanel::holding() ? PAD_CARRY : PAD_POINTER;
                _padFrom = _padStart = screen; _padTicks = svcGetSystemTick();
                if (_pad == PAD_POINTER && !CtrPanel::pointerVisible()) { _padNew = true; moveTo(handler, ctrWideView.center()); }
            }
            if (_pad == PAD_INFO) return;
            if (_pad == PAD_CARRY) { CtrPanel::carried = screen; return; }
            if (_pad == PAD_POINTER) { // Like the pad of a laptop.
                Pointi d = screen - _padFrom;
                _padFrom = screen;
                Pointi to(std::clamp(_pos.x + d.x * 5 / 2, ctrWideView.x + 2, ctrWideView.x + ctrWideView.w - 4), std::clamp(_pos.y + d.y * 5 / 2, ctrWideView.y + 2, ctrWideView.y + ctrWideView.h - 4));
                moveTo(handler, to);
                CtrPanel::pointerUntil = svcGetSystemTick() + 5000 * CPU_TICKS_PER_MSEC;
                return;
            }
            if (_onPanel) {
                if (down & KEY_TOUCH) if (int button = CtrPanel::buttonAt(screen); button >= 0) { CtrPanel::pressed = button; _pressing = CtrPanel::buttons()[button].action; _pressedSince = svcGetSystemTick(); }
                if (CtrPanel::pressed >= 0 && _pressing >= 0 && svcGetSystemTick() - _pressedSince > 80 * CPU_TICKS_PER_MSEC) press(handler, CtrPanelAction(std::exchange(_pressing, -1))); // First one sees it.
                if (CtrPanel::pressed >= 0) return;
                pos = CtrPanel::toCanvas(screen);
                if (pos.x < 0) return;
                if (CtrPanel::layout() == LAYOUT_PARTY) { // Has its own buttons.
                    static u64 since = 0; static int repeats = 0;
                    if (down & KEY_TOUCH) { since = svcGetSystemTick(); repeats = 0; CtrPanel::partyTouch(screen, false); }
                    else if (svcGetSystemTick() - since > (450 + 90 * repeats) * CPU_TICKS_PER_MSEC) { repeats++; CtrPanel::partyTouch(screen, true); }
                    _onlyShown = true;
                    return;
                }
                if (down & KEY_TOUCH) _onlyShown = CtrPanel::layout() == LAYOUT_SKILLS && ctrNewSkill(pos, _pos) || CtrPanel::layout() == LAYOUT_SHOP && ctrNewGoods(pos, _pos) || (CtrPanel::layout() == LAYOUT_INVENTORY || CtrPanel::layout() == LAYOUT_CHEST) && (held & KEY_L) && pParty->pPickedItem.itemId == ITEM_NULL;
            }
            if (auto *renderer = dynamic_cast<CtrRenderer *>(render)) renderer->focus = pos;
            moveTo(handler, pos);
            _trail[_touched++ % 4] = pos;
            if (_onlyShown) return; // The top screen explains it.
            if (CtrPanel::isPage() && !((CtrPanel::layout() == LAYOUT_INVENTORY || CtrPanel::layout() == LAYOUT_CHEST) && pParty->pPickedItem.itemId != ITEM_NULL)) held &= ~(KEY_L | KEY_SELECT); // No need for right clicks.
            if ((down & KEY_TOUCH) && ((held & KEY_SELECT) || (held & KEY_L) && current_screen_type != SCREEN_GAME)) { // Shown for as long as it's held.
                _button = BUTTON_RIGHT;
                _selectUsed |= (held & KEY_SELECT) != 0;
                sendMouse(handler, EVENT_MOUSE_BUTTON_PRESS, _button, {});
            } else if ((down & KEY_TOUCH) && canDrag() && pParty->pPickedItem.itemId == ITEM_NULL) { // Picks up what's there right away, to be dragged.
                click(handler);
                _dragFrom = pos;
                _clicked = true;
            }
            return;
        }
        if (_pad == PAD_AIM) { // The last position is unreliable, the stylus is already leaving. Whoever is there is only known after the next picture.
            aimWith(handler, _trail[(_touched > 3 ? _touched - 2 : _touched - 1) % 4]);
            _letGo = 3; _pad = PAD_NONE; _touched = 0; _clicked = _padNew = _onlyShown = false;
            return;
        }
        if (_letGo > 0) {
            if (--_letGo == 0) letGo();
            return;
        }
        CtrPanel::pressed = -1;
        if (_pressing >= 0) press(handler, CtrPanelAction(std::exchange(_pressing, -1)));
        if (_pad == PAD_NONE && _touched > 0 && _onPanel && CtrPanel::holding() && _lastScreen.y >= 149) { // A tap on a character is enough, too.
            _pad = PAD_CARRY;
            CtrPanel::carried = _lastScreen;
        }
        if (_pad == PAD_INFO) {
            CtrPanel::info = -1;
            sendMouse(handler, EVENT_MOUSE_BUTTON_RELEASE, std::exchange(_button, BUTTON_NONE), {});
        } else if (_pad == PAD_CARRY) {
            Pointi at = std::exchange(CtrPanel::carried, Pointi(-1, -1));
            if (at.y >= 149) { // On a character.
                extern void GameUI_OnPlayerPortraitLeftClick(int uPlayerID);
                if (const int hero = ctrHeroAt(at.x); hero >= 0) GameUI_OnPlayerPortraitLeftClick(hero);
            } else if (ctrDrop.contains(at)) pParty->dropHeldItem();
        } else if (_pad == PAD_POINTER && !_padNew && svcGetSystemTick() - _padTicks < 300 * CPU_TICKS_PER_MSEC && std::abs(_padFrom.x - _padStart.x) + std::abs(_padFrom.y - _padStart.y) < 6) {
            _button = BUTTON_LEFT; // A tap clicks. The first one only brings the pointer up.
            sendMouse(handler, EVENT_MOUSE_BUTTON_PRESS, _button, {});
        } else if (_pad == PAD_POINTER && CtrPanel::aiming()) { // Only a tap casts it.
        } else if (_pad == PAD_POINTER) { // Things on the ground are picked up right away.
            const Vis_PIDAndDepth under = engine->PickMouseForInteraction();
            const Pid pid = under.pid;
            if (under.depth < engine->config->gameplay.MouseInteractionDepth.value() && (pid.type() == OBJECT_Sprite && !pSpriteObjects[pid.id()].IsUnpickable() && pSpriteObjects[pid.id()].uObjectDescID || pid.type() == OBJECT_Actor && pActors[pid.id()].aiState == Dead)) {
                _button = BUTTON_LEFT;
                sendMouse(handler, EVENT_MOUSE_BUTTON_PRESS, _button, {});
            }
        } else if (_pad != PAD_NONE) {
        } else if (_button != BUTTON_NONE) {
            PlatformMouseButton button = std::exchange(_button, BUTTON_NONE);
            sendMouse(handler, EVENT_MOUSE_BUTTON_RELEASE, button, {});
        } else if (_onlyShown) {
        } else if (_touched > 0 && (!_clicked || pParty->pPickedItem.itemId != ITEM_NULL && std::abs(_pos.x - _dragFrom.x) + std::abs(_pos.y - _dragFrom.y) >= 28)) { // A short touch leaves the item in the hand.
            if (_clicked) { _returning = 4; _returned = pParty->pPickedItem.itemId; _returnLayout = CtrPanel::layout(); _returnHero = pParty->activeCharacterIndex(); }
            moveTo(handler, _trail[(_touched > 4 ? _touched - 3 : _touched - 1) % 4]); // The last positions are unreliable, as the finger is already leaving.
            _button = BUTTON_LEFT;
            sendMouse(handler, EVENT_MOUSE_BUTTON_PRESS, _button, {});
        }
        else if (_touched == 0 && _returning > 0 && --_returning == 0 && pParty && pParty->pPickedItem.itemId == _returned && canDrag() && CtrPanel::layout() == _returnLayout && pParty->activeCharacterIndex() == _returnHero) { // There was no place for it: back to where it was.
            moveTo(handler, _dragFrom);
            click(handler);
        }
        _touched = 0;
        _clicked = _padNew = _onlyShown = false;
        _pad = PAD_NONE;
    }

 private:
    int _pressing = -1;
    u64 _pressedSince = 0;
    bool _swallow = false;
    static bool offersGuide() {
        if (!ctrGuide::isOffered() || CtrPanel::layout() == LAYOUT_TITLE) return false;
        touchPosition touch;
        hidTouchRead(&touch);
        return ctrGuide::BUTTON.contains(Pointi(touch.px, touch.py));
    }
    void moveTo(PlatformEventHandler *handler, Pointi pos) {
        Pointi rel = pos - _pos;
        if (rel == Pointi()) return;
        _pos = pos;
        sendMouse(handler, EVENT_MOUSE_MOVE, BUTTON_NONE, rel);
    }
    bool _lookAround = false;
    Pointi _lookFrom, _lookRest;
    static bool canDrag() {
        return pParty && ((current_screen_type == SCREEN_CHARACTERS || current_screen_type == SCREEN_SHOP_INVENTORY) && current_character_screen_window == WindowType::WINDOW_CharacterWindow_Inventory || current_screen_type == SCREEN_CHEST || current_screen_type == SCREEN_CHEST_INVENTORY);
    }
    void click(PlatformEventHandler *handler) {
        _button = BUTTON_LEFT;
        sendMouse(handler, EVENT_MOUSE_BUTTON_PRESS, BUTTON_LEFT, {});
        _button = BUTTON_NONE;
        sendMouse(handler, EVENT_MOUSE_BUTTON_RELEASE, BUTTON_LEFT, {});
    }
    bool _clicked = false; // Whether this touch already picked something up, or was meant to.
    Pointi _dragFrom;
    int _returning = 0, _returnHero = 0; // Frames until it's clear whether what was dragged found a place.
    ItemId _returned = ITEM_NULL;
    CtrPanelLayout _returnLayout = {};
    enum { PAD_NONE, PAD_POINTER, PAD_CARRY, PAD_INFO, PAD_AIM } _pad = PAD_NONE;
    bool _padNew = false;
    Pointi _heldAt;
    u64 _heldSince = 0;
    bool _onlyShown = false; // This touch chooses something, but doesn't click.
    Pointi _padFrom, _padStart, _lastScreen;
    u64 _padTicks = 0;
    int _touched = 0; // For how many frames.
    Pointi _trail[4];

    // Windows can also be used without the stylus: the d-pad or the circle pad moves from one button to the next, and A presses it.
    void choose(PlatformEventHandler *handler, u32 &down, u32 &held) {
        const std::vector<Recti> choices = CtrPanel::choices();
        const int layout = CtrPanel::layout();
        if (choices.empty() || std::exchange(_chosenIn, layout) != layout || (down & KEY_TOUCH)) CtrPanel::chosen = -1;
        if (choices.empty() || currently_selected_action_for_binding != INPUT_ACTION_INVALID) return;
        if (CtrPanel::chosen >= int(choices.size())) CtrPanel::chosen = -1;
        const u32 keys = down & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
        if (keys && CtrPanel::chosen < 0) {
            // Start with the first of the game's own buttons, or whatever is on.
            CtrPanel::chosen = std::min<int>(CtrPanel::buttons().size(), choices.size() - 1);
            if (layout == LAYOUT_SAVES) CtrPanel::chosen = std::clamp(saveLoadMenu()->selectedIndex() - saveLoadMenu()->scrollPosition(), 0, 6);
        } else if (keys) {
            const Pointi from = choices[CtrPanel::chosen].center();
            const int dx = keys & KEY_RIGHT ? 1 : keys & KEY_LEFT ? -1 : 0, dy = dx ? 0 : keys & KEY_DOWN ? 1 : -1;
            int best = -1, bestScore = 1 << 30;
            for (int i = 0; i < int(choices.size()); i++) {
                const Pointi d = choices[i].center() - from;
                const int along = d.x * dx + d.y * dy, across = std::abs(dx ? d.y : d.x);
                if (along <= 2) continue;
                if (const int score = along + across * 2; score < bestScore) { bestScore = score; best = i; }
            }
            if (best >= 0) CtrPanel::chosen = best;
        }
        if (keys && layout == LAYOUT_SKILLS || keys && layout == LAYOUT_STATS) if (const Pointi at = CtrPanel::toCanvas(choices[CtrPanel::chosen].center()); at.y < 312) moveTo(handler, at); // Explains it.
        if (keys && layout == LAYOUT_SAVES && CtrPanel::chosen >= 0 && CtrPanel::chosen < 7) // The light goes along with the frame.
            if (const int slot = CtrPanel::chosen + saveLoadMenu()->scrollPosition(); slot != saveLoadMenu()->selectedIndex() && slot < int(saveLoadMenu()->slots().size())) { moveTo(handler, CtrPanel::toCanvas(choices[CtrPanel::chosen].center())); _lastPress = 0; click(handler); }
        if ((down & KEY_A) && CtrPanel::chosen >= 0) {
            int which = CtrPanel::chosen;
            if (which < int(CtrPanel::buttons().size())) {
                press(handler, CtrPanel::buttons()[which].action);
            } else if (layout == LAYOUT_PARTY) {
                CtrPanel::partyTouch(choices[which].center(), false);
            } else {
                if (layout == LAYOUT_SAVES && which < 7 && which == saveLoadMenu()->selectedIndex() - saveLoadMenu()->scrollPosition()) which = 10; // Again: that's the one.
                if (ctrGuide::isOffered() && choices[which] == ctrGuide::BUTTON) { ctrGuide::open(); down = 0; return; }
                moveTo(handler, CtrPanel::toCanvas(choices[which].center()));
                _lastPress = 0;
                click(handler);
            }
            down &= ~KEY_A;
        }
        const u32 used = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT;
        down &= ~used;
        held &= ~used;
    }
    int _chosenIn = -1;

    int _letGo = 0; // Pictures until the spell is cast.
    // The map stands for the picture on the top screen, and the portraits for the party.
    void aimWith(PlatformEventHandler *handler, Pointi screen) {
        CtrPanel::aimAt = screen;
        CtrPanel::over = -1;
        if (!CtrPanel::aiming()) return;
        if (CtrPanel::aimsAtHeroes() && screen.y >= 149) if (const int hero = ctrHeroAt(screen.x); hero >= 0) CtrPanel::over = hero;
        if (CtrPanel::aimsAtActors() && ctrPad.contains(screen)) {
            const Recti in(ctrPad.x + 8, ctrPad.y + 8, ctrPad.w - 16, ctrPad.h - 16); // The very edges are hard to reach.
            const Recti &view = ctrWideView;
            moveTo(handler, {view.x + 2 + std::clamp(screen.x - in.x, 0, in.w) * (view.w - 6) / in.w, view.y + 2 + std::clamp(screen.y - in.y, 0, in.h) * (view.h - 6) / in.h});
            CtrPanel::pointerUntil = svcGetSystemTick() + 1; // It stays while the spell waits.
        } else CtrPanel::pointerUntil = 0;
    }
    void letGo() {
        const Pointi at = std::exchange(CtrPanel::aimAt, Pointi(-1, -1));
        const int over = std::exchange(CtrPanel::over, -1);
        if (CtrPanel::aiming() && over >= 0) engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpell_TargetCharacter, over, 0);
        else if (CtrPanel::aimsAtActors() && ctrPad.contains(at) && CtrPanel::target >= 0) castAt(CtrPanel::target);
        CtrPanel::pointerUntil = 0; // Otherwise nothing happens, and it can be tried again.
    }
    static void castAt(int actor) {
        extern Pid ctrAimPid;
        ctrAimPid = Pid(OBJECT_Actor, actor);
        engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpell_TargetActor, 0, 0);
    }

    // A spell waits for its target: left and right go to the next one, A casts it. The pointer works, too, and so do the portraits.
    void aim(PlatformEventHandler *handler, u32 &down) {
        if (pGUIWindow_BranchlessDialogue && down & KEY_A && keyboardInputHandler->textInputType() == Io::TextInputType::AnyKey) { down &= ~KEY_A; engine->_messageQueue->addMessageCurrentFrame(UIMSG_Escape, 0, 0); }
        static const void *before = nullptr;
        const bool fresh = std::exchange(before, pGUIWindow_CastTargetedSpell.get()) != pGUIWindow_CastTargetedSpell.get();
        if (fresh) { CtrPanel::hero = CtrPanel::locked = CtrPanel::over = -1; CtrPanel::aimAt = Pointi(-1, -1); _letGo = 0; if (_pad == PAD_AIM) _pad = PAD_NONE; }
        if (!CtrPanel::aiming()) return;
        const bool heroes = CtrPanel::aimsAtHeroes(), actors = CtrPanel::aimsAtActors();
        if (fresh) {
            CtrPanel::pointerUntil = 0;
            if (heroes && !actors) CtrPanel::hero = pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : 0;
            if (!heroes && !actors) { moveTo(handler, ctrWideView.center()); CtrPanel::pointerUntil = svcGetSystemTick() + 1; } // Things rather than somebody. It stays for as long as the spell waits.
        }
        const int step = down & KEY_DRIGHT ? 1 : down & KEY_DLEFT ? -1 : 0;
        if (step && heroes) { CtrPanel::pointerUntil = 0; const int all = pParty->pCharacters.size(); CtrPanel::hero = CtrPanel::hero < 0 ? step > 0 ? 0 : all - 1 : (CtrPanel::hero + step + all) % all; }
        else if (step && actors) { CtrPanel::pointerUntil = 0; CtrPanel::nextTarget(step); }
        if (down & (KEY_A | KEY_X | KEY_R)) {
            if (heroes && CtrPanel::hero >= 0 && (!CtrPanel::pointerVisible() || CtrPanel::target < 0)) engine->_messageQueue->addMessageCurrentFrame(UIMSG_CastSpell_TargetCharacter, CtrPanel::hero, 0);
            else if (CtrPanel::pointerVisible()) click(handler);
            else if (actors && CtrPanel::target >= 0) castAt(CtrPanel::target);
        }
        down &= KEY_TOUCH | KEY_B | KEY_L | KEY_SELECT;
    }

    void press(PlatformEventHandler *handler, int button) {
        auto tap = [&](PlatformKey key) { sendKey(handler, EVENT_GAMEPAD_KEY_PRESS, key); sendKey(handler, EVENT_GAMEPAD_KEY_RELEASE, key); };
        auto run = [&](InputAction action) { // With whatever button it's on.
            PlatformKey key = keyboardActionMapping->gamepadKeyFor(action);
            tap(key != PlatformKey::KEY_NONE ? key : keyboardActionMapping->keyFor(action));
        };
        if (CtrPanel::aiming()) return;
        switch (button) {
        case PANEL_ATTACK: run(INPUT_ACTION_ATTACK); break;
        case PANEL_SPELL: run(INPUT_ACTION_QUICK_CAST); break;
        case PANEL_USE: run(INPUT_ACTION_INTERACT); break;
        case PANEL_BOOK: run(INPUT_ACTION_OPEN_SPELLBOOK); break;
        case PANEL_CHARACTER: engine->_messageQueue->addMessageCurrentFrame(UIMSG_SelectCharacter, pParty->hasActiveCharacter() ? pParty->activeCharacterIndex() : 0, 0); break;
        case PANEL_MAP: run(INPUT_ACTION_OPEN_MAP); break;
        case PANEL_QUESTS: run(INPUT_ACTION_OPEN_QUESTS); break;
        case PANEL_REST: run(INPUT_ACTION_REST); break;
        case PANEL_VIEW: CtrPanel::setMode(1 - CtrPanel::mode); break;
        case PANEL_TURNS: run(INPUT_ACTION_TOGGLE_TURN_BASED); break;
        case PANEL_YES: if (pBtn_YES) engine->_messageQueue->addMessageCurrentFrame(pBtn_YES->msg, pBtn_YES->msg_param, 0); break;
        case PANEL_BACK: tap(PlatformKey::KEY_GAMEPAD_B); break;
        case PANEL_SCROLL: engine->_messageQueue->addMessageCurrentFrame(UIMSG_OpenMm8Book, 0, 0); break;
        case PANEL_QUICK: engine->_messageQueue->addMessageCurrentFrame(UIMSG_QuickReference, 0, 0); break;
        case PANEL_GUIDE: ctrGuide::open(); _swallow = true; break;
        case PANEL_MENU: tap(PlatformKey::KEY_GAMEPAD_B); break;
        default: break;
        }
    }

    // Whenever the game waits for text, the system's keyboard shows up.
    void askForText() {
        if (!keyboardInputHandler || keyboardInputHandler->textRequests == _textRequests) return;
        _textRequests = keyboardInputHandler->textRequests;
        Io::TextInputType type = keyboardInputHandler->textInputType();
        if (type == Io::TextInputType::None || currently_selected_action_for_binding != INPUT_ACTION_INVALID) return;
        if (type == Io::TextInputType::AnyKey) return; // Any key closes it, there's nothing to answer.
        if (ctrAnswer) { keyboardInputHandler->SetTextInput(ctrAnswer); keyboardInputHandler->ProcessTextInput(PlatformKey::KEY_RETURN, -1); return; } // Only for tests.
        SwkbdState keyboard;
        char text[64] = "";
        swkbdInit(&keyboard, type == Io::TextInputType::Number ? SWKBD_TYPE_NUMPAD : SWKBD_TYPE_WESTERN, 2, std::clamp(keyboardInputHandler->maxTextLength(), 1, 40));
        swkbdSetInitialText(&keyboard, keyboardInputHandler->GetTextInput().c_str());
        swkbdSetValidation(&keyboard, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
        bool accepted = swkbdInputText(&keyboard, text, sizeof text) == SWKBD_BUTTON_RIGHT;
        if (accepted) keyboardInputHandler->SetTextInput(text);
        keyboardInputHandler->ProcessTextInput(accepted ? PlatformKey::KEY_RETURN : PlatformKey::KEY_ESCAPE, -1);
    }
    std::vector<std::pair<u32, PlatformKey>> _pressed;
    u64 _selectStart = 0, _lastInput = 0;
    bool _shoulderUsed = true;
    bool _onPanel = false; // Whether the current touch started there.
    int _textRequests = 0;
    u64 _lastPress = 0;
    Pointi _lastPressPos;

    static void sendKey(PlatformEventHandler *handler, PlatformEventType type, PlatformKey key) {
        PlatformGamepadKeyEvent event; event.type = type; event.key = key;
        handler->event(&event);
    }
    void sendMouse(PlatformEventHandler *handler, PlatformEventType type, PlatformMouseButton button, Pointi rel) {
        PlatformMouseEvent event; event.type = type; event.window = currentWindow; event.button = button;
        if (type == EVENT_MOUSE_BUTTON_PRESS) {
            u64 now = svcGetSystemTick();
            event.isDoubleClick = now - _lastPress < 450 * CPU_TICKS_PER_MSEC && std::abs(_pos.x - _lastPressPos.x) + std::abs(_pos.y - _lastPressPos.y) < 32;
            _lastPress = event.isDoubleClick ? 0 : now;
            _lastPressPos = _pos;
        }
        if (_button != BUTTON_NONE) event.buttons = _button;
        event.pos = _pos; event.rel = rel;
        handler->event(&event);
    }

 private:
    bool _quit = false, _closing = false, _selectUsed = false;
    Pointi _pos = {320, 240};
    PlatformMouseButton _button = BUTTON_NONE;
};

static NullPlatformOptions options() {
    NullPlatformOptions result;
    result.defaultWindowSize = Sizei(640, 480);
    result.defaultFrameMargins = {};
    result.displayGeometries = {{0, 0, 640, 480}};
    return result;
}

CtrPlatform::CtrPlatform() : NullPlatform(options()) { CtrPanel::loadMode(); ctrOptions.load(); }
std::unique_ptr<PlatformEventLoop> CtrPlatform::createEventLoop() { return std::make_unique<CtrEventLoop>(); }
std::unique_ptr<PlatformWindow> CtrPlatform::createWindow() {
    std::unique_ptr<PlatformWindow> result = NullPlatform::createWindow();
    currentWindow = result.get();
    return result;
}
// Conversions of 64 bit integers are done in software, those of 32 bits by the processor. This is asked for very often.
static int64_t ctrMilliseconds(u64 ticks) {
    const double ms = (double(uint32_t(ticks >> 32)) * 4294967296.0 + double(uint32_t(ticks))) * (1 / CPU_TICKS_PER_MSEC);
    return ms < 4294967295.0 ? int64_t(uint32_t(ms)) : int64_t(ms);
}
int64_t CtrPlatform::tickCount() const { return ctrMilliseconds(svcGetSystemTick()); }
std::unique_ptr<Platform> Platform::createStandardPlatform() { return std::make_unique<CtrPlatform>(); }
