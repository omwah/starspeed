#pragma once
// The bytes of Hyperspeed's races' records among the world's variables.
#include "games/common/world/world_fields.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::games::hyperspeed {

/// A byte of the races' records, read the way the original reads it (as a signed byte).
class records {
public:
    explicit records(std::map<std::string, std::int64_t>& vars) : vars_(vars) {}

    int get(std::string_view name) const {
        const auto it = vars_.find(std::string(name));
        return it == vars_.end() ? 0 : static_cast<std::int8_t>(it->second & 0xFF);
    }
    void set(std::string_view name, int value) { vars_[std::string(name)] = value & 0xFF; }
    void add(std::string_view name, int delta) { set(name, get(name) + delta); }
    /// Keeps a standing between 1 and 24.
    void clamp(std::string_view name) {
        if (get(name) < 1)
            set(name, 1);
        if (get(name) > 0x18)
            set(name, 0x18);
    }
    bool any(std::initializer_list<std::string_view> names) const {
        return std::any_of(names.begin(), names.end(), [this](std::string_view n) { return get(n) != 0; });
    }
    void ds(std::string_view name, int value) { set(name, value); }
    int get(unsigned offset) const {
        const auto it = vars_.find(common::variable_name(common::record_address(2, offset)));
        return it == vars_.end() ? 0 : static_cast<std::int8_t>(it->second & 0xFF);
    }
    void set(unsigned offset, int value) { vars_[common::variable_name(common::record_address(2, offset))] = value & 0xFF; }
    void add(unsigned offset, int delta) { set(offset, get(offset) + delta); }
    /// Keeps a standing between 1 and 24.
    void clamp(unsigned offset) {
        if (get(offset) < 1)
            set(offset, 1);
        if (get(offset) > 0x18)
            set(offset, 0x18);
    }
    bool any(std::initializer_list<unsigned> offsets) const {
        return std::any_of(offsets.begin(), offsets.end(), [this](unsigned o) { return get(o) != 0; });
    }
    void ds(unsigned address, int value) { vars_[common::variable_name(address)] = value & 0xFF; }

private:
    std::map<std::string, std::int64_t>& vars_;
};

} // namespace starspeed::games::hyperspeed
