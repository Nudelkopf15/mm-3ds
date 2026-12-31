#pragma once

#include <algorithm>
#include <vector>

#include "Core/Time/Duration.h"
#include "Library/Geometry/Vec.h"

// With many monsters around they take turns: Each of them moves only every second or third picture, but further then.
// That's hardly visible, and cuts the cost of a crowd to less than half. Those right in front of the party always move.
class CtrCrowd {
 public:
    Duration step; // How long the current one moves.

    void beginOf(int id) { // Called for each one, in the order of ids.
        if (id <= _lastId) { _frame++; _moversBefore = std::exchange(_movers, 0); }
        _lastId = id;
        if (_owed.size() <= size_t(id)) _owed.resize(id + 32, 0_ticks);
    }

    [[nodiscard]] unsigned turn(int id) const { return _frame + id; }

    // One that doesn't move at all.
    void rest(int id) { _owed[id] = 0_ticks; }

    // False if it's not its turn.
    [[nodiscard]] bool move(int id, Duration dt, float distanceSqr, bool everyone) {
        _movers++;
        int every = _moversBefore <= 8 || everyone ? 1 : distanceSqr < 700.f * 700.f ? (_moversBefore > 24 ? 2 : 1) : distanceSqr > 2000.f * 2000.f || _moversBefore > 40 ? 3 : 2;
        _owed[id] += dt;
        if (turn(id) % every != 0) return false;
        step = std::min(_owed[id], 32_ticks);
        _owed[id] = 0_ticks;
        return true;
    }

 private:
    std::vector<Duration> _owed;
    unsigned _frame = 0;
    int _lastId = 1 << 30, _movers = 0, _moversBefore = 0;
};
extern CtrCrowd ctrCrowd;
