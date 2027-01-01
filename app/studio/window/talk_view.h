#pragma once
// The Talk workspace: the pack's conversations, a graph of the one chosen, its lines as running
// text, the values to try it with, a preview by the game and the inspector of the state chosen.
// Every change goes through the `talk.` commands.

#include "studio/core/talk.h"
#include "studio/window/app.h"
#include "studio/window/talk_stage.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

class talk_view {
public:
    explicit talk_view(app& in) : app_(in) {}
    ~talk_view();
    talk_view(const talk_view&) = delete;
    talk_view& operator=(const talk_view&) = delete;

    /// Reads the pack's conversations and the one chosen again, and draws the preview afresh.
    void reload();
    /// Chooses the conversation and, if wanted, a state of it.
    void open(const std::string& name, const std::string& state = {});
    /// The conversation shown (empty: none).
    const std::string& name() const { return name_; }
    /// The panels of the workspace.
    void frame();
    /// Puts them in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    const std::string& chosen() const { return name_; }
    /// Why the game cannot play the conversation shown as it is saved, with the values set (empty:
    /// it can).
    const std::string& why_not_played() const;
    /// Starts the game in the conversation shown, from its opening, with the values set.
    void play_in_game();

private:
    void browser();
    /// The form that makes a conversation.
    void new_talk();
    /// Who the conversation chosen is with, and its entries in the pack's list.
    void entry_fields();
    /// The scene that shows who the talk is with, where it is a sprite or a 3D model or may be one:
    /// the change asked for (`talk.set_look`'s values; null: none).
    json look_fields();
    /// A list of the expressions of the model that shows it, `now` chosen: the one picked (empty:
    /// its own).
    std::optional<std::string> look_combo(const char* id, const std::string& now) const;
    void graph();
    void lines();
    void preview();
    void inspector();
    void select(const std::string& state);
    /// Runs a `talk.` command on the conversation chosen, and reads it again.
    bool change(const std::string& command, json args);
    /// Plays one offer of the state shown: the state led to is chosen, with the values it leaves.
    void take(int pick);
    const json* state(const std::string& name) const;
    void refresh_picture();
    void watch_files();
    /// A text field that keeps what is typed until it is left; true once, with `text` as typed.
    bool field(const char* id, std::string& text, bool many_lines = false);

    app& app_;
    bool read_ = false;
    json talks_ = json::array();
    std::string name_, state_;
    std::optional<talk::conversation> talk_;
    std::string trouble_;
    json shown_ = json::object();  ///< what `talk.show` says
    json warnings_ = json::array();
    json played_ = json::object(); ///< the state chosen, played with the values set
    std::map<std::string, std::vector<std::string>> captions_;
    std::map<std::string, std::string> values_; ///< set by hand, as typed (empty: not set)
    std::string find_;
    std::string editing_id_, editing_;
    std::string new_name_, new_words_, new_speaker_;

    // the graph
    std::map<std::string, ImVec2> boxes_;
    ImVec2 scroll_{24, 24};
    std::string dragged_;
    bool frame_state_ = false; ///< the graph is moved to show the state chosen

    // the preview
    std::unique_ptr<stage> stage_;
    std::string stage_trouble_;
    bool at_opening_ = false; ///< the state shown is the opening, and follows the values set
    std::optional<std::string> judged_; ///< the values `unplayable_` was found with
    std::string unplayable_; ///< why the game would not open the talk with the values set
    texture picture_;
    bool picture_stale_ = true;
    int caption_ = -1;
    talk_shown showing_;

    std::chrono::steady_clock::time_point watched_;
    std::optional<std::filesystem::file_time_type> graph_time_, words_time_;

    json values() const;
    /// Chooses the state the conversation opens at with the values set (none: it ends at once).
    void to_opening();
    /// Asks the game whether it would open the conversation with the values set, where that is not
    /// known. False where the game cannot be loaded.
    bool judge();
    std::string given() const; ///< the values set, as the game is given them (empty: none)
    void play();
};

} // namespace starspeed::studio
