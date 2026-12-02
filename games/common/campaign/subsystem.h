#pragma once
// The campaign cut into subsystems: each is a named part of the game that owns its state, its
// screens and (later) its services, saved section, key actions, rules and events. What is left in
// the campaign itself is the core: the world of systems and speakers, the variables, the clock,
// the game's flow, saving, and the menus.
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::common {

class campaign;

/// The names of the campaign's subsystems.
namespace subsystem_names {
inline constexpr std::string_view chart = "chart";
inline constexpr std::string_view travel = "travel";
inline constexpr std::string_view ship = "ship";
inline constexpr std::string_view fights = "fights";
inline constexpr std::string_view trade = "trade";
inline constexpr std::string_view mining = "mining";
inline constexpr std::string_view talks = "talks";
inline constexpr std::string_view ending = "ending";
/// What owns the screens, state and saved parts no subsystem does.
inline constexpr std::string_view campaign_core = "core";
} // namespace subsystem_names

/// A part of the campaign. A subsystem holds the state that is its own, and says which screens of
/// the catalogue it owns; the campaign reaches it through its registry, and a subsystem reaches
/// another only through the services that one provides (see `subsystem_services.h`).
class campaign_subsystem {
public:
    virtual ~campaign_subsystem() = default;
    /// Its name, one of `subsystem_names`.
    virtual std::string_view name() const = 0;
    /// The names of the subsystems it cannot do without.
    virtual std::vector<std::string_view> needs() const { return {}; }
    /// The names of the catalogue screens it owns (see `campaign::screen_names`), as
    /// `screen_owners` gives them.
    std::vector<std::string_view> screens() const;
    /// Called once as the campaign is made, in registration order: the place where it registers the
    /// services it provides. `host` outlives it.
    virtual void attach(campaign& host) { host_ = &host; }

protected:
    /// The campaign it belongs to (null before `attach`).
    campaign* host_ = nullptr;
};

/// The subsystems of a campaign, in the order they were registered.
class subsystem_registry {
public:
    /// Registers `part` after those already there. Returns it.
    template <class T> T& add(std::unique_ptr<T> part) {
        T& made = *part;
        parts_.push_back(std::move(part));
        return made;
    }
    /// The subsystem called `name` (null if there is none, or the game leaves it out).
    campaign_subsystem* find(std::string_view name) const;
    /// Leaves out every subsystem whose name is not in `names`: they are no longer found, listed or
    /// counted, and are kept as inert records (see `get`). A name no subsystem has is ignored.
    void keep_only(const std::vector<std::string>& names);
    /// Whether the game leaves the subsystem called `name` out.
    bool is_left_out(std::string_view name) const { return left_out(name) != nullptr; }
    /// The names of the subsystems the game leaves out, in registration order.
    std::vector<std::string_view> left_out_names() const;
    /// The subsystem of type `T`, which must have been registered; found by its `subsystem_name`.
    /// A subsystem the game leaves out is still answered, as an inert record: it holds the state
    /// the others' services read (nothing traded, no journey, no cockpit shown) and nothing ever
    /// changes it.
    template <class T> T& get() const {
        if (auto* const part = find(T::subsystem_name))
            return static_cast<T&>(*part);
        return static_cast<T&>(*left_out(T::subsystem_name));
    }
    /// Their names, in registration order.
    std::vector<std::string_view> names() const;
    std::size_t size() const { return parts_.size(); }
    campaign_subsystem& at(std::size_t index) const { return *parts_.at(index); }
    /// Attaches each to `host`, in order (those left out too, so that their records answer).
    void attach_all(campaign& host);
    /// Names of the subsystems something in the registry needs and which is not in it, as
    /// "<name> needs <missing>" lines; empty when every need is met.
    std::vector<std::string> unmet_needs() const;

private:
    /// The inert record of a subsystem left out (null if it is not left out).
    campaign_subsystem* left_out(std::string_view name) const;

    std::vector<std::unique_ptr<campaign_subsystem>> parts_;
    std::vector<std::unique_ptr<campaign_subsystem>> left_out_; ///< those the game leaves out
};

/// The subsystem that owns catalogue screen `screen` (`subsystem_names::campaign_core` when none does;
/// empty when it is not a screen of the catalogue).
std::string_view owner_of_screen(std::string_view screen);

/// Every catalogue screen the program makes, each with the name of its owner: the table the
/// catalogue's names and the subsystems' own lists are checked against.
const std::vector<std::pair<std::string_view, std::string_view>>& screen_owners();

} // namespace starspeed::games::common
