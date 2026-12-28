#pragma once
// The window's Parts workspace: what each part of the player's ship does, by how many are fitted,
// which sockets take it, its values, who uses it, and parts added, renamed and removed. Every
// change is one of the `part.` commands or `ship.fit`, and so one step of the history. What is
// shown is worked out from one reading of the game after each change (studio/core/part_facts.h).

#include "studio/core/data_fields.h"
#include "studio/core/held_game.h"
#include "studio/core/part_facts.h"
#include "studio/core/trade_page.h"
#include "studio/window/item_parts.h"

#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

class app;
struct studio_session;

class part_view {
public:
    /// The panels in the middle, one over the other.
    enum class tab { does, sockets };

    part_view(app& owner, studio_session& on) : owner_(owner), on_(on) {}
    ~part_view();
    part_view(const part_view&) = delete;
    part_view& operator=(const part_view&) = delete;

    /// Reads the pack again and shows the part `name`: its id or its name (empty: the one it
    /// showed). What was being typed is dropped.
    void open(const std::string& name);
    /// Brings a panel of the middle to the front.
    void show(tab which) { show_next_ = which; }
    void frame();
    /// Puts the panels in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);

    /// The part shown, by its id, and what the player calls it (empty: none is).
    std::string part() const;
    std::string shown_name() const;

    // ---- for tests -----------------------------------------------------------------------------
    /// Where the row of a part was last drawn in the list.
    std::optional<ImVec2> row_place(const std::string& part) const;
    /// Where the field of a value was last drawn, or the box of a socket, as `cells 4`.
    std::optional<ImVec2> field_place(const std::string& value) const;
    /// Sets one value of the part shown, as its field does.
    bool set(const std::string& value, nlohmann::ordered_json now);
    /// Has the socket `socket` (from 0) of the bay take the part shown, or not, as its box does.
    bool take(const std::string& bay, std::size_t socket, bool takes);
    /// Fits `part` (null: none) in a socket of a new game's ship.
    bool fit(const std::string& bay, std::size_t socket, nlohmann::ordered_json part);
    /// Runs a command that changes the pack and reads the pack again. Its answer is kept, to be
    /// told in the panel What changed; a refusal for the sake of saved games is asked about.
    bool change(const std::string& command, const nlohmann::ordered_json& args);
    /// Adds a part, as the box below the list does: `words` is what the trade page says of it, and
    /// `picture` the item whose picture it has there (empty: not said). `sockets` are those it
    /// goes in, by the bays (null: those of `like`), and `outline` is that of its plain picture
    /// (empty: by the sockets).
    bool add(const std::string& name, const std::string& like, const std::string& words = {},
             const std::string& picture = {}, const nlohmann::ordered_json& sockets = {},
             const std::string& outline = {});
    /// Gives the part shown another outline of the plain picture.
    bool set_outline(const std::string& outline);
    /// Types into the box below the list, and has it brought into sight.
    void type_new(const std::string& name, const std::string& like, const std::string& words,
                  const std::string& picture);
    /// Looks for what mentions the part, as the button for it does, and takes it out.
    void ask_removal();
    const nlohmann::ordered_json& mentions() const { return mentions_; }
    bool remove(bool checked);
    /// Whether it is asked if a change that breaks saved games is to be made, and the answer.
    bool asking() const { return question_.has_value(); }
    void answer(bool make_it);

private:
    using json = nlohmann::ordered_json;
    struct entry {
        std::string id, name, bays; ///< `bays`: whose sockets take it, in words
    };
    struct form_field {
        grouped_value value;
        data_field field;
        std::string why; ///< why it cannot be changed (empty: it can)
        std::optional<int> flies;
    };

    // part_view.cpp
    void read();
    void read_part();
    const entry* shown() const { return at_ < all_.size() ? &all_[at_] : nullptr; }
    std::string name_of(const std::string& id) const;
    std::string names_of(const json& ids) const;
    void choose(std::size_t at);
    /// Whether the sockets are still as they are shown: a change writes a whole bay, and what
    /// something else changed in it since stays. Else it says so and shows them as they are now.
    bool sockets_as_shown();
    void list_panel();
    void new_part();
    void new_on_trade_page();
    /// The trade page's picture of the item, `side` across, at the cursor.
    void item_picture(int item, float side);
    void outline_field();
    void changes_panel();
    void mentions_panel();
    void saves_question();

    // part_form.cpp
    void does_panel();
    void results_table();
    void extras();
    void sockets_panel();
    void form_panel();
    void fields();
    void uses();

    app& owner_;
    studio_session& on_;

    std::optional<held_game> game_;
    std::string trouble_;
    std::vector<entry> all_;
    std::size_t at_ = 0;
    json shown_; ///< the part shown, as `part.show` tells it
    std::vector<form_field> fields_;
    int reads_ = 0; ///< how often the pack was read
    /// Counts the times the pack was read for another reason than a change made here (see
    /// `value_field`).
    int opened_ = 0;
    std::optional<tab> show_next_;
    bool first_ = true;  ///< not drawn yet
    std::string listed_; ///< the part the list last brought into sight
    std::map<std::string, ImVec2> rows_, places_;
    /// The count and the percent of a bonus whose box was cleared, by the part and the bonus.
    std::map<std::string, json> kept_extras_;
    std::string new_name_, new_like_, new_words_, new_picture_;
    std::string new_outline_; ///< empty: by the sockets
    plain_outlines outlines_;
    std::string outline_; ///< that of the part shown (empty: it has pictures of its own)
    socket_boxes new_sockets_;
    bool show_new_ = false;
    trade_page trade_; ///< the pack's trading page
    trade_pictures pictures_;
    json told_; ///< what the last change did
    json mentions_;
    bool show_changes_ = false, show_mentions_ = false, mentions_checked_ = false;
    /// A change that waits for a yes, as saved games would no longer load.
    struct question {
        std::string command;
        json args;
        std::string lacks;
    };
    std::optional<question> question_;
};

} // namespace starspeed::studio
