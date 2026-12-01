#pragma once
/// The rules a mod written in Lua can override (`ss.override`), each as plain structs of what it is
/// given and what it answers. A struct names its fields in `fields`, and a Lua table with those
/// names stands for it.
#include "games/common/hooks/ids.h"

#include <array>
#include <cstdint>
#include <vector>

namespace starspeed::games::hooks::points {

/// `travel.fuel_for`: what the spindrive burns for a stretch.
struct travel_fuel_for_args {
    int length = 0;        ///< the stretch
    int working_pairs = 0; ///< working pairs of turbines and accelerators
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("length", s.length);
        f("working_pairs", s.working_pairs);
    }
};
struct travel_fuel_for_result {
    int fuel = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("fuel", s.fuel); }
};

/// `travel.legs`: the stretches a journey is flown in.
struct travel_legs_args {
    int distance = 0;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("distance", s.distance);
    }
};
struct travel_legs_result {
    std::vector<int> legs; ///< stretch lengths in flying order
    template <class Self, class Field> static void fields(Self& s, Field&& f) { f("legs", s.legs); }
};

/// A system as `travel.roll_encounter` sees it.
struct encounter_system {
    std::int16_t x = 0, y = 0, z = 0;
    species_number species = no_species; ///< whose it is
    bool lives = false;                  ///< that species has a system left
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("x", s.x);
        f("y", s.y);
        f("z", s.z);
        f("species", s.species);
        f("lives", s.lives);
    }
};
/// `travel.roll_encounter`: what the ship meets at the end of a leg.
struct travel_roll_encounter_args {
    int cluster = 1;
    std::array<std::int16_t, 3> position{}; ///< the ship
    std::vector<encounter_system> systems;  ///< the cluster's, in its file's order
    std::vector<int> treaties;              ///< the species with a signed treaty
    int forced = 0; ///< the species that has set out to find the ship (0: none)
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("position", s.position);
        f("systems", s.systems);
        f("treaties", s.treaties);
        f("forced", s.forced);
    }
};
struct travel_roll_encounter_result {
    species_number species = -1; ///< the species met, or -1 for nothing
    int level = 3;               ///< 2 near a base, 3 in deep space
    int forced = 0;              ///< the species still looking for the ship after this
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("species", s.species);
        f("level", s.level);
        f("forced", s.forced);
    }
};

/// `travel.attacks`: whether a species met pulls the ship out of the drive.
struct travel_attacks_args {
    int cluster = 1;
    species_number species = no_species;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("cluster", s.cluster);
        f("species", s.species);
    }
};
struct travel_attacks_result {
    bool attacks = false;
    template <class Self, class Field> static void fields(Self& s, Field&& f) {
        f("attacks", s.attacks);
    }
};

} // namespace starspeed::games::hooks::points
