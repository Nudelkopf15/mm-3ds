#pragma once
#include <string>
#include <vector>
#include "Library/Color/Color.h"

/** What the game writes into the panel at its right side while somebody talks. The pages of MM7 and MM8 put it somewhere else, see CtrHall.inl. */
struct CtrSideText { std::string text; int y; Color color; };
extern std::vector<CtrSideText> ctrSideTexts;
extern bool ctrSideInput; // Something is being typed there.
