#include "Mm6Dialogue.h"

#include <algorithm>
#include <string>
#include <vector>

#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Renderer/Renderer.h"
#include "GUI/GUIFont.h"
#include "Library/Color/ColorTable.h"
#include "Utility/GameVariant.h"
#include "Utility/String/Format.h"

namespace mm6_dialogue {

static constexpr int TOP = 147, BOTTOM = 288; // Of the second panel on the bottom screen.

void drawPanel(GraphicsImage *background) {
    if (isMm8()) { // The same stone as around it, but darker.
        render->DrawQuad2D(assets->getIcon("leather"), Recti(200, 0, 163, 340), Recti(477, 0, 163, 340), Color(125, 125, 125));
        return;
    }
    render->DrawQuad2D(background, PANEL_POS);
    render->DrawQuad2D(background, Recti(3, 40, 146, 148), Recti(PANEL_POS.x + 3, 0, 146, 148), colorTable.White);
}

GUIFont *optionFont(const std::vector<std::string> &options, int width) {
    GUIFont *font = assets->pFontArrus.get();
    int height = 0;
    for (const std::string &option : options)
        if (!option.empty())
            height += font->CalcTextHeight(option, width, 0) + 6; // Letters like p go below that.
    return height <= BOTTOM - TOP ? font : assets->pFontSmallnum.get();
}

std::vector<int> optionPositions(const std::vector<int> &textHeights, int areaTop) {
    const int count = textHeights.size(), top = std::max(TOP, areaTop);
    int height = 0;
    for (int h : textHeights)
        height += h;
    const int gap = count > 1 ? std::clamp((BOTTOM - top - height) / count, 4, 24) : 0;
    int y = std::max(top, (top + BOTTOM - height - gap * (count - 1)) / 2);
    std::vector<int> result;
    for (int h : textHeights) {
        result.push_back(y);
        y += h + gap;
    }
    return result;
}

std::string panelName(int panel) {
    return fmt::format("evpan{:03}", panel);
}

} // namespace mm6_dialogue
