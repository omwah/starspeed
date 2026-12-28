#pragma once
// The window's Sounds workspace: every sound the game asks for and every one `cues.json` has, with
// when each is heard, what plays then, and which are missing; a sound is heard, given another file,
// and made louder or softer. Every change is a `sound.set`, and so one step of the history.

#include "studio/core/sounds.h"
#include "studio/window/sound_player.h"

#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

class app;
struct resource;
struct studio_session;

class sound_view {
public:
    /// The panels in the middle, one over the other.
    enum class tab { heard, files };

    sound_view(app& owner, studio_session& on);

    /// Reads the pack again and shows the sound `name` (empty: the one it showed). Where `name` is
    /// a file of the pack that is no sound yet, the files are shown, with it among them.
    void open(const std::string& name);
    void show(tab which) { show_next_ = which; }
    void frame();
    /// Plays nothing more, as another workspace is shown.
    void hush() { player_.stop(); }
    /// Puts the panels in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);

    /// The sound shown (empty: none is).
    std::string sound() const { return chosen_; }

    // ---- for tests -----------------------------------------------------------------------------
    /// Where the row of a sound was last drawn in the list.
    std::optional<ImVec2> row_place(const std::string& name) const;
    /// Where the field of a value was last drawn, or the button of a file, as `use audio/a.wav`.
    std::optional<ImVec2> field_place(const std::string& value) const;
    /// Sets values of the sound shown, as its fields do.
    bool set(const nlohmann::ordered_json& values);
    /// Makes a sound nothing asks for yet, as the box below the list does.
    bool add(const std::string& name, const std::string& file);
    /// Shows only the sounds that are missing or have a file missing, or all.
    void only_missing(bool only) { only_missing_ = only; }
    /// How long what is heard of the sound shown is, in seconds (0: it is not ready).
    double seconds() const { return player_.seconds(heard_); }
    /// Of the file `path`, or of the sound shown (empty).
    void listen(const std::string& path);

private:
    using json = nlohmann::ordered_json;
    struct entry {
        std::string name, kind, title, group, state;
        bool optional = false;
    };
    struct sound_file_row {
        std::string path;
        std::vector<std::string> plays; ///< the sounds that play it
    };

    void read();
    void read_sound();
    void choose(const std::string& name, bool play);
    bool change(const nlohmann::ordered_json& args);
    const entry* shown() const;
    json value_of(const char* name) const;
    /// The file of the sound shown that is heard here (empty: none can be).
    std::string file_heard() const;
    void player(const std::string& path, bool as_the_sound, float height);
    void take_file(const resource& one);

    void list_panel();
    void new_sound();
    void heard_panel();
    void files_panel();
    void form_panel();
    void file_choice(const char* key, bool midi);
    void changes_panel();

    app& owner_;
    studio_session& on_;
    sound_player player_;

    std::string trouble_;
    std::map<std::string, pack_sound> known_;
    std::vector<entry> all_;
    std::vector<sound_file_row> files_;
    std::string chosen_;
    json shown_;        ///< the sound shown, as `sound.show` tells it
    std::string heard_; ///< what the player has: a file's path
    int opened_ = 0;    ///< counts the readings for another reason than a change made here
    bool only_missing_ = false;
    std::string find_, find_file_, new_name_, new_file_;
    std::optional<tab> show_next_;
    bool first_ = true, show_changes_ = false, files_in_sight_ = false;
    std::string listed_, listed_file_; ///< what the lists last brought into sight
    std::map<std::string, ImVec2> rows_, places_;
    json told_; ///< what the last change did
};

} // namespace starspeed::studio
