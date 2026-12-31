#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "GUI/GUIWindow.h"

class GUIFont;

class GUICredits : public GUIWindow {
 public:
    GUICredits();
    virtual ~GUICredits();

    virtual void Update() override;

    static GUICredits *shown;

    std::unique_ptr<GUIFont> _fontQuick; // Names.
    std::unique_ptr<GUIFont> _fontCChar; // Headings.
    std::vector<std::pair<bool, std::string>> _lines; // Whether it's a heading, and the text.
    float _moveY = 0;
};
