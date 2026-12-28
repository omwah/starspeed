#pragma once
// The window's Ships workspace: the player's ship, the craft it launches and the ships of the
// peoples it fights, each with its model and a form, all of them compared, the peoples' fleets
// placed by the pointer, and a fight tried in the game. Every change is one of the `ship.`,
// `craft.` and `fleet.` commands, and so one step of the history. What is shown is worked out from
// one reading of the game after each change (studio/core/ship_facts.h).

#include "studio/core/data_fields.h"
#include "studio/core/held_game.h"
#include "studio/core/ship_facts.h"

#include <SDL3/SDL.h>
#include <array>
#include <functional>
#include <imgui.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

class app;
class fight_feel;
class layout_view;
class resource_viewer;
struct layout_ring;
struct studio_session;

class ship_view {
public:
    /// The panels in the middle, one over the other.
    enum class tab { model, compare, fleets, phases, feel, kept };

    ship_view(app& owner, studio_session& on, SDL_Renderer* renderer);
    ~ship_view();
    ship_view(const ship_view&) = delete;
    ship_view& operator=(const ship_view&) = delete;

    /// Reads the pack again and shows the ship `name` (see `app::open_ships`). What was being
    /// typed, dragged or chosen is dropped.
    void open(const std::string& name);
    /// Brings a panel of the middle to the front.
    void show(tab which) { show_next_ = which; }
    void frame();
    /// Puts the panels in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    /// Has the models loaded again (the pack's files have changed).
    void forget_layout();

    /// The ship shown, as `open` takes it.
    std::string ship() const;
    /// What it is called.
    std::string shown_name() const;
    /// Whether the fleets are what the middle shows.
    bool showing_fleet() const { return fleet_seen_; }
    /// The key of the words the bar at the foot has while nothing else is told there.
    const char* hint() const;
    /// Whether the ship shown or one of its weapons is drawn as the resource `id`.
    bool has_model(const std::string& id) const;

    /// Starts the fight chosen in the panel Try a fight, on a copy of the pack; with `set`, by the
    /// numbers of that kept set.
    void try_it(const std::string& set = {});
    /// Why it cannot be started now, in a sentence (empty: it can).
    std::string why_not_tried() const;
    /// Chooses what `try_it` fights: a practice fight, or the encounter `encounter`.
    void choose_fight(const std::string& people, int size);
    void choose_fight(const std::string& encounter);

    // ---- for tests -----------------------------------------------------------------------------
    /// Where the row of a ship was last drawn in the list, or in the table that compares them.
    std::optional<ImVec2> row_place(const std::string& ship, bool compared = false) const;
    /// Where the field of a value was last drawn (none: it is not in sight).
    std::optional<ImVec2> field_place(const std::string& value) const;
    /// Why the behaviours, or some files of them, were not read (empty: all were).
    const std::string& behaviours_trouble() const { return behaviours_trouble_; }
    /// Why the ship shown cannot have the behaviour, as the list of them tells it (empty: it can).
    std::string why_not(const std::string& behaviour) const;
    layout_view& layout() { return *layout_; }
    fight_feel& feel() { return *feel_; }
    /// The fleet shown, from 0, and the ship chosen in it, from 1 (-1: none).
    std::size_t fleet() const { return fleet_; }
    int in_fleet() const { return in_fleet_; }
    void choose_in_fleet(int who) { in_fleet_ = who; }
    void show_fleet(std::size_t fleet);
    /// Sets one value of the ship shown, as its field does.
    bool set(const std::string& value, nlohmann::ordered_json now);
    /// Runs a command that changes the pack and reads the pack again. Its answer is kept, to be
    /// told in the panel What changed; a refusal for the sake of saved games is asked about.
    bool change(const std::string& command, const nlohmann::ordered_json& args);
    /// Gives the ship shown another behaviour, or its own one another value (null: the usual), as
    /// the form does.
    bool behave(const std::string& behaviour, int version);
    bool set_behaviour_value(const std::string& value, nlohmann::ordered_json now);
    /// Makes a behaviour of phases, or a copy of `copy`, and shows it; `for_ship` gives it to the
    /// ship shown too.
    bool build_one(bool for_ship, const std::string& copy = {});
    /// The behaviour of phases that is shown, by its name in the file (empty: none), and another.
    const std::string& built() const { return built_; }
    void show_built(const std::string& name);
    /// Runs one of the commands that change the behaviour of phases shown.
    bool change_built(const std::string& command, nlohmann::ordered_json args);
    /// Fits `part` (null: none) in a socket of a new game's ship, as the choice for it does.
    bool fit(const std::string& bay, std::size_t socket, nlohmann::ordered_json part);
    /// Makes a move of a fleet's ships by the arrow keys, which is held until the keys rest, a
    /// change at once: before the pack is saved, closed or changed otherwise.
    void put_waiting() { put_moved(); }
    /// Whether it is asked if a change that breaks saved games is to be made, and the answer.
    bool asking() const { return question_.has_value(); }
    void answer(bool make_it);

private:
    using json = nlohmann::ordered_json;
    enum class of { player, craft, people };
    /// A row of the list.
    struct entry {
        of what = of::player;
        std::string people, name; ///< a people that has no ships to change has no name
        std::string words, why;   ///< why it cannot be changed (empty: it can)
        std::string key() const;
        friend bool operator==(const entry& a, const entry& b) { return a.key() == b.key(); }
    };
    struct form_field {
        std::string group;
        named_value value;
        std::optional<data_field> field;
        std::string why; ///< why it cannot be changed (empty: it can)
    };

    // ship_view.cpp
    void read();
    void read_fields();
    const entry* shown() const { return at_ < all_.size() ? &all_[at_] : nullptr; }
    void choose(std::size_t at);
    /// Drops what was being typed, dragged or chosen for the ship shown.
    void let_go();
    /// Says that something else changed what a change was made from, and shows it as it is now.
    void changed_elsewhere();
    void list_panel();
    void compare_panel();
    void model_panel();
    void changes_panel();
    void try_panel();
    void saves_question();
    ImU32 ink_of(const entry& one) const;
    /// Under which heading of the list it is: the player, the craft, or its people.
    std::string whose(const entry& one) const;
    /// The row of `ships_compared` that tells of the ship (null: none does).
    const json* compared(const entry& one) const;
    /// The model `number` of the list `set`, as the Browser calls it (empty: there is none).
    std::string model_id(const std::string& set, int number) const;
    /// The names of a list of models, read from the pack once until the pack is read again.
    using meshes = std::vector<std::pair<std::string, int>>;
    const meshes& meshes_of(const std::string& set) const;
    std::string model_of(const entry& one) const;

    // ship_form.cpp
    void form_panel();
    void in_a_fight();
    void sockets();
    void fields();
    /// One value: what it is, what it may be and what it means. True where the pack was changed.
    bool field(const form_field& one);
    std::optional<int> flown_as(const named_value& value) const;
    bool model_field(const form_field& one);

    // ship_behaviour.cpp
    /// How the ship shown behaves in a fight: which behaviour it has, and its values. True where
    /// the pack was changed.
    bool behaviour_group();
    bool behaviour_choice(const json& ship);
    /// Its name, with the version where that is not the only one.
    std::string behaviour_words(const json& each) const;
    /// Why the ship shown cannot have a behaviour (`can` of `read_behaviours`), in the form's
    /// words.
    std::string why_barred(const json& each, const std::string& title) const;
    /// The distances the behaviour of a kind of ship goes by, round the player's ship.
    std::vector<layout_ring> rings_of(const std::string& people, const std::string& kind) const;

    // ship_phases.cpp
    /// A change that a panel was asked for, to be made once it is drawn.
    using asked_for = std::optional<std::function<void()>>;
    void read_built();
    void phases_panel();
    asked_for built_bar(const std::string& of_ship);
    asked_for built_form();
    void phase_row(const json& phases, const json& always);
    asked_for phase_card(const json& phases, std::size_t index);
    asked_for ends_rows(const json& ends, const json& phases, std::optional<std::size_t> phase);
    /// The behaviour of phases that the ship shown has (empty: it has none).
    std::string built_of_ship() const;
    /// Whether the ship shown is flown by a behaviour, and so can be given one.
    bool may_be_given_one() const;
    /// A distance in `units` as the ship shown flies it; what has another unit stays.
    int flown_distance(const std::string& unit, int value) const;

    // ship_fleet.cpp
    void fleet_panel();
    void fleet_bar();
    void fleet_form();
    /// False where there was a move to put and it could not be.
    bool put_moved();
    /// The ships of the fleet shown, as `fleet.show` tells them (none: an empty list).
    json fleet_ships() const;
    /// The same as the file is to have it.
    json plain_fleet() const;
    const json* people_shown() const;
    int pace() const;
    /// A place as the file has it, from one as it is flown.
    std::array<int, 3> written(const std::array<long long, 3>& flown) const;
    bool in_a_fleet(const std::array<long long, 3>& at) const;
    bool put_fleet(json ships, std::size_t fleet);
    void add_ship(const std::array<int, 3>& at);
    void remove_ships(const std::vector<int>& who);
    bool move_ships(const std::vector<int>& who, const std::array<int, 3>& by);
    void turn_ship(int who, const char* which, int angle);

    app& owner_;
    studio_session& on_;
    SDL_Renderer* renderer_;

    std::optional<held_game> game_;
    std::string trouble_;
    mutable std::map<std::string, meshes> mesh_names_; ///< see `meshes_of`
    std::vector<entry> all_;
    std::size_t at_ = 0;
    json own_, craft_, compared_, peoples_; ///< as the commands tell them (null: refused)
    std::map<std::string, json> fleets_;    ///< by the people's name, as `fleet.show` tells them
    json behaviours_;                       ///< as `read_behaviours` tells them (null: refused)
    std::string behaviours_trouble_;        ///< why they, or some files of them, were not read
    std::vector<form_field> fields_;        ///< of the ship shown
    int reads_ = 0;                         ///< how often the pack was read
    /// Counts the times the pack was read for another reason than a change made here. The fields
    /// are named by it, so that none goes on being typed in or dragged after an undo.
    int opened_ = 0;
    std::optional<tab> show_next_;
    bool first_ = true;  ///< not drawn yet
    std::string listed_; ///< the ship the list last brought into sight
    std::map<std::pair<std::string, bool>, ImVec2> rows_;
    std::map<std::string, ImVec2> field_places_;
    json told_; ///< what the last change did
    bool show_changes_ = false;
    /// A change that waits for a yes, as saved games would no longer load.
    struct question {
        std::string command;
        json args;
        std::string lacks;
    };
    std::optional<question> question_;

    // the model
    std::unique_ptr<resource_viewer> viewer_;
    SDL_Texture* picture_ = nullptr;
    int picture_width_ = 0, picture_height_ = 0;
    std::string picture_of_, picture_trouble_;
    double yaw_ = 215, down_ = 22, away_ = 1;

    std::unique_ptr<fight_feel> feel_;

    // the fleets
    std::unique_ptr<layout_view> layout_;
    std::string models_; ///< which models the kinds of ship had when the layout was loaded
    std::string fleet_people_;
    std::size_t fleet_ = 0;
    int in_fleet_ = -1;
    std::string new_kind_;
    bool fleet_seen_ = false;

    // the behaviours made of phases
    json built_all_ = json::object(); ///< as the file has them
    std::string built_, built_seen_;  ///< the one shown, and the ship it was last shown for
    std::string open_phase_;          ///< the card to open and bring into sight

    // a fight to try
    bool try_encounter_ = false;
    std::string try_people_, try_name_;
    int try_size_ = 1;
    std::vector<std::string> encounters_;
};

} // namespace starspeed::studio
