#pragma once
// The enemy species' rules by name: what builds each one. A module (or a mod) adds or replaces a
// species by registering a maker under a name. A game whose modules register none has an empty
// catalogue.
#include "core/bytes.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/ship_stats.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::combat {

class species_makers {
public:
    /// Builds a species' rules, its ships with the numbers of the stats book it is given.
    using maker = std::function<std::shared_ptr<const enemy_species>(const stats_book&)>;

    /// Builds a species' rules from numbers the player's data files hold, with the stats book it is
    /// given.
    using file_maker = std::function<std::shared_ptr<const enemy_species>(const core::byte_vector&,
                                                                          const stats_book&)>;

    /// Registers (or replaces) the maker of this name.
    void add(std::string name, maker make) { makers_[std::move(name)] = std::move(make); }

    /// Registers (or replaces) the maker of a species built from the player's data files, by name.
    /// A species of this name has no maker until the game that has read the files gives them to
    /// `make_from_files`.
    void add_from_files(std::string name, file_maker make) {
        from_files_[std::move(name)] = std::move(make);
    }

    /// Whether the name is of a species built from the player's data files.
    bool built_from_files(std::string_view name) const {
        return from_files_.find(name) != from_files_.end();
    }

    /// The builder of a species built from the player's data files (empty: none of this name).
    file_maker find_from_files(std::string_view name) const {
        const auto it = from_files_.find(name);
        return it == from_files_.end() ? file_maker{} : it->second;
    }

    /// The rules of a species built from the data files `bytes`, or null when the name is not of
    /// one.
    std::shared_ptr<const enemy_species> make_from_files(std::string_view name,
                                                         const core::byte_vector& bytes,
                                                         const stats_book& book) const {
        const auto it = from_files_.find(name);
        return it == from_files_.end() ? nullptr : it->second(bytes, book);
    }

    /// The book of the species' ships' numbers the makers read, as a game's module registered it
    /// (empty until then).
    const stats_book& stats() const { return stats_; }
    void set_stats(stats_book book) { stats_ = std::move(book); }

    /// The names of the species built from the player's data files, sorted.
    std::vector<std::string> names_from_files() const {
        std::vector<std::string> out;
        for (const auto& [name, make] : from_files_)
            out.push_back(name);
        return out;
    }

    bool has(std::string_view name) const { return makers_.find(name) != makers_.end(); }

    /// The maker of this name (empty: none).
    maker find(std::string_view name) const {
        const auto it = makers_.find(name);
        return it == makers_.end() ? maker{} : it->second;
    }

    /// The rules the maker of this name builds, or null when there is none.
    std::shared_ptr<const enemy_species> make(std::string_view name, const stats_book& book) const {
        const auto it = makers_.find(name);
        return it == makers_.end() ? nullptr : it->second(book);
    }

    /// As above, with the catalogue's own book of the ships' numbers.
    std::shared_ptr<const enemy_species> make(std::string_view name) const {
        return make(name, stats_);
    }

    /// The registered names, sorted.
    std::vector<std::string> names() const {
        std::vector<std::string> out;
        for (const auto& [name, make] : makers_) out.push_back(name);
        return out;
    }

private:
    std::map<std::string, maker, std::less<>> makers_;
    std::map<std::string, file_maker, std::less<>> from_files_;
    stats_book stats_;
};

} // namespace starspeed::games::combat
