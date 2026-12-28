#pragma once
// The window's Words workspace: every word of the pack that the player reads in one list, to look
// through, with where the game shows it, whether it fits, its copies and the days it says. A
// change is the command `words.set`, and so one step of the history. What is shown is worked out
// from one reading of the pack after each change (studio/core/game_words.h).

#include "studio/core/game_words.h"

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

class word_view {
public:
    /// Which words are listed.
    enum class which { all, too_long, days, wrong_days, differ };

    word_view(app& owner, studio_session& on) : owner_(owner), on_(on) {}
    word_view(const word_view&) = delete;
    word_view& operator=(const word_view&) = delete;

    /// Reads the pack again. `name` is a place of words to choose, else what is looked for (empty:
    /// as it was, `all`: every word). What was being typed is dropped.
    void open(const std::string& name);
    void frame();
    /// Puts the panels in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);

    /// The place of the words chosen (empty: none are).
    std::string place() const;

    /// Lists the words that have `text`, of the kind `kind` and of the file `file` (empty: of all).
    void look_for(const std::string& text, which kind = which::all, const std::string& file = {});
    /// Chooses the words at a place, which is brought into sight; everything is listed where they
    /// were not.
    void choose(const std::string& place);
    /// Changes the words chosen, as their field does.
    bool set(const std::string& text);
    /// Whether it is asked if a change that breaks saved games is to be made, and the answer.
    bool asking() const { return question_.has_value(); }
    void answer(bool make_it);

    // ---- for tests -----------------------------------------------------------------------------
    std::size_t listed() const { return rows_.size(); }
    const game_word* shown() const { return at_ < all_.size() ? &all_[at_] : nullptr; }
    /// Where a row was last drawn, the box of what is looked for (`find`) or the words' field
    /// (`words`).
    std::optional<ImVec2> row_place(const std::string& place) const;
    std::optional<ImVec2> field_place(const std::string& name) const;

private:
    using json = nlohmann::ordered_json;

    void read();
    /// Works out which words are listed.
    void list();
    bool change(const std::string& command, const json& args);
    void files_panel();
    void list_panel();
    void table();
    void inspector_panel();
    void field();
    void about();
    /// A place of the pack that can be pressed to go to its words.
    void link(const std::string& place, const std::string& words);
    void changes_panel();
    void saves_question();

    app& owner_;
    studio_session& on_;

    std::string trouble_;
    std::vector<game_word> all_;
    std::vector<std::pair<std::string, std::size_t>> files_; ///< each with how many words it has
    std::vector<std::size_t> rows_; ///< those listed, by their number in `all_`
    std::size_t at_ = 0;
    std::string find_, file_;
    which kind_ = which::all;
    std::string typed_, typed_for_; ///< what is in the field, and the place it is of
    bool typing_ = false;
    bool first_ = true, show_changes_ = false;
    int show_row_ = 0; ///< for how many frames more the row chosen is brought into sight
    std::map<std::string, ImVec2> places_, row_places_;
    std::string go_to_; ///< a place pressed in this frame
    json told_;         ///< what the last change did
    /// A change that waits for a yes, as saved games would no longer load.
    struct question {
        std::string command;
        json args;
        std::string lacks;
    };
    std::optional<question> question_;
};

} // namespace starspeed::studio
