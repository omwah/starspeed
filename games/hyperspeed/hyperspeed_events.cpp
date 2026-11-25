#include "games/hyperspeed/hyperspeed_events.h"

#include <algorithm>
#include <cstdio>

namespace starspeed::games::hyperspeed {

namespace {

constexpr unsigned record_base = 0x0;

std::string name_of(unsigned address) {
    char text[16];
    std::snprintf(text, sizeof text, "raw.%x", address);
    return text;
}

/// A byte of the races' records, read the way the original reads it (as a signed byte).
class records {
public:
    explicit records(std::map<std::string, std::int64_t>& vars) : vars_(vars) {}

    int get(unsigned offset) const {
        const auto it = vars_.find(name_of(record_base + offset));
        return it == vars_.end() ? 0 : static_cast<std::int8_t>(it->second & 0xFF);
    }
    void set(unsigned offset, int value) { vars_[name_of(record_base + offset)] = value & 0xFF; }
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
    void ds(unsigned address, int value) { vars_[name_of(address)] = value & 0xFF; }

private:
    std::map<std::string, std::int64_t>& vars_;
};

} // namespace

void hyperspeed_race_events(std::map<std::string, std::int64_t>& vars) {
    records r(vars);
    // The first stage of the expedition (a byte of the game state).
    if (r.get(0x8) != 0) {
        r.ds(0xc342, 2);
    } else if (r.get(0x2) == 0 && r.get(0x3) == 0) {
        if (r.get(0x77) + r.get(0x76) == 3 && r.get(0x5a) + r.get(0x59) == 2 && r.get(0x20) + r.get(0x1f) == 1)
            r.ds(0xc342, 1);
    } else {
        r.ds(0xc342, 3);
    }
    // The first race's standing.
    if (r.get(0x349) != 0)
        r.add(0x1, 6);
    if (r.get(0x34a) != 0)
        r.add(0x1, 0x14);
    if (r.any({0x361, 0x360, 0x38f, 0x38e, 0x3a6, 0x3a5}))
        r.add(0x1, -6);
    if (r.any({0x362, 0x390, 0x3a7}))
        r.add(0x1, -2);
    if (r.any({0x378, 0x377, 0x3bd, 0x3bc}))
        r.add(0x1, 3);
    r.clamp(0x1);
    // The stage the conversations read.
    if (r.get(0x25) != 0) {
        r.ds(0xc33f, 1);
    } else if ((r.get(0x5c) != 0 || r.get(0x5d) != 0) && r.get(0x60) == 0) {
        r.ds(0xc33f, 5);
    } else if (r.get(0x3c) + r.get(0x3d) == 1 || (r.get(0x94) + r.get(0x93) == 1 && r.get(0x60) != 0)) {
        r.ds(0xc33f, 3);
    } else if (r.get(0x3c) + r.get(0x3d) != 1 && r.get(0x94) + r.get(0x93) != 1) {
        if (r.get(0x60) != 0)
            r.ds(0xc33f, 4);
    } else {
        r.ds(0xc33f, 2);
    }
    // The second standing.
    if (r.any({0x378, 0x377}))
        r.add(0x1e, -4);
    if (r.any({0x3bd, 0x3bc}))
        r.add(0x1e, -4);
    if (r.get(0x392) != 0)
        r.set(0x392, 0);
    if (r.get(0x362) != 0)
        r.add(0x1e, 4);
    if (r.get(0x361) != 0)
        r.add(0x1e, 0x18);
    r.clamp(0x1e);
    // A byte of the game state.
    if (r.get(0x5f) != 0)
        r.ds(0xba0c, 2);
    else if (r.get(0x5d) + r.get(0x5c) < 3)
        r.ds(0xba0c, 0);
    else
        r.ds(0xba0c, 1);
    // The third standing.
    if (r.get(0x390) != 0)
        r.add(0x58, 6);
    if (r.any({0x38f, 0x38e}))
        r.add(0x58, 0xc);
    if (r.get(0x393) != 0)
        r.add(0x58, 6);
    if (r.get(0x394) != 0)
        r.add(0x58, -1);
    r.clamp(0x58);
    // The one-time events are done with: a stretch of 29 + 22 bytes of the table is cleared.
    for (unsigned i = 0; i < 0x1d; ++i)
        for (unsigned j = 0; j < 0x17; ++j)
            r.set(0x349 + i + j, 0);
}

void hyperspeed_settle_tally(std::map<std::string, std::int64_t>& vars, int race) {
    records r(vars);
    const unsigned row = 0x349u + 0x17u * static_cast<unsigned>(race);
    for (unsigned k = 0; k < 3; ++k)
        r.set(row + k, 0);
    for (unsigned k = 0; k < 16; ++k) {
        r.add(0x1Du * static_cast<unsigned>(race) + 0xD + k, r.get(row + 7 + k));
        r.set(row + 7 + k, 0);
    }
}

} // namespace starspeed::games::hyperspeed
