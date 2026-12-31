#include "UISpell.h"

#include <array>
#include <cassert>

#include "Engine/Engine.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Timer.h"

#include "Io/Mouse.h"

#include "Utility/GameVariant.h"

#include "UIGame.h"
#include "UIStatusBar.h"
#include "Engine/Graphics/Viewport.h"

TargetedSpellUI::TargetedSpellUI(WindowType windowType, Pointi position, Sizei dimensions, CastSpellInfo *spellInfo, std::string_view hint)
    : GUIWindow(windowType, position, dimensions, hint), _spellInfo(spellInfo) {
    assert(spellInfo);

    gameTimer->setPaused(true);
    mouse->SetCursorImage("MICON2");
    engine->_statusBar->setEvent(LSTR_SELECT_TARGET);
}

TargetedSpellUI_Hirelings::TargetedSpellUI_Hirelings(Pointi position, Sizei dimensions, CastSpellInfo *spellInfo, std::string_view hint)
    : TargetedSpellUI(WINDOW_CastSpell, position, dimensions, spellInfo, hint) {
    CreateButton({469, 178}, ui_btn_npc_left->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_ScrollNPCPanel, 0, INPUT_ACTION_INVALID, "", {ui_btn_npc_left});
    CreateButton({626, 178}, ui_btn_npc_right->size(), BUTTON_TYPE_NORMAL, 0, UIMSG_ScrollNPCPanel, 1, INPUT_ACTION_INVALID, "", {ui_btn_npc_right});
    CreateButton({491, 149}, {64, 74}, BUTTON_TYPE_NORMAL, 0, UIMSG_CastSpell_Hireling, 0, INPUT_ACTION_SELECT_NPC_1);
    CreateButton({561, 149}, {64, 74}, BUTTON_TYPE_NORMAL, 0, UIMSG_CastSpell_Hireling, 1, INPUT_ACTION_SELECT_NPC_2);
}

TargetedSpellUI_Character::TargetedSpellUI_Character(Pointi position, Sizei dimensions, CastSpellInfo *spellInfo, std::string_view hint)
    : TargetedSpellUI(WINDOW_CastSpell, position, dimensions, spellInfo, hint) {
    CreateButtonsTargetCharacters();
}

TargetedSpellUI_Actor::TargetedSpellUI_Actor(Pointi position, Sizei dimensions, CastSpellInfo *spellInfo, std::string_view hint)
    : TargetedSpellUI(WINDOW_CastSpell, position, dimensions, spellInfo, hint) {
    CreateButton(pViewport.topLeft(), pViewport.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_CastSpell_TargetActor, 0);
}

TargetedSpellUI_ActorOrCharacter::TargetedSpellUI_ActorOrCharacter(Pointi position, Sizei dimensions, CastSpellInfo *spellInfo, std::string_view hint)
    : TargetedSpellUI(WINDOW_CastSpell, position, dimensions, spellInfo, hint) {
    CreateButtonsTargetCharacters();
    CreateButton(pViewport.topLeft(), pViewport.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_CastSpell_TargetActorBuff, 0);
}

TargetedSpellUI_Telekinesis::TargetedSpellUI_Telekinesis(Pointi position, Sizei dimensions, CastSpellInfo *spellInfo, std::string_view hint)
    : TargetedSpellUI(WINDOW_CastSpell, position, dimensions, spellInfo, hint) {
    CreateButton(pViewport.topLeft(), pViewport.size(), BUTTON_TYPE_NORMAL, 0, UIMSG_CastSpell_Telekinesis, 0);
}

void TargetedSpellUI::CreateButtonsTargetCharacters() {
    // Same places as the portraits, see GUIWindow::CreateCharacterButtons. The original has 71x71 ones here that miss part of the
    // portraits, and in MM8 there are five of them at other places.
    static constexpr std::array<InputAction, 5> actions = {INPUT_ACTION_SELECT_CHAR_1, INPUT_ACTION_SELECT_CHAR_2, INPUT_ACTION_SELECT_CHAR_3,
                                                           INPUT_ACTION_SELECT_CHAR_4, INPUT_ACTION_SELECT_CHAR_5};
    for (int i = 0; i < (isMm8() ? 5 : 4); i++) {
        Recti rect = isMm8() ? Recti(MM8_PORTRAIT_X[i], 389, 63, 80) : isMm6() ? Recti(22 + 113 * i, 383, 59, 79) : Recti(29 + 115 * i + (i > 0), 383, 63, 81);
        CreateButton(rect.topLeft(), rect.size(), BUTTON_TYPE_CHARACTER, 0, UIMSG_CastSpell_TargetCharacter, i, actions[i]);
    }
}
