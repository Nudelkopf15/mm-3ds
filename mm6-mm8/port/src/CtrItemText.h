#pragma once
#include <string>
#include <utility>
#include <vector>

/** What there is to say about an item, for pages with a layout of their own. If `ctrItemText` is set, `GameUI_DrawItemInfo` only fills it in. */
struct CtrItemText {
    std::string name, warning, description;
    std::vector<std::pair<std::string, std::string>> facts; // Attack, damage and so on. Long ones have no second part.
};
extern CtrItemText *ctrItemText;
