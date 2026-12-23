#pragma once
// What the species' ships are made of, as data (a game's `ship_stats.json`, which a mod can
// override): a species takes its stats when it is made, so other numbers need no change of code.
#include "core/error.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::games::combat {

struct ship_stats {
    std::uint16_t state = 0;   ///< category in the low byte, the side in the high byte
    std::uint16_t model = 0x100;
    std::int16_t hull = 0;
    std::int16_t top_speed = 0;
    bool starts_at_top_speed = false; ///< the ship begins flying at its top speed
    std::uint16_t turn_rate = 0;
    std::int16_t radius = 0;
    std::uint8_t light = 0;
};

/// The ships' stats by the species' name and the role's.
class stats_book {
public:
    /// A book of the species and roles that `text` names, with the numbers it gives (JSON of the
    /// form `with` reads). A game's module registers the book of the ships its species' makers
    /// read.
    static core::result<stats_book> from_text(std::string_view text);

    /// This book with the changes of `text`, JSON of the shipped file's form: species hold roles, roles hold the
    /// fields to change (numbers, or strings such as "0x0E03"). A species, role or field the book does not have fails.
    core::result<stats_book> with(std::string_view text) const;

    bool has(std::string_view species) const { return species_list_.find(species) != species_list_.end(); }

    /// Whether `from` has every role that `to` has, so that it can stand in for it.
    bool can_serve(std::string_view from, std::string_view to) const;

    /// This book with the entry `from` also under the name `to`, in place of what was there.
    stats_book serving(std::string_view from, std::string_view to) const;

    /// The stats of a role; one the book does not have is a programming error (throws).
    const ship_stats& at(std::string_view species, std::string_view role) const;

private:
    std::map<std::string, std::map<std::string, ship_stats, std::less<>>, std::less<>> species_list_;
};

} // namespace starspeed::games::combat
