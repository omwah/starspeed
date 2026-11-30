#include "games/hyperspeed/hyperspeed_events.h"
#include "games/hyperspeed/hyperspeed_records.h"

#include <cstdio>

namespace starspeed::games::hyperspeed {

void event_brood_takes_stock(std::map<std::string, std::int64_t>& vars) {
    records r(vars);
    // The first stage of the expedition (a byte of the game state).
    if (r.get("species.2.treaty") != 0) {
        r.set("expedition_stage", 2);
    } else if (r.get("species.2.fights_0") == 0 && r.get("species.2.fights_1") == 0) {
        if (r.get("species.6.fights_1") + r.get("species.6.fights_0") == 3 && r.get("species.5.fights_1") + r.get("species.5.fights_0") == 2 && r.get("species.3.fights_1") + r.get("species.3.fights_0") == 1)
            r.set("expedition_stage", 1);
    } else {
        r.set("expedition_stage", 3);
    }
    // The first species' standing.
    if (r.get("row.0.0") != 0)
        r.add("species.2.standing", 6);
    if (r.get("row.0.1") != 0)
        r.add("species.2.standing", 0x14);
    if (r.any({"row.1.1", "row.1.0", "row.3.1", "row.3.0", "row.4.1", "row.4.0"}))
        r.add("species.2.standing", -6);
    if (r.any({"row.1.2", "row.3.2", "row.4.2"}))
        r.add("species.2.standing", -2);
    if (r.any({"row.2.1", "row.2.0", "row.5.1", "row.5.0"}))
        r.add("species.2.standing", 3);
    r.clamp("species.2.standing");
}

void event_cicisbeo_takes_stock(std::map<std::string, std::int64_t>& vars) {
    records r(vars);
    // The stage the conversations read.
    if (r.get("species.3.treaty") != 0) {
        r.set("conversation_stage", 1);
    } else if ((r.get("species.5.encounters") != 0 || r.get("species.5.contacts") != 0) && r.get("species.5.told_cicisbeo_of_fel") == 0) {
        r.set("conversation_stage", 5);
    } else if (r.get("species.4.fights_0") + r.get("species.4.fights_1") == 1 || (r.get("species.7.fights_1") + r.get("species.7.fights_0") == 1 && r.get("species.5.told_cicisbeo_of_fel") != 0)) {
        r.set("conversation_stage", 3);
    } else if (r.get("species.4.fights_0") + r.get("species.4.fights_1") != 1 && r.get("species.7.fights_1") + r.get("species.7.fights_0") != 1) {
        if (r.get("species.5.told_cicisbeo_of_fel") != 0)
            r.set("conversation_stage", 4);
    } else {
        r.set("conversation_stage", 2);
    }
    // The second standing.
    if (r.any({"row.2.1", "row.2.0"}))
        r.add("species.3.standing", -4);
    if (r.any({"row.5.1", "row.5.0"}))
        r.add("species.3.standing", -4);
    if (r.get("row.3.4") != 0)
        r.set("row.3.4", 0);
    if (r.get("row.1.2") != 0)
        r.add("species.3.standing", 4);
    if (r.get("row.1.1") != 0)
        r.add("species.3.standing", 0x18);
    r.clamp("species.3.standing");
}

void event_fel_takes_stock(std::map<std::string, std::int64_t>& vars) {
    records r(vars);
    // A byte of the game state.
    if (r.get("species.5.treaty") != 0)
        r.set("fel_contact_stage", 2);
    else if (r.get("species.5.contacts") + r.get("species.5.encounters") < 3)
        r.set("fel_contact_stage", 0);
    else
        r.set("fel_contact_stage", 1);
    // The third standing.
    if (r.get("row.3.2") != 0)
        r.add("species.5.standing", 6);
    if (r.any({"row.3.1", "row.3.0"}))
        r.add("species.5.standing", 0xc);
    if (r.get("row.3.5") != 0)
        r.add("species.5.standing", 6);
    if (r.get("row.3.6") != 0)
        r.add("species.5.standing", -1);
    r.clamp("species.5.standing");
}

void clear_events(std::map<std::string, std::int64_t>& vars) {
    records r(vars);
    // The one-time events are done with: a stretch of 29 + 22 bytes of the table is cleared.
    for (unsigned i = 0; i < 0x1d; ++i)
        for (unsigned j = 0; j < 0x17; ++j)
            r.set(0x349u + i + j, 0);
}

void hyperspeed_species_events(std::map<std::string, std::int64_t>& vars) {
    event_brood_takes_stock(vars);
    event_cicisbeo_takes_stock(vars);
    event_fel_takes_stock(vars);
    clear_events(vars);
}

void hyperspeed_settle_tally(std::map<std::string, std::int64_t>& vars, int species) {
    records r(vars);
    const unsigned row = 0x349u + 0x17u * static_cast<unsigned>(species);
    for (unsigned k = 0; k < 3; ++k)
        r.set(row + k, 0);
    for (unsigned k = 0; k < 16; ++k) {
        r.add(0x1Du * static_cast<unsigned>(species) + 0xD + k, r.get(row + 7 + k));
        r.set(row + 7 + k, 0);
    }
}

} // namespace starspeed::games::hyperspeed
