#pragma once
// Two panels of the Ships workspace: how the fights feel (every number of rules/fight.json and
// rules/fight_world.json in groups), and sets of those numbers that are kept, compared, tried and
// used again. Changes are the commands `fight.set` and `fight.use`, made through the workspace, so
// that its panel What changed tells what they did.

#include "studio/core/feel_facts.h"
#include "studio/core/kept_sets.h"

#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

class app;
class ship_view;
struct studio_session;

class fight_feel {
public:
    fight_feel(app& owner, studio_session& on, ship_view& ships)
        : owner_(owner), on_(on), ships_(ships) {}

    /// The pack was read again. With `anew` it was not a change made here, and what was being
    /// typed or dragged is dropped.
    void read(bool anew);
    /// Draws both panels; `game` is the pack as it was read (null: it cannot be).
    void frame(const held_game* game, const std::string& trouble);
    /// Whether one of the two is what the middle of the workspace shows.
    bool seen() const { return seen_; }

    /// Keeps the numbers as they are now under `name`, in place of a set that has it.
    bool keep(const std::string& name);
    /// Gives the pack the numbers of the set chosen.
    bool use();
    bool forget();
    /// Chooses a set, and what it is compared with (empty: the pack as it is).
    void choose(const std::string& set, const std::string& with = {});

    // ---- for tests -----------------------------------------------------------------------------
    /// Where the field of a value was last drawn (none: it is not in sight).
    std::optional<ImVec2> field_place(const std::string& value) const;
    /// Shows only the values that `words` are found in.
    void look_for(const std::string& words) { find_ = words; }
    const std::string& chosen() const { return chosen_; }
    /// The answer of `fight.compare` that is shown (null: there is none).
    const nlohmann::ordered_json& compared() const { return compared_; }

private:
    using json = nlohmann::ordered_json;
    struct form_field {
        std::string group;
        named_value value;
        std::optional<data_field> field;
        std::optional<int> flies;
        std::string why;    ///< why it cannot be changed (empty: it can)
        std::string search; ///< what it is found by, in small letters
    };

    void feel_panel(const held_game* game, const std::string& trouble);
    void kept_panel(const held_game* game, const std::string& trouble);
    void read_fields(const held_game& game);
    void read_sets(const held_game& game);
    void read_comparison(const held_game& game);
    void keep_row();
    /// The list of the sets; true where another was chosen.
    void set_rows();
    void set_buttons();
    void comparison();
    const kept_set* set_named(const std::string& name) const;

    app& owner_;
    studio_session& on_;
    ship_view& ships_;

    bool seen_ = false;
    int opened_ = 0; ///< names the fields, so that none goes on being typed in after an undo
    std::string find_;
    bool stale_ = true; ///< the pack was read again since the fields were
    std::vector<form_field> fields_;
    std::vector<felt> felt_;
    std::vector<fight_trouble> care_;
    std::map<std::string, ImVec2> places_;

    std::string new_name_;
    bool sets_stale_ = true, compared_stale_ = true;
    double looked_at_ = 0; ///< when the sets were last read
    std::vector<kept_set> sets_;
    std::vector<std::size_t> differs_; ///< in how many values each differs from the pack
    std::vector<std::string> unread_;
    std::string chosen_, with_;
    bool forgets_ = false; ///< it is asked whether the set chosen is to go
    json compared_;
    std::string compare_trouble_;
};

} // namespace starspeed::studio
