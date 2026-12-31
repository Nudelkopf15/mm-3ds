#pragma once
// What differs between the two versions of the engine that CtrHall.inl and CtrSlate.cpp are used with.
#include "Engine/AssetsManager.h"
#include "Engine/Graphics/Image.h"
#include "Engine/Graphics/LocationFunctions.h"
#include "GUI/GUIEnums.h"
#include "Utility/GameVariant.h"

#define HALL_EIGHT 1 // Has the parts of MM8.
using HallImage = GraphicsImage *;
inline HallImage hallImage(std::string_view name) { return name.ends_with(".pcx") ? assets->getImage_PCXFromIconsLOD(name) : assets->getImage_ColorKey(name); }

namespace hallwindow {
inline constexpr WindowType QUESTS = WindowType::WINDOW_QuestBook, NOTES = WindowType::WINDOW_AutonotesBook, MAP = WindowType::WINDOW_MapsBook, TIME = WindowType::WINDOW_CalendarBook, STORY = WindowType::WINDOW_JournalBook,
    MENU = WindowType::WINDOW_GameMenu, OPTIONS = WindowType::WINDOW_GameOptions, VIDEO = WindowType::WINDOW_VideoOptions, KEYS = WindowType::WINDOW_KeyMappingOptions, BEACON = WindowType::WINDOW_LloydsBeacon, PORTAL = WindowType::WINDOW_TownPortal;
}
