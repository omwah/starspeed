#include "games/hyperspeed/hyperspeed_events.h"
#include "games/common/world/world_fields.h"

#include <algorithm>
#include <cstdio>

namespace starspeed::games::hyperspeed {

namespace {

std::string name_of(unsigned address) { return common::variable_name(address); }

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
        const auto it = vars_.find(name_of(common::record_address(2, offset)));
        return it == vars_.end() ? 0 : static_cast<std::int8_t>(it->second & 0xFF);
    }
    void set(unsigned offset, int value) { vars_[name_of(common::record_address(2, offset))] = value & 0xFF; }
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
    if (r.get("race.2.treaty") != 0) {
        r.ds("expedition_stage", 2);
    } else if (r.get("race.2.fights_0") == 0 && r.get("race.2.fights_1") == 0) {
        if (r.get("race.6.fights_1") + r.get("race.6.fights_0") == 3 && r.get("race.5.fights_1") + r.get("race.5.fights_0") == 2 && r.get("race.3.fights_1") + r.get("race.3.fights_0") == 1)
            r.ds("expedition_stage", 1);
    } else {
        r.ds("expedition_stage", 3);
    }
    // The first race's standing.
    if (r.get("row.0.0") != 0)
        r.add("race.2.standing", 6);
    if (r.get("row.0.1") != 0)
        r.add("race.2.standing", 0x14);
    if (r.any({"row.1.1", "row.1.0", "row.3.1", "row.3.0", "row.4.1", "row.4.0"}))
        r.add("race.2.standing", -6);
    if (r.any({"row.1.2", "row.3.2", "row.4.2"}))
        r.add("race.2.standing", -2);
    if (r.any({"row.2.1", "row.2.0", "row.5.1", "row.5.0"}))
        r.add("race.2.standing", 3);
    r.clamp("race.2.standing");
    // The stage the conversations read.
    if (r.get("race.3.treaty") != 0) {
        r.ds("conversation_stage", 1);
    } else if ((r.get("race.5.encounters") != 0 || r.get("race.5.contacts") != 0) && r.get("race.5.told_cicisbeo_of_fel") == 0) {
        r.ds("conversation_stage", 5);
    } else if (r.get("race.4.fights_0") + r.get("race.4.fights_1") == 1 || (r.get("race.7.fights_1") + r.get("race.7.fights_0") == 1 && r.get("race.5.told_cicisbeo_of_fel") != 0)) {
        r.ds("conversation_stage", 3);
    } else if (r.get("race.4.fights_0") + r.get("race.4.fights_1") != 1 && r.get("race.7.fights_1") + r.get("race.7.fights_0") != 1) {
        if (r.get("race.5.told_cicisbeo_of_fel") != 0)
            r.ds("conversation_stage", 4);
    } else {
        r.ds("conversation_stage", 2);
    }
    // The second standing.
    if (r.any({"row.2.1", "row.2.0"}))
        r.add("race.3.standing", -4);
    if (r.any({"row.5.1", "row.5.0"}))
        r.add("race.3.standing", -4);
    if (r.get("row.3.4") != 0)
        r.set("row.3.4", 0);
    if (r.get("row.1.2") != 0)
        r.add("race.3.standing", 4);
    if (r.get("row.1.1") != 0)
        r.add("race.3.standing", 0x18);
    r.clamp("race.3.standing");
    // A byte of the game state.
    if (r.get("race.5.treaty") != 0)
        r.ds("fel_contact_stage", 2);
    else if (r.get("race.5.contacts") + r.get("race.5.encounters") < 3)
        r.ds("fel_contact_stage", 0);
    else
        r.ds("fel_contact_stage", 1);
    // The third standing.
    if (r.get("row.3.2") != 0)
        r.add("race.5.standing", 6);
    if (r.any({"row.3.1", "row.3.0"}))
        r.add("race.5.standing", 0xc);
    if (r.get("row.3.5") != 0)
        r.add("race.5.standing", 6);
    if (r.get("row.3.6") != 0)
        r.add("race.5.standing", -1);
    r.clamp("race.5.standing");
    // The one-time events are done with: a stretch of 29 + 22 bytes of the table is cleared.
    for (unsigned i = 0; i < 0x1d; ++i)
        for (unsigned j = 0; j < 0x17; ++j)
            r.set(0x349u + i + j, 0);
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
