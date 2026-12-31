#include "TurnBasedOverlay.h"

#include <memory>

#ifdef __3DS__
#include "CtrPanel.h"
#include "CtrRenderer.h"
#endif
#include "Utility/GameVariant.h"
#include "Engine/EngineGlobals.h"
#include "Engine/Timer.h"
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Tables/IconFrameTable.h"
#include "GUI/GUIFont.h"
#include "Library/Color/ColorTable.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/TurnEngine/TurnEngine.h"

// Opening hand animation in vanilla was 320 ticks long (that's 2.5 seconds), but it was cut short and only the first
// 64 ticks were displayed. We fixed it, but then the animation ended up being way too slow, thus we've introduced the
// acceleration factor, resulting in an animation that's ~107 ticks long (5/6 of a second).
//
// Note that turn-based combat in vanilla starts with a 0.5s monster turn - supposedly to let the monsters end their
// current actions. The same timer was used for this turn and for the opening hand animation, and this is why the
// animation was cut short. We're using separate timers in OE.
static constexpr int TURN_BASED_INITIAL_ACCELERATION = 3;

TurnBasedOverlay turnBasedOverlay;

void TurnBasedOverlay::loadIcons() {
    _initialIconId = pIconsFrameTable->animationId("turnstart");
    _initialAnimationLength = pIconsFrameTable->animationLength(_initialIconId);
    _attackIconId = pIconsFrameTable->animationId("turnstop");
    _waitIconId = pIconsFrameTable->animationId("turnhour");

    for (size_t i = 0; i < _movementIconIds.size(); ++i)
        _movementIconIds[i] = pIconsFrameTable->animationId(fmt::format("turn{}", i));
}

void TurnBasedOverlay::reset() {
    _state = TURN_BASED_OVERLAY_NONE;
}

void TurnBasedOverlay::update(Duration dt, TurnEngineStep newStep) {
    if (newStep == TE_NONE) {
        _state = TURN_BASED_OVERLAY_NONE;
        return;
    }

    if (_state == TURN_BASED_OVERLAY_NONE) {
        assert(newStep == TE_WAIT);
        _state = TURN_BASED_OVERLAY_INITIAL;
        _currentTime = 0_ticks;
        return;
    }

    if (_state == TURN_BASED_OVERLAY_INITIAL) {
        _currentTime += dt * TURN_BASED_INITIAL_ACCELERATION;
        if (_currentTime < _initialAnimationLength)
            return;
    }

    switch (newStep) {
    case TE_WAIT:
        if (_state != TURN_BASED_OVERLAY_WAIT) {
            _currentTime = 0_ticks;
        } else {
            _currentTime += dt;
        }
        _state = TURN_BASED_OVERLAY_WAIT;
        break;
    case TE_MOVEMENT:
        _state = TURN_BASED_OVERLAY_MOVEMENT;
        break;
    case TE_ATTACK:
        _state = TURN_BASED_OVERLAY_ATTACK;
        break;
    default:
        assert(false);
        break;
    }
}

void TurnBasedOverlay::draw() {
    if (_state == TURN_BASED_OVERLAY_NONE)
        return;

#ifdef __3DS__
    if (CtrPanel::layout() == LAYOUT_GAME) return; // See `drawOnTop`.
#endif
    if (GraphicsImage *icon = currentIcon())
        render->DrawQuad2D(icon, {394, 288});
}

GraphicsImage *TurnBasedOverlay::currentIcon() const {
    switch (_state) {
    default:
        assert(false); // TURN_BASED_OVERLAY_NONE is expected to be checked up the stack.
        return nullptr;
    case TURN_BASED_OVERLAY_INITIAL:
        return pIconsFrameTable->animationFrame(_initialIconId, _currentTime);
    case TURN_BASED_OVERLAY_ATTACK:
        return pIconsFrameTable->animationFrame(_attackIconId, 0_ticks);
    case TURN_BASED_OVERLAY_MOVEMENT:
        return pIconsFrameTable->animationFrame(_movementIconIds[5 - pTurnEngine->uActionPointsLeft / 26], 0_ticks); // TODO(captainurist): get rid of this dependency.
    case TURN_BASED_OVERLAY_WAIT:
        return pIconsFrameTable->animationFrame(_waitIconId, _currentTime);
    }
}

#ifdef __3DS__
void TurnBasedOverlay::drawOnTop() {
    if (_state == TURN_BASED_OVERLAY_NONE || CtrPanel::layout() != LAYOUT_GAME)
        return;

    if (isMm6()) { // Its frame table doesn't have them, but the pictures are there: a hand, and an hourglass while the others act.
        const int64_t time = render ? animTimer->time().realtimeMilliseconds() / 120 : 0;
        const bool wait = _state == TURN_BASED_OVERLAY_WAIT || _state == TURN_BASED_OVERLAY_INITIAL;
        render->DrawQuad2D(assets->getImage_ColorKey(wait ? fmt::format("newglas{}", time % 6 + 1) : fmt::format("newhand{}", time % 8 + 1)), {370, 5});
        if (_state == TURN_BASED_OVERLAY_MOVEMENT) {
            GUIFont *font = assets->pFontArrus.get();
            const std::string left = fmt::format("{}", pTurnEngine->uActionPointsLeft / 26);
            font->DrawTextLine(left, colorTable.White, colorTable.White, {382 - int(font->GetLineWidth(left)) / 2, 50});
        }
        return;
    }
    GraphicsImage *icon = _attackIconId >= 0 ? currentIcon() : nullptr;
    if (!icon) { // MM6 and MM8 have no pictures for it.
        const std::string text = _state == TURN_BASED_OVERLAY_MOVEMENT ? fmt::format("Move: {}", pTurnEngine->uActionPointsLeft / 26) : _state == TURN_BASED_OVERLAY_ATTACK ? "Your turn" : "Wait";
        GUIFont *font = assets->pFontArrus.get();
        font->DrawTextLine(text, colorTable.White, colorTable.White, {353 - int(font->GetLineWidth(text)) / 2, 219});
        return;
    }
    // What can be seen of the pictures isn't in their middle. The hands & steps share one place, so that they don't jump around.
    const Recti visible = _state == TURN_BASED_OVERLAY_WAIT ? Recti(11, 2, 46, 59) : Recti(17, 4, 43, 54);
    render->DrawQuad2D(icon, {370 - visible.x - visible.w / 2, 206 - visible.y - visible.h / 2});
}
#endif
