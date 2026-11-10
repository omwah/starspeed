#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::sim {

class world;

/// A system runs once per simulation tick and works on the world.
using system_fn = std::function<void(world&)>;

/// The ordered list of systems run each tick.
///
/// Every system has a unique name. The base game registers its systems under
/// stable names such as "combat.resolve"; extensions place their own relative
/// to those anchors (`insert_after("combat.resolve", ...)`), or change one with
/// `replace` / `wrap`.
class schedule {
public:
    /// Appends a system. @throws std::invalid_argument if the name is in use.
    void add(std::string name, system_fn fn);
    /// @throws std::invalid_argument if the name is in use or the anchor is unknown.
    void insert_before(std::string_view anchor, std::string name, system_fn fn);
    void insert_after(std::string_view anchor, std::string name, system_fn fn);

    /// Swaps in a new implementation under the same name and position.
    /// @throws std::invalid_argument if the name is unknown.
    void replace(std::string_view name, system_fn fn);
    /// Like `replace`, but `wrapper` receives the current implementation so
    /// it can run it (before, after, or conditionally).
    void wrap(std::string_view name, std::function<system_fn(system_fn)> wrapper);

    void remove(std::string_view name);
    bool contains(std::string_view name) const;
    /// System names in the order they run.
    std::vector<std::string> names() const;

    void run(world& w) const;

private:
    struct entry {
        std::string name;
        system_fn fn;
    };
    std::size_t index_of(std::string_view name) const;  // throws if unknown
    void check_new(const std::string& name) const;

    std::vector<entry> systems_;
};

}  // namespace starspeed::sim
