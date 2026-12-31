#pragma once
// What differs between the two versions of the engine that CtrHall.inl and CtrSlate.cpp are used with.
#include <memory>
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "GUI/GUIEnums.h"
#include "Library/Geometry/Rect.h"

inline Recti ctrPortrait(int i) { static constexpr int xs[] = {26, 141, 254, 369}; return {xs[i], 381, 73, 92}; }
constexpr bool isMm8() { return false; } // It has no parts of MM8.
using HallImage = std::shared_ptr<GraphicsImage>;
inline HallImage hallImage(std::string_view name) { return assets->getIcon(name); }

namespace hallwindow {
inline constexpr WindowType QUESTS = WINDOW_QUEST_BOOK, NOTES = WINDOW_AUTONOTES_BOOK, MAP = WINDOW_MAPS_BOOK, TIME = WINDOW_CALENDAR_BOOK, STORY = WINDOW_JOURNAL_BOOK,
    MENU = WINDOW_GAME_MENU, OPTIONS = WINDOW_GAME_OPTIONS, VIDEO = WINDOW_VIDEO_OPTIONS, KEYS = WINDOW_KEY_MAPPING_OPTIONS, BEACON = WINDOW_LLOYDS_BEACON, PORTAL = WINDOW_TOWN_PORTAL;
}
