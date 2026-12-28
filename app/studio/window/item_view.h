#pragma once
// The window's Items workspace: everything the game trades in, each item in every place the pack
// has it, what is still to be done for it, its prices, and items added and removed. Every change is
// one of the `item.` commands, and so one step of the history.

#include "studio/core/held_game.h"
#include "studio/core/trade_page.h"
#include "studio/window/item_parts.h"

#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

class app;
struct studio_session;

/// A new item as the box below the list has it.
struct typed_item {
    std::string name{}, kind = "carried", like{}, words{}, picture{};
    std::string outline{}; ///< of its plain picture (empty: by its sockets, or the usual one)
    nlohmann::ordered_json sockets{}; ///< of a part (null: not said)
};

class item_view {
public:
    item_view(app& owner, studio_session& on) : owner_(owner), on_(on) {}

    /// Reads the pack again and shows the item `name`: its id or its name (empty: the one it
    /// showed). What was being typed is dropped.
    void open(const std::string& name);
    void frame();
    /// Puts the panels in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);

    /// The item shown, by its id, and what the player calls it (empty: none is).
    std::string item() const;
    std::string shown_name() const;

    // ---- for tests -----------------------------------------------------------------------------
    /// Where the row of an item was last drawn in the list.
    std::optional<ImVec2> row_place(const std::string& item) const;
    /// Where a field was last drawn: `name`, `words`, `picture`, `in_new_game`, `new_add`, or a
    /// price, as `sells vellid`.
    std::optional<ImVec2> field_place(const std::string& field) const;
    /// Sets one value of the item shown, as its field does.
    bool set(const std::string& value, nlohmann::ordered_json now);
    /// Runs a command that changes the pack and reads the pack again. Its answer is kept, to be
    /// told in the panel What changed; a refusal for the sake of saved games is asked about.
    bool change(const std::string& command, const nlohmann::ordered_json& args);
    /// Adds an item, as the box below the list does.
    bool add(const typed_item& one);
    /// Types into the box below the list, and has it brought into sight.
    void type_new(typed_item one);
    /// Looks for what mentions the item, as the button for it does, and takes it out.
    void ask_removal();
    const nlohmann::ordered_json& mentions() const { return mentions_; }
    bool remove(bool checked);
    /// Whether it is asked if a change that breaks saved games is to be made, and the answer.
    bool asking() const { return question_.has_value(); }
    void answer(bool make_it);

private:
    using json = nlohmann::ordered_json;

    void read();
    void read_item();
    const json* shown() const { return at_ < all_.size() ? &all_[at_] : nullptr; }
    std::string name_of(const std::string& id) const;
    void choose(std::size_t at);
    void list_panel();
    void new_item();
    /// A choice among the items `of` takes, each with its picture; true where `now` is another.
    /// `none_is_plain`: no item is the plain picture, and is shown with it.
    template <typename Of>
    bool item_choice(const char* id, std::string& now, const std::string& none, bool may_be_none,
                     Of&& of, bool none_is_plain = false);
    void item_panel();
    void prices();
    void form_panel();
    void changes_panel();
    void mentions_panel();

    app& owner_;
    studio_session& on_;

    std::optional<held_game> game_;
    std::string trouble_;
    std::vector<json> all_; ///< the items, as `item.list` tells them
    std::size_t at_ = 0;
    json shown_; ///< the item shown, as `item.show` tells it
    int reads_ = 0;
    /// Counts the times the pack was read for another reason than a change made here, so that
    /// nothing goes on being typed in.
    int opened_ = 0;
    bool first_ = true;  ///< not drawn yet
    std::string listed_; ///< the item the list last brought into sight
    std::map<std::string, ImVec2> rows_, places_;
    trade_page trade_; ///< the pack's trading page
    plain_outlines outlines_;
    trade_pictures pictures_;
    typed_item new_;
    socket_boxes new_sockets_;
    bool show_new_ = false;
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
