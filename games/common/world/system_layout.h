#pragma once
// What a game's star systems hold: how many deposits a system has, what kinds of deposit there are
// and what each yields, and the fields a system keeps about itself. The original games' is the
// constants it replaces: eleven places a system, five kinds, no fields.
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games {

/// One kind of deposit: its name, and what a pod of it yields (an item's id, kept as the game
/// wrote it; empty for a kind that yields nothing to the hold).
struct deposit_kind {
    std::string name;
    std::string yields;
    friend bool operator==(const deposit_kind&, const deposit_kind&) = default;
};

/// A thing a system keeps about itself, by name, with the whole numbers it may hold.
struct system_field {
    std::string name;
    int least = 0, most = 0;
    friend bool operator==(const system_field&, const system_field&) = default;
};

struct system_layout {
    /// A game that gave none has the originals': eleven places in each system, written out in the
    /// cluster file whether used or not, and kinds by number.
    bool declared = false;
    /// The places a system may have for deposits: exactly this many in the originals' form, at
    /// most this many in a game's own.
    std::size_t places = 11;
    std::vector<deposit_kind> kinds;  ///< the kinds of deposit, by number from 0
    std::vector<system_field> fields; ///< what a system keeps about itself (the originals: none)

    /// The bounds the reader holds a game's own file to.
    static constexpr std::size_t most_places = 32, most_kinds = 16, most_fields = 16;

    /// The kind of that name, or -1.
    int kind_named(std::string_view name) const {
        for (std::size_t i = 0; i < kinds.size(); ++i)
            if (kinds[i].name == name)
                return static_cast<int>(i);
        return -1;
    }
    /// The field of that name (null: none).
    const system_field* field(std::string_view name) const {
        for (const auto& f : fields)
            if (f.name == name)
                return &f;
        return nullptr;
    }

    /// The original games': eleven places, five kinds (the first four yield what the hold counts
    /// as its four resources, in order; the fifth, a place to settle, yields nothing), no fields.
    static const system_layout& original();
    friend bool operator==(const system_layout&, const system_layout&) = default;
};

/// Reads a game's own layout (`rules/systems.json`): `places` (0 to 32), `kinds` (a list of 1 to 16
/// `{"name", "yields"}`) and optionally `fields` (an object of up to 16 names, each with `min` and
/// `max`). @return whether the text was one; if not, `why` says why, naming the place, and `out` is
/// left as it was.
bool read_system_layout(std::string_view text, system_layout& out, std::string& why);

} // namespace starspeed::games
