#pragma once
#include "games/common/dialog/colour_run.h"
#include "games/common/dialog/dialog.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/ids.h"
#include "games/common/hooks/screen_catalog.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// The variable that is 1 while a conversation is with a fleet hailed on a journey (the ship is at
/// no system): the campaign sets it before the talk opens and clears it when it ends.
inline constexpr const char* journey_meeting_variable = "talk.on_journey";

/// One action a conversation graph asks for.
struct talk_call {
    species_number species = no_species; ///< who is spoken to
    std::string name;                    ///< the action's name, before the first ':'
    std::string arg;                     ///< what follows it, or empty
    variable_map* vars = nullptr; ///< the conversation's variables (the world's), for the call only
    /// For an action that changes what the ship carries, which a talk also holds as variables:
    /// called with true before the change (the variables go into the ship) and with false after it
    /// (they are read afresh).
    std::function<void(bool before_change)> exchange_ship;
};

/// What an action did.
struct talk_result {
    bool handled = false; ///< false: no layer knows the action, and it does nothing
    /// A screen the conversation hands over to, by name, or empty: `trade`,
    /// `trade_special:<table>`, `ending`, or any other name of the campaign's catalogue except
    /// `talk` (`follow_args` is what a catalogue screen is asked for; the species spoken to is
    /// given when it has no `species`. `trade`, `trade_special` and `ending` take no
    /// `follow_args`: the trade screen takes its table from the name and its species from the
    /// conversation). A name the campaign cannot make, or `talk`, is said on the error stream, and
    /// the conversation goes on.
    std::string follow_up;
    screen_args follow_args;
};

/// A line of a conversation whose answers a script gives.
struct answers_call {
    species_number species = no_species; ///< who is spoken to (`no_species`: one with a name)
    std::string name;  ///< the name the conversation belongs to, or empty where it is a species'
    std::string graph; ///< the conversation's name in the game's list of them
    std::string state; ///< the state whose list the line is in
    std::string asked; ///< the line's `from`, before the first ':'
    std::string arg;   ///< what follows it, or empty
};

/// The actions of the conversation graphs. The campaign asks the service; the common module
/// provides the originals', and a game or a mod wraps it for actions of its own. A layer must pass
/// the view it was given down unchanged: the originals' answers work on the campaign behind it. Not
/// settled yet.
class talk_actions {
public:
    virtual ~talk_actions() = default;

    virtual talk_result run(campaign_view& view, const talk_call& call) = 0;
    /// A conversation with a species is about to be shown: what its opening changes.
    virtual void opened(campaign_view& view, species_number species) = 0;
    /// What the "%s" of a node of this conversation stands for, or an empty function if no node has
    /// one that the species decides. Asked once, as the talk opens; the function may be asked for
    /// any node while the campaign lasts, and must not keep `view`.
    virtual std::function<std::string(int node)> insert(campaign_view& view,
                                                        species_number species) = 0;
    /// The value of a variable a conversation asks the world for, if this layer knows it.
    virtual bool world_input(campaign_view&, const std::string&, std::int64_t&) { return false; }
    /// The colours of the translator's picture as a talk with the species opens (none: unchanged).
    virtual std::vector<dialog::colour_run> recolour(campaign_view&, species_number) { return {}; }
    /// What a conversation reads of the ship and the world as variables, made afresh in `vars`: it
    /// is asked as a talk opens and before each choice is taken, so that a line's conditions are
    /// tested against what the ship holds now (the originals' answer does nothing).
    virtual void refresh(campaign_view& view, variable_map& vars) {
        (void)view;
        (void)vars;
    }
    /// The answers of a line that a script fills (`dialog::conv_state::line::from`), asked each
    /// time the lines of its state are made; none: no layer knows the name.
    virtual std::optional<std::vector<dialog::given_answer>> answers(campaign_view&,
                                                                     const answers_call&) {
        return std::nullopt;
    }
};

/// The base of a decorator: whatever is not overridden is asked of the rules underneath.
class talk_actions_forward : public talk_actions {
public:
    /// `next` must not be null.
    explicit talk_actions_forward(std::unique_ptr<talk_actions> next) : next_(std::move(next)) {}

    talk_result run(campaign_view& view, const talk_call& call) override {
        return next_->run(view, call);
    }
    void opened(campaign_view& view, species_number species) override {
        next_->opened(view, species);
    }
    std::function<std::string(int)> insert(campaign_view& view, species_number species) override {
        return next_->insert(view, species);
    }
    bool world_input(campaign_view& view, const std::string& name, std::int64_t& value) override {
        return next_->world_input(view, name, value);
    }
    std::vector<dialog::colour_run> recolour(campaign_view& view, species_number species) override {
        return next_->recolour(view, species);
    }
    void refresh(campaign_view& view, variable_map& vars) override { next_->refresh(view, vars); }
    std::optional<std::vector<dialog::given_answer>> answers(campaign_view& view,
                                                             const answers_call& call) override {
        return next_->answers(view, call);
    }

protected:
    /// The rules underneath.
    talk_actions& base() const { return *next_; }

private:
    std::unique_ptr<talk_actions> next_;
};

} // namespace starspeed::games::hooks
