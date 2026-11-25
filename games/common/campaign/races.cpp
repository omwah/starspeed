#include "games/common/campaign/races.h"

#include <algorithm>
#include <cstdio>

namespace starspeed::games::lightspeed {

namespace {
std::string name_of(unsigned address) {
    char text[16];
    std::snprintf(text, sizeof text, "raw.%x", address);
    return text;
}
} // namespace

int race_bytes::get(unsigned address) const {
    const auto found = vars_->find(name_of(address));
    return found == vars_->end() ? 0 : static_cast<std::int8_t>(found->second & 0xFF);
}

bool race_bytes::has(unsigned address) const { return vars_->find(name_of(address)) != vars_->end(); }

void race_bytes::set(unsigned address, int value) {
    (*vars_)[name_of(address)] = value & 0xFF;
}

void start_races(race_bytes& b, bool hyperspeed) {
    // The first byte after each record's start is its standing.
    static constexpr struct { int race, standing; } starts[] = {
        {2, 0xf}, {3, 0x12}, {4, 0},    {5, 0xc},  {6, 0},   {7, 0},   {8, 4}, {9, 0},
        {10, 0},  {11, 0},   {12, 0x10}, {13, 0xc}, {14, 9}, {15, 2}, {16, 0}, {17, 0}, {18, 0x18}};
    for (const auto& s : starts)
        b.set(race_record(s.race, 1), s.standing);
    if (!hyperspeed)
        return;
    // Hyperspeed's twelve more races (19 to 30), the last with a second byte set.
    static constexpr int more[] = {0, 0, 0, 6, 8, 0, 12, 1, 12, 0, 8, 9};
    for (int k = 0; k < 12; ++k)
        b.set(race_record(19 + k, 1), more[k]);
    b.set(race_record(27, 15), 2);
}

void count_fight(race_bytes& b, int race, int level, bool counts_kill) {
    if (race <= 1)
        return;
    b.add(race_record(race, 5), 1);
    b.set(race_record(race, 6), 0);
    if (!counts_kill)
        return;
    const unsigned kind = level == 0 ? 0u : level == 1 ? 1u : 2u; // (the record's byte 2, 3 or 4)
    b.add(race_record(race, 2 + kind), 1);
    // (The counters are in a different order: colony, home world, space.)
    b.add(race_counter(race, level == 0 ? 1u : level == 1 ? 0u : 2u), 1);
}

namespace {
void clamp_standing(race_bytes& b, unsigned address) {
    if (b.get(address) < 1)
        b.set(address, 1);
    if (b.get(address) > 0x18)
        b.set(address, 0x18);
}

// The Brood's stage.
void brood_stage(race_bytes& b) {
    if (b.get(0x8) != 0) {
        b.set(0x0, 2);
        return;
    }
    if (b.get(0x2) == 0 && b.get(0x3) == 0) {
        if (b.get(0x76) + b.get(0x77) == 3 && b.get(0x59) + b.get(0x5A) == 2 &&
            b.get(0x1F) + b.get(0x20) == 1)
            b.set(0x0, 1);
        return;
    }
    b.set(0x0, 3);
}

// The Brood's standing.
void brood_standing(race_bytes& b) {
    if (b.get(0xE95) != 0) b.add(0x1, 6);
    if (b.get(0xE96) != 0) b.add(0x1, 0x14);
    if (b.get(0xEAD) != 0 || b.get(0xEAC) != 0 || b.get(0xEDB) != 0 || b.get(0xEDA) != 0 ||
        b.get(0xEF2) != 0 || b.get(0xEF1) != 0)
        b.add(0x1, -6);
    if (b.get(0xEAE) != 0 || b.get(0xEDC) != 0 || b.get(0xEF3) != 0)
        b.add(0x1, -2);
    if (b.get(0xEC4) != 0 || b.get(0xEC3) != 0 || b.get(0xF09) != 0 || b.get(0xF08) != 0)
        b.add(0x1, 3);
    clamp_standing(b, 0x1);
}

// The Cicis' stage.
void cicis_stage(race_bytes& b) {
    if (b.get(0x25) != 0) {
        b.set(0x0, 1);
        return;
    }
    if ((b.get(0x5C) != 0 || b.get(0x5D) != 0) && b.get(0x60) == 0) {
        b.set(0x0, 5);
        return;
    }
    const int didin = b.get(0x3C) + b.get(0x3D), stentor = b.get(0x93) + b.get(0x94);
    if (didin == 1 || (stentor == 1 && b.get(0x60) != 0)) {
        b.set(0x0, 3);
        return;
    }
    if (didin != 1 && stentor != 1) {
        if (b.get(0x60) != 0)
            b.set(0x0, 4);
        return;
    }
    b.set(0x0, 2);
}

// The Cicis' standing.
void cicis_standing(race_bytes& b) {
    if (b.get(0xEC4) != 0 || b.get(0xEC3) != 0) b.add(0x1E, -4);
    if (b.get(0xF09) != 0 || b.get(0xF08) != 0) b.add(0x1E, -4);
    if (b.get(0xEDE) != 0) b.add(0x1E, -9);
    if (b.get(0xEAE) != 0) b.add(0x1E, 4);
    if (b.get(0xEAD) != 0) b.add(0x1E, 0x18);
    clamp_standing(b, 0x1E);
}

// The Fel's stage: 2 once the treaty is signed, 0 until they have been met three times, then 1.
void fel_stage(race_bytes& b) {
    if (b.get(0x5F) != 0) {
        b.set(0x0, 2);
        return;
    }
    b.set(0x0, b.get(0x5C) + b.get(0x5D) < 3 ? 0 : 1);
}

// The Fel's standing.
void fel_standing(race_bytes& b) {
    if (b.get(0xEDC) != 0) b.add(0x58, 6);
    if (b.get(0xEDB) != 0 || b.get(0xEDA) != 0) b.add(0x58, 0xc);
    if (b.get(0xEDF) != 0) b.add(0x58, 6);
    if (b.get(0xEE0) != 0) b.add(0x58, -1);
    clamp_standing(b, 0x58);
}
} // namespace

void settle_first_cluster(race_bytes& b) {
    brood_stage(b);
    brood_standing(b);
    cicis_stage(b);
    cicis_standing(b);
    fel_stage(b);
    fel_standing(b);
    // The counters start again.
    for (int race = 2; race <= 18; ++race)
        for (unsigned i = 0; i < 23; ++i)
            b.set(race_counter(race, i), 0);
}

void clamp_standings(race_bytes& b, int last_race) {
    for (int race = 2; race <= last_race; ++race) {
        const unsigned at = race_record(race, 1);
        clamp_standing(b, at);
    }
}

bool second_cluster_fight(race_bytes& b, int race, int level, bool talked_to, int live_of_index) {
    const int p = race - 2;
    if (p == 0xe)
        return false;
    auto add = [&](unsigned a, int d) { b.add(a, d); };
    // The conversation's stage with the race that was fought (the Athdalde's, byte 0 of race 9).
    auto stage = [&] {
        if (talked_to && b.get(0xCB) == 1)
            b.set(0xCB, 2);
        else
            b.set(0xCB, 3);
    };
    const bool base = level == 0 || level == 1, space = level == 2 || level == 3;
    switch (p) {
    case 6:
        add(0x1E, 3);
        add(0xF83, 1);
        if (base) {
            if (level == 0)
                add(0x140, 6);
            add(0xAF, 5), add(0x1, -2), add(0x123, -4), add(0x140, 6), add(0x1D1, -4);
            b.set(0xFF5, 1);
            stage();
        } else if (space) {
            add(0xAF, 2), add(0x1, -1), add(0x123, -2), add(0x140, 2), add(0x1D1, -2);
        }
        break;
    case 7:
        if (level >= 0 && level < 4)
            add(0x1D1, -4), add(0x1E, -4);
        break;
    case 8:
        add(0xF84, 1);
        if (base) {
            b.set(0xFFA, 1);
            add(0x17A, 2), add(0x123, -2), add(0x1, -2), add(0x1D1, -4);
            stage();
        } else if (space) {
            add(0x123, -1), add(0x1, -1), add(0x1D1, -4);
            if (b.get(0x0) != 0)
                b.set(0xFFA, 1);
        }
        break;
    case 9:
        if (level >= 0 && level < 2)
            add(0x1D1, -4);
        else if (space)
            add(0x1D1, -3);
        break;
    case 0:
        add(0x123, b.get(0x133) == 0 ? -3 : 2);
        if (base) {
            if (level == 0)
                add(0x1, 0xe);
            b.set(0xFF6, 1), b.set(0xF99, 1);
            add(0x140, -6), add(0x1, 6), add(0x1D1, -4);
            stage();
        } else if (space) {
            add(0x1D1, -4);
        }
        break;
    case 1:
        add(0xF83, 1);
        add(0xAF, 2);
        if (base) {
            if (level == 0)
                add(0x1E, 0x15), add(0x140, 0xc);
            add(0x123, -4), add(0x1E, 3), add(0x1, -2), add(0x1D1, -4);
            b.set(0xFF5, 1);
        } else if (space) {
            add(0x123, -2), add(0x1E, 4), add(0x1, -1), add(0x140, 2), add(0x1D1, -3);
        }
        break;
    case 10:
        if (base) {
            b.set(0xF99, 1), b.set(0xFF6, 1);
            add(0x140, -6), add(0x123, 0xc), add(0x1D1, -4), add(0x1, 6);
            stage();
        } else if (space) {
            add(0x123, 6), add(0x1D1, -3);
        }
        break;
    case 11:
        add(0x1E, 3);
        add(0xF83, 1);
        add(0xAF, 2);
        if (level >= 0 && level < 2) {
            add(0x140, 0x12);
            b.set(0xFF5, 1);
            add(0x123, -4), add(0x1D1, -4), add(0x1, -6);
        } else if (space) {
            add(0x140, 4), add(0x123, -2), add(0x1, -1), add(0x1D1, -4);
        }
        break;
    case 12:
        if (base) {
            add(0x15D, 0xc), add(0x1D1, -4);
            b.set(0xEB5, 1), b.set(0x2A, 0);
            add(0x1E, -9);
            stage();
        } else if (space) {
            add(0x1D1, -2), add(0x15D, 6);
        }
        break;
    case 13:
        add(0xF84, 1);
        if (base) {
            if (level == 0)
                add(0x17A, 1);
            b.set(0xFFA, 1);
            add(0x17A, 2), add(0x123, -2), add(0x1D1, -4), add(0x1, -6);
            stage();
        } else if (space) {
            add(0x17A, 1), add(0x123, -1), add(0x1, -1);
            b.set(0xFFA, 1);
            add(0x1D1, -4);
        }
        break;
    case 15:
        add(0xF84, 1);
        if (b.get(0x1BB) != 0) {
            b.set(0xFFC, 1);
            b.set(0x1BB, 0);
        }
        if (base) {
            add(0x17A, 2), add(0x123, -2), add(0x1D1, -4), add(0x1, -2);
            stage();
        } else if (space) {
            add(0x123, -1), add(0x1, -1), add(0x1D1, -4);
        }
        break;
    case 16:
        if (level >= 0 && level < 2)
            add(0x15D, -3), add(0x1, 3), add(0x1D1, -6);
        else if (space)
            add(0x1D1, -3);
        break;
    default:
        break;
    }
    // Whatever the race, the fight is counted, and a race with no worlds left is noted.
    add(0xF85, 1);
    if (b.get(0x0) != 0)
        b.set(0xFDF, 1);
    b.set(0x0, 1);
    clamp_standings(b);
    if (live_of_index == 0) {
        b.set(0xFDE, 1);
        if (p == 0xb)
            return true;
    }
    return false;
}

} // namespace starspeed::games::lightspeed
