#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/**
 * What an archive contains, by name. Lets the game start faster than with a map of strings, as there are up to twenty thousand entries. Names are
 * in lower case, and looking them up doesn't depend on case and doesn't make any copies.
 */
template<class T>
class LodIndex {
 public:
    using value_type = std::pair<std::string, T>;

    void reserve(size_t count) {
        size_t size = 16;
        while (size < count * 2) size *= 2;
        _items.reserve(count);
        _slots.assign(size, 0);
    }

    /** @return Whether it's a new one. Needs a `reserve` before. */
    bool insert(std::string &&name, const T &value) {
        uint32_t &slot = _slots[slotOf(name)];
        if (slot) return false;
        _items.emplace_back(std::move(name), value);
        slot = _items.size();
        return true;
    }

    [[nodiscard]] const T *find(std::string_view name) const {
        if (_slots.empty()) return nullptr;
        const uint32_t slot = _slots[slotOf(name)];
        return slot ? &_items[slot - 1].second : nullptr;
    }

    [[nodiscard]] size_t size() const { return _items.size(); }
    auto begin() { return _items.begin(); }
    auto end() { return _items.end(); }
    auto begin() const { return _items.begin(); }
    auto end() const { return _items.end(); }

 private:
    static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

    [[nodiscard]] size_t slotOf(std::string_view name) const {
        uint32_t hash = 2166136261u;
        for (char c : name) hash = (hash ^ static_cast<uint8_t>(lower(c))) * 16777619u;
        for (size_t slot = (hash ^ hash >> 15) & (_slots.size() - 1);; slot = (slot + 1) & (_slots.size() - 1)) {
            if (!_slots[slot]) return slot;
            const std::string &known = _items[_slots[slot] - 1].first;
            if (known.size() != name.size()) continue;
            size_t i = 0;
            while (i < name.size() && known[i] == lower(name[i])) i++;
            if (i == name.size()) return slot;
        }
    }

    std::vector<value_type> _items;
    std::vector<uint32_t> _slots;
};
