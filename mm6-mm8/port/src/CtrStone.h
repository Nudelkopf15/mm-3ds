#pragma once
class GraphicsImage;
#include "Library/Image/Image.h"
#include "Library/Geometry/Rect.h"
void ctrQuilt(RgbaImage &to, const RgbaImage &from, const Recti &source, Sizei piece, int overlap);
GraphicsImage *ctrStone(bool frame); // Stands in for "leather" and "loadsave" of MM7.
