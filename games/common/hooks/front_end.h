#pragma once
/// How a game starts: what the player asked for, and the screens that answer it. Each game's module
/// brings its own. Experimental.
#include "content/content.h"
#include "core/error.h"
#include "games/common/hooks/host_view.h"
#include "games/common/hooks/ids.h"
#include "games/common/ui/screen.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::hooks {

/// What the player asked for on the command line.
struct launch_request {
    enum class kind {
        play,           ///< the opening, the title and the menus
        practice_fight, ///< `--fight SPECIES[:LEVEL]`
        import_save,    ///< `--import-sav FILE`
        ending          ///< `--ending`
    };
    kind what = kind::play;
    bool intro = true;                   ///< whether the opening is shown first (for `play`)
    species_number species = no_species; ///< for practice_fight
    int level = 2;                       ///< for practice_fight
    bool approach = false;               ///< for practice_fight
    std::filesystem::path file;          ///< for import_save
};

class front_end {
public:
    virtual ~front_end() = default;
    /// Whether this copy of the game can be played; when not, `why` says what it lacks. Asked
    /// before anything else.
    virtual bool ready(host_view& host, std::string& why) = 0;
    /// The session's fonts: of most screens, and of the cockpit's small lettering (empty: the first
    /// serves).
    virtual const content::font& font(host_view& host) = 0;
    virtual const content::font& cockpit_font(host_view& host) = 0;
    /// The question asked before the program ends (what Alt-Q puts up).
    virtual std::unique_ptr<ui::screen> quit_prompt(host_view& host, bool holds_mouse) = 0;
    /// The screens to start with, bottom first.
    virtual core::result<std::vector<std::unique_ptr<ui::screen>>>
    start(host_view& host, const launch_request& request) = 0;
};

} // namespace starspeed::games::hooks
