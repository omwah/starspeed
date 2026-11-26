#include "games/common/combat/ship_systems.h"

#include <algorithm>

namespace starspeed::games::combat {

namespace {
using u8 = std::uint8_t;
// Where each group's three arrays start (fitted, working, last hit), as data-segment addresses.
struct group_at {
    std::uint16_t fitted, working, stamp;
};
constexpr std::array<group_at, ship_systems::group_count> groups{{{0x0, 0xA, 0x14},
                                                                  {0x1E, 0x2A, 0x36},
                                                                  {0x42, 0x4F, 0x5C},
                                                                  {0x6A, 0x77, 0x84},
                                                                  {0x92, 0x99, 0xA0}}};
constexpr std::uint16_t spare_row_stride = 11; // cells
} // namespace

ship_systems::ship_systems(std::span<const std::uint8_t> fitting,
                           std::span<const std::uint8_t> table) {
    for (int g = 0; g < group_count; ++g)
        for (int i = 0; i < group_size[static_cast<std::size_t>(g)]; ++i) {
            const auto from =
                fitting_offsets[static_cast<std::size_t>(g)] + static_cast<std::size_t>(i);
            at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].fitted + i)) =
                from < fitting.size() ? fitting[from] : u8{0};
        }
    kind_counts = new_ship_kinds;
    armour() = new_ship_armour;
    for (std::size_t i = 0; i < pick_entries && i < table.size(); ++i)
        picks[i] = table[i];
    refresh();
}

ship_systems ship_systems::gifted(std::span<const std::uint8_t> table) {
    ship_systems s;
    for (int g = 0; g < group_count; ++g)
        for (int i = 0; i < group_size[static_cast<std::size_t>(g)]; ++i) {
            s.at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].fitted + i)) = 1;
            s.at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].stamp + i)) = 0;
        }
    for (int i = 0; i < 4; ++i)
        s.at(static_cast<std::uint16_t>(0x6 + i)) = 3;   // four places of the first group hold three each
    s.at(0x4E) = 3;
    s.at(0x76) = 2;
    s.kind_counts = {9, 4, 10, 4, 4, 8, 8, 6, 1, 1, 15};
    s.armour() = 15;
    for (std::size_t i = 0; i < pick_entries && i < table.size(); ++i)
        s.picks[i] = table[i];
    s.refresh();
    return s;
}

std::uint8_t& ship_systems::fitted_at(int g, int i) {
    return at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].fitted + i));
}
std::uint8_t& ship_systems::working_at(int g, int i) {
    return at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].working + i));
}
std::uint8_t& ship_systems::stamp_at(int g, int i) {
    return at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].stamp + i));
}
std::uint8_t ship_systems::fitted_at(int g, int i) const {
    return at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].fitted + i));
}
std::uint8_t ship_systems::working_at(int g, int i) const {
    return at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].working + i));
}
std::uint8_t ship_systems::stamp_at(int g, int i) const {
    return at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].stamp + i));
}

void ship_systems::refresh() {
    // What is working starts as a copy of what is fitted...
    for (int g = 0; g < group_count; ++g)
        for (int i = 0; i < group_size[static_cast<std::size_t>(g)]; ++i)
            at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].working + i)) =
                at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].fitted + i));
    // ...less whatever hangs on something that is missing.
    if (at(0x4E) == 0)
        for (int i = 0; i < 13; ++i)
            at(static_cast<std::uint16_t>(0x4F + i)) = 0;
    for (int i = 0; i < 4; ++i)
        if (at(static_cast<std::uint16_t>(0x46 + i)) == 0) {
            at(static_cast<std::uint16_t>(0x4F + i)) = 0;
            at(static_cast<std::uint16_t>(0x57 + i)) = 0;
        }
    for (int i = 0; i < 4; ++i)
        if (at(static_cast<std::uint16_t>(0x42 + i)) == 0)
            at(static_cast<std::uint16_t>(0x57 + i)) = 0;
    for (int i = 0; i < 2; ++i) {
        if (at(static_cast<std::uint16_t>(0x6 + i * 2)) == 0) {
            at(static_cast<std::uint16_t>(0xC + i)) = 0;
            at(static_cast<std::uint16_t>(0xE + i)) = 0;
        }
        if (at(static_cast<std::uint16_t>(0x4 + i)) == 0)
            at(static_cast<std::uint16_t>(0xC + i)) = 0;
    }
    for (int i = 0; i < 2; ++i)
        if (at(static_cast<std::uint16_t>(0x7 + i * 2)) == 0)
            at(static_cast<std::uint16_t>(0xA + (i ^ 1))) = 0;
    if (at(0x76) == 0) {
        for (int i = 0; i < 6; ++i) {
            at(static_cast<std::uint16_t>(0x77 + i)) = 0;
            at(static_cast<std::uint16_t>(0x7D + i)) = 0;
        }
    } else {
        for (int i = 0; i < 6; ++i)
            if (at(static_cast<std::uint16_t>(0x6A + i)) == 0 ||
                at(static_cast<std::uint16_t>(0x70 + i)) == 0) {
                at(static_cast<std::uint16_t>(0x77 + i)) = 0;
                at(static_cast<std::uint16_t>(0x7D + i)) = 0;
            }
    }
    if (at(0x29) == 0 || at(0x25) == 0)
        for (int i = 0; i < 3; ++i) {
            at(static_cast<std::uint16_t>(0x2A + i)) = 0;
            at(static_cast<std::uint16_t>(0x2D + i)) = 0;
            at(static_cast<std::uint16_t>(0x30 + i)) = 0;
        }
    for (int i = 0; i < 2; ++i) {
        const int k = i * 2;
        if (at(static_cast<std::uint16_t>(0x27 + i)) == 0) {
            at(static_cast<std::uint16_t>(0x2D + k)) = 0;
            at(static_cast<std::uint16_t>(0x30 + k)) = 0;
            at(static_cast<std::uint16_t>(0x2A + k)) = 0;
        }
        if (at(static_cast<std::uint16_t>(0x24 + k)) == 0) {
            at(static_cast<std::uint16_t>(0x2D + k)) = 0;
            at(static_cast<std::uint16_t>(0x2A + k)) = 0;
        }
        if (at(static_cast<std::uint16_t>(0x21 + k)) == 0)
            at(static_cast<std::uint16_t>(0x2A + k)) = 0;
    }
    if (at(0x22) == 0)
        at(0x2B) = 0;
}

void ship_systems::lose(int kind) {
    // One fewer of the kind of item that was knocked out (kinds 0..16 share eleven counters).
    static constexpr std::array<std::int8_t, 17> counter{0, 1, 1, 1, 2, 3, 3, 4, 4,
                                                         5, 6, 7, 8, 8, 8, 9, 9};
    if (kind < 0 || kind > 16)
        return;
    --kind_counts[static_cast<std::size_t>(counter[static_cast<std::size_t>(kind)])];
}

bool ship_systems::any_spare() const {
    for (int row = 0; row < 3; ++row)
        for (int i = 0; i < 10; ++i)
            if (spares[static_cast<std::size_t>(row * spare_row_stride + i)] != 0)
                return true;
    return false;
}

int ship_systems::spend_spares(int budget, core::rng& rng) {
    auto p = static_cast<std::int16_t>(budget);
    while (armour() != 0 && p != 0) {
        --p;
        --armour();
    }
    if (p > 0) {
        std::int8_t tries = 0;
        for (; p > 0 && any_spare() && tries < 60; ++tries) {
            const int pick = rng.below(9);
            for (int row = 0; row < 3; ++row) {
                auto& cell = spares[static_cast<std::size_t>(row * spare_row_stride + pick)];
                if (cell != 0) {
                    --cell;
                    --p;
                    break;
                }
            }
        }
        if (tries > 59 && p > 0 && any_spare()) {
            for (int row = 0; row < 3; ++row)
                for (int i = 0; i < 10; ++i) {
                    auto& cell = spares[static_cast<std::size_t>(row * spare_row_stride + i)];
                    if (cell != 0) {
                        --cell;
                        --p;
                        if (p == 0 || !any_spare())
                            return p;
                    }
                }
        }
    }
    return p;
}

void ship_systems::group_a(int& budget) {
    std::array<int, 4> n{};
    for (int i = 0; i < 2; ++i) {
        if (at(static_cast<std::uint16_t>(0x2 + i)))
            n[static_cast<std::size_t>(i * 2)] += 2;
        if (at(static_cast<std::uint16_t>(0x4 + i)))
            n[static_cast<std::size_t>(i * 2)] += 1;
        if (at(static_cast<std::uint16_t>(0x6 + i * 2)))
            n[static_cast<std::size_t>(i * 2)] += 1;
    }
    for (int i = 0; i < 2; ++i) {
        if (at(static_cast<std::uint16_t>(0x0 + i)))
            n[static_cast<std::size_t>(i * 2 + 1)] += 2;
        if (at(static_cast<std::uint16_t>(0x7 + i * 2)))
            n[static_cast<std::size_t>(i * 2 + 1)] += 1;
    }
    int best = 0;
    for (int i = 0; i < 4; ++i)
        if (n[static_cast<std::size_t>(best)] < n[static_cast<std::size_t>(i)])
            best = i;
    auto knock = [&](int fitted, int working, int stamp, int kind) {
        if (at(static_cast<std::uint16_t>(fitted)) != 0 && budget != 0) {
            at(static_cast<std::uint16_t>(working)) = 0;
            at(static_cast<std::uint16_t>(stamp)) = stamp_;
            at(static_cast<std::uint16_t>(fitted)) = 0;
            lose(kind);
            --budget;
        }
    };
    if (best == 0 || best == 2) {
        const int h = best / 2;
        knock(0x2 + h, 0xC + h, 0x16 + h, 0);
        knock(0x4 + h, 0xE + h, 0x18 + h, 0xB);
        knock(0x6 + best, 0x10 + best, 0x1A + best, 1);
    }
    if (best == 1 || best == 3) {
        const int h = best / 2;
        knock(0x0 + h, 0xA + h, 0x14 + h, 7);
        knock(0x6 + best, 0x10 + best, 0x1A + best, 1);
    }
    refresh();
}

void ship_systems::group_b(int& budget) {
    auto knock = [&](int fitted, int working, int stamp, int kind) {
        if (at(static_cast<std::uint16_t>(fitted)) != 0 && budget != 0) {
            at(static_cast<std::uint16_t>(working)) = 0;
            at(static_cast<std::uint16_t>(stamp)) = stamp_;
            at(static_cast<std::uint16_t>(fitted)) = 0;
            lose(kind);
            --budget;
        }
    };
    if (at(0x27) == 0 && at(0x28) == 0 && at(0x25) == 0 && at(0x29) != 0) {
        at(0x35) = 0;
        at(0x41) = stamp_;
        at(0x29) = 0;
        lose(7);
        return; // no clean-up on this path
    }
    std::array<int, 3> n{};
    for (int i = 0; i < 2; ++i) {
        if (at(0x27))
            ++n[0];
        if (at(0x28))
            ++n[2];
    }
    for (int i = 0; i < 3; ++i) {
        if (at(static_cast<std::uint16_t>(0x1E + i)))
            ++n[static_cast<std::size_t>(i)];
        if (at(static_cast<std::uint16_t>(0x21 + i)))
            ++n[static_cast<std::size_t>(i)];
        if (at(static_cast<std::uint16_t>(0x24 + i)))
            ++n[static_cast<std::size_t>(i)];
    }
    int best = 0;
    for (int i = 0; i < 3; ++i)
        if (n[static_cast<std::size_t>(best)] < n[static_cast<std::size_t>(i)])
            best = i;
    knock(0x1E + best, 0x2A + best, 0x36 + best, 9);
    knock(0x21 + best, 0x2D + best, 0x39 + best, 4);
    knock(0x24 + best, 0x30 + best, 0x3C + best, 0xB);
    if (best == 0)
        knock(0x27, 0x33, 0x3F, 10);
    if (best == 2)
        knock(0x28, 0x34, 0x40, 10);
    refresh();
}

void ship_systems::group_c(int& budget) {
    if (at(0x4E) == 0)
        return;
    std::array<int, 4> n{};
    for (int i = 0; i < 4; ++i) {
        if (at(static_cast<std::uint16_t>(0x4A + i)))
            ++n[static_cast<std::size_t>(i)];
        if (at(static_cast<std::uint16_t>(0x42 + i)))
            ++n[static_cast<std::size_t>(i)];
        if (at(static_cast<std::uint16_t>(0x46 + i)))
            ++n[static_cast<std::size_t>(i)];
    }
    if (n[0] == 0 && n[1] == 0 && n[2] == 0 && n[3] == 0) {
        at(0x4E) = 0;
        at(0x68) = stamp_;
        at(0x5B) = 0;
        lose(0xC);
    } else {
        int best = 0;
        for (int i = 0; i < 4; ++i)
            if (n[static_cast<std::size_t>(best)] < n[static_cast<std::size_t>(i)])
                best = i;
        if (at(static_cast<std::uint16_t>(0x4A + best)) != 0 && budget != 0) {
            at(static_cast<std::uint16_t>(0x4A + best)) = 0;
            at(static_cast<std::uint16_t>(0x57 + best)) = 0;
            at(static_cast<std::uint16_t>(0x64 + best)) = stamp_;
            lose(9);
            --budget;
        }
        if (at(static_cast<std::uint16_t>(0x42 + best)) != 0 && budget != 0) {
            at(static_cast<std::uint16_t>(0x42 + best)) = 0;
            at(static_cast<std::uint16_t>(0x5C + best)) = stamp_;
            at(static_cast<std::uint16_t>(0x4F + best)) = 0;
            lose(5);
            --budget;
        }
        if (at(static_cast<std::uint16_t>(0x46 + best)) != 0 && budget != 0) {
            at(static_cast<std::uint16_t>(0x46 + best)) = 0;
            at(static_cast<std::uint16_t>(0x53 + best)) = 0;
            at(static_cast<std::uint16_t>(0x60 + best)) = stamp_;
            lose(10);
            --budget;
        }
    }
    refresh();
}

void ship_systems::group_d(int& budget, core::rng& rng) {
    while (budget >= 1 && at(0x76) != 0) {
        int zeros = 0;
        for (int i = 0; i < 6; ++i) {
            if (at(static_cast<std::uint16_t>(0x6A + i)) == 0)
                ++zeros;
            if (at(static_cast<std::uint16_t>(0x70 + i)) == 0)
                ++zeros;
        }
        const int k = rng.next15() % 13;
        if (k == 12) {
            if (at(0x76) != 0 && zeros > 9) {
                at(0x83) = 0;
                at(0x90) = stamp_;
                at(0x76) = 0;
                lose(0xF);
                --budget;
            }
            continue;
        }
        const int j = k / 2;
        if (k % 2 == 0) {
            if (at(static_cast<std::uint16_t>(0x70 + j)) == 0)
                continue;
            at(static_cast<std::uint16_t>(0x7D + j)) = 0;
            at(static_cast<std::uint16_t>(0x8A + j)) = stamp_;
            at(static_cast<std::uint16_t>(0x70 + j)) = 0;
            lose(4);
        } else {
            if (at(static_cast<std::uint16_t>(0x6A + j)) == 0)
                continue;
            at(static_cast<std::uint16_t>(0x77 + j)) = 0;
            at(static_cast<std::uint16_t>(0x84 + j)) = stamp_;
            at(static_cast<std::uint16_t>(0x6A + j)) = 0;
            lose(0);
        }
        --budget;
    }
    refresh();
}

void ship_systems::group_e(int& budget) {
    auto knock = [&](int fitted, int working, int stamp, int kind) {
        if (at(static_cast<std::uint16_t>(fitted)) != 0 && budget != 0) {
            at(static_cast<std::uint16_t>(working)) = 0;
            at(static_cast<std::uint16_t>(stamp)) = stamp_;
            at(static_cast<std::uint16_t>(fitted)) = 0;
            lose(kind);
            --budget;
        }
    };
    knock(0x98, 0x9F, 0xA6, 9);
    knock(0x97, 0x9E, 0xA5, 4);
    knock(0x96, 0x9D, 0xA4, 0);
    knock(0x95, 0x9C, 0xA3, 0xB);
    knock(0x94, 0x9B, 0xA2, 7);
    knock(0x92, 0x99, 0xA0, 10);
    knock(0x93, 0x9A, 0xA1, 10);
    refresh();
}

int ship_systems::damage(int budget, core::rng& rng) {
    stamp_ = 1;
    const int pick = picks[rng.next15() & 0xF];
    last_hit = pick;
    int left = static_cast<std::int16_t>(budget);
    switch (pick) {
    case 0:
        group_a(left);
        break;
    case 1:
        group_b(left);
        break;
    case 2:
        group_c(left);
        break;
    case 3:
        group_d(left, rng);
        break;
    case 4:
        group_e(left);
        break;
    default:
        break;
    }
    if (left != 0) {
        const int before = left;
        left = spend_spares(left, rng);
        if (left != before)
            last_hit = 5;
    }
    return left;
}

int ship_systems::break_panel(core::rng& rng) {
    // The fitted and working bytes of the eight places (two bytes each, in the ship's block).
    static constexpr std::array<std::array<std::uint16_t, 2>, 8> place{{{0x1E, 0x36},
                                                                        {0x1F, 0x37},
                                                                        {0x20, 0x38},
                                                                        {0x4A, 0x64},
                                                                        {0x4B, 0x65},
                                                                        {0x4C, 0x66},
                                                                        {0x4D, 0x67},
                                                                        {0x98, 0xA6}}};
    for (int tries = 0; tries < 20; ++tries) {
        const auto which = static_cast<std::size_t>(rng.next15() % 8);
        if (flash[which] != 0)
            continue;
        flash[which] = 1;
        at(place[which][0]) = 0;
        at(place[which][1]) = 0;
        ++panels_broken;
        return static_cast<int>(which);
    }
    return -1;
}

void ship_systems::restore(int group) {
    if (group < 0 || group >= group_count)
        return;
    for (int i = 0; i < group_size[static_cast<std::size_t>(group)]; ++i) {
        fitted_at(group, i) = 1;
        stamp_at(group, i) = 0;
    }
    if (group == 0) {
        fitted_at(0, 6) = fitted_at(0, 8) = 3;
        fitted_at(0, 7) = fitted_at(0, 9) = 2;
    } else if (group == 2) {
        fitted_at(2, 12) = 3;
        for (int i = 0; i < 4; ++i)
            fitted_at(2, i) = 2;
    } else if (group == 3) {
        fitted_at(3, 12) = 2;
    }
    refresh();
}

void ship_systems::surrender_set() {
    for (int i = 0; i < surrendered_slots; ++i) {
        fitted_at(surrendered_group, i) = 0;
        working_at(surrendered_group, i) = 0;
        stamp_at(surrendered_group, i) = 1;
    }
    auto& count = kind_counts[surrendered_kind];
    count = static_cast<std::uint8_t>(count - surrendered_slots);
    for (const auto cell : surrendered_spares)
        spares[cell] = 0;
}

void ship_systems::upset(int count, core::rng& rng) {
    // The slots of each group in the order the original lists them (its table of the group's controls).
    static constexpr std::array<std::uint8_t, 10> g0{3, 2, 0, 1, 8, 9, 6, 7, 5, 4};
    static constexpr std::array<std::uint8_t, 12> g1{2, 0, 1, 5, 3, 4, 8, 6, 7, 10, 9, 11};
    static constexpr std::array<std::uint8_t, 13> g2{0xb, 0xa, 8, 9, 3, 0, 2, 1, 7, 6, 4, 5, 0xc};
    static constexpr std::array<std::uint8_t, 12> g3{0, 2, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    static constexpr std::array<std::uint8_t, 7> g4{0, 1, 2, 3, 4, 5, 6};
    const std::array<std::span<const std::uint8_t>, group_count> lists{g0, g1, g2, g3, g4};
    const int group = picks[rng.next15() & 0xF] % group_count;
    const auto& list = lists[static_cast<std::size_t>(group)];
    const int n = static_cast<int>(list.size());
    count = std::min(count, n);
    std::array<int, 13> chosen{};
    for (int i = 0; i < count; ++i) {
        bool fresh;
        int pick;
        do {
            fresh = true;
            pick = rng.below(static_cast<std::int16_t>(n));
            for (int j = 0; j < i; ++j)
                if (chosen[static_cast<std::size_t>(j)] == pick)
                    fresh = false;
        } while (!fresh);
        chosen[static_cast<std::size_t>(i)] = pick;
    }
    for (int i = 0; i < count; ++i) {
        const int slot = list[static_cast<std::size_t>(chosen[static_cast<std::size_t>(i)])];
        auto& fitted = fitted_at(group, slot);
        auto& stamp = stamp_at(group, slot);
        if (stamp == 0) {
            if (fitted != 0) {
                fitted = 0;
                stamp = 1;
            }
        } else {
            fitted = 1;
            stamp = 0;
        }
    }
    refresh();
}

void ship_systems::add_spare(int item, int count) {
    // Where each item's count sits among the spares (the original's routine writes each by
    // address).
    static constexpr std::array<std::uint8_t, 17> cell{0, 1, 12, 23, 2,  3,  14, 4, 15,
                                                       5, 6, 7,  8,  19, 30, 9,  20};
    if (item < 0 || item >= static_cast<int>(cell.size()))
        return;
    auto& n = spares[cell[static_cast<std::size_t>(item)]];
    n = static_cast<std::int16_t>(n + count);
}

int ship_systems::jettison(int count, core::rng& rng) {
    stamp_ = 0;
    int left = spend_spares(static_cast<std::int16_t>(count), rng);
    if (left != 0) {
        const int pick = rng.next15() & 0xF;
        if (pick < 3)
            group_a(left);
        else if (pick < 7)
            group_b(left);
        else if (pick < 11)
            group_c(left);
        else if (pick == 11)
            group_d(left, rng);
        else
            group_e(left);
    }
    stamp_ = 1;
    refresh();
    return left;
}

void ship_systems::strip(core::rng& rng) {
    stamp_ = 0;
    int left = spend_spares(stripping_budget, rng);
    for (int round = 0; round < 4; ++round) {
        group_a(left);
        group_b(left);
        group_c(left);
        group_d(left, rng);
        group_e(left);
    }
    stamp_ = 1;
    spares[parting_spare] = 1;
    refresh();
}

int ship_systems::main_gun_delay() const {
    // Which of the last group's working items shorten the delay.
    static constexpr std::array<int, 5> items{0, 1, 4, 5, 6};
    int delay = 0x30C;
    for (const int i : items)
        if (at(static_cast<std::uint16_t>(0x99 + i)) != 0)
            delay -= 0x78;
    return delay;
}

int ship_systems::main_gun_damage() const {
    int damage = 0x96;
    if (at(0x95) != 0)
        damage += working_in_fourth_group() * 0x32;
    if (at(0x94) != 0)
        damage += 100;
    return damage;
}

int ship_systems::power_capacity() const {
    auto s = [&](int a) {
        return static_cast<int>(static_cast<std::int8_t>(at(static_cast<std::uint16_t>(a))));
    };
    int from_fourth_group = (s(0xE) + s(0xF)) * 3;
    if (working_in_fourth_group() < from_fourth_group)
        from_fourth_group = working_in_fourth_group();
    const int value = (((s(0x10) + 1) >> 1) + ((s(0x11) + 1) >> 1) + ((s(0x12) + 1) >> 1) +
                       ((s(0x13) + 1) >> 1)) *
                          4 +
                      (s(0xA) + s(0xB)) * 5 + from_fourth_group +
                      (s(0xC) + s(0xD)) * 2 + s(0xE) + s(0xF);
    return static_cast<std::int16_t>(value) < 0 ? 0 : static_cast<std::int16_t>(value);
}

int ship_systems::fitted_count() const {
    int n = 0;
    for (int g = 0; g < group_count; ++g)
        for (int i = 0; i < group_size[static_cast<std::size_t>(g)]; ++i)
            n +=
                at(static_cast<std::uint16_t>(groups[static_cast<std::size_t>(g)].fitted + i)) != 0;
    return n;
}

int ship_systems::working_in_fourth_group() const {
    int n = 0;
    for (int i = 0; i < 6; ++i)
        n += at(static_cast<std::uint16_t>(0x77 + i)) != 0;
    return n;
}

int ship_systems::shield_front() const {
    auto s = [&](int a) { return static_cast<std::int8_t>(at(static_cast<std::uint16_t>(a))); };
    int v = s(0x2A) + s(0x2D) + s(0x2C) + s(0x2F);
    if (working_in_fourth_group() > 3)
        v += s(0x30) + s(0x32);
    return v;
}

int ship_systems::shield_back() const {
    auto s = [&](int a) { return static_cast<std::int8_t>(at(static_cast<std::uint16_t>(a))); };
    int v = s(0x2B) + s(0x2E) + s(0x35);
    if (working_in_fourth_group() > 3)
        v += s(0x31);
    return v;
}

} // namespace starspeed::games::combat
