#include "UICredits.h"

#include <string>
#include <utility>

#include "Engine/Engine.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "Engine/Resources/ResourceManager.h"

#include "GUI/GUIButton.h"
#include "GUI/GUIFont.h"
#include "GUI/GUIMessageQueue.h"

// The original scrolls one tall picture with all of the text, which is more than the GPU of the 3DS can take. Here the lines are drawn one by
// one, at the size of the top screen, see `CtrRenderer::drawCredits`.
GUICredits *GUICredits::shown = nullptr;

GUICredits::GUICredits() : GUIWindow(WINDOW_CREDITS, {0, 0}, render->GetRenderDimensions()) {
    _fontQuick = GUIFont::LoadFont("quick.fnt");
    _fontCChar = GUIFont::LoadFont("cchar.fnt");

    std::string line, text{ engine->resources()->eventsText("credits.txt").str() };
    for (char c : text + "\n") {
        if (c == '\n') {
            bool heading = line.starts_with('_');
            _lines.push_back({heading, heading ? line.substr(1) : line});
            line.clear();
        } else if (c != '\r') {
            line += c;
        }
    }

    CreateButton({540, 440}, {90, 30}, BUTTON_TYPE_NORMAL, 0, UIMSG_Escape, 0);
    shown = this;
}

GUICredits::~GUICredits() {
    shown = nullptr;
}

void GUICredits::Update() {}
