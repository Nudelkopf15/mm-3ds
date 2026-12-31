#include "TrigLut.h"

#include <algorithm>
#include <cmath>

TrigTableLookup TrigLUT;

TrigTableLookup::TrigTableLookup() {
    for (int i = 0; i <= this->uIntegerHalfPi; i++)
        _cosTable[i] = std::cos(i * M_PI / uIntegerPi);
}

float TrigTableLookup::cos(int angle) const {
    angle &= uDoublePiMask;

    if (angle > uIntegerPi)
        angle = uIntegerDoublePi - angle;
    if (angle >= uIntegerHalfPi) {
        return -_cosTable[uIntegerPi - angle];
    } else {
        return _cosTable[angle];
    }
}

float TrigTableLookup::sin(int angle) const {
    return cos(angle - this->uIntegerHalfPi);
}

int TrigTableLookup::atan2(int x, int y) const {
#ifdef __3DS__ // Same results except for rare roundings, and many times faster.
    const float ax = std::abs(float(x)), ay = std::abs(float(y)), most = std::max(ax, ay);
    if (most == 0) return 0;
    const float t = std::min(ax, ay) / most, s = t * t;
    float a = t * (0.99997726f + s * (-0.33262347f + s * (0.19354346f + s * (-0.11643287f + s * (0.05265332f + s * -0.01172120f))))) * float(1024 / M_PI);
    if (ay > ax) a = 512 - a;
    if (x < 0) a = 1024 - a;
    if (y < 0) a = -a;
    return static_cast<int>(a < 0 ? a - 0.5f : a + 0.5f) & uDoublePiMask;
#endif
    double angle = std::atan2(static_cast<double>(y), static_cast<double>(x));

    // Note that std::round call is important here, otherwise atan2(x, y) + atan2(y, x) != uIntegerHalfPi.
    return static_cast<int>(std::round(angle / M_PI * 1024)) & uDoublePiMask;
}
