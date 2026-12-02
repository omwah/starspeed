#pragma once
#include "content/content.h"
#include "core/error.h"
#include "games/common/campaign/campaign.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/screens/cockpit_menu.h"
#include "games/common/space3d/trig.h"
#include "games/common/supply/content_source.h"
#include "games/common/ui/screen.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::hyperspeed {

/// Hyperspeed's own screens: its opening (the logos, the title's animation, the briefing and the
/// credits), its menus and its ship viewer. The cluster and the fights they lead to are the
/// campaign's.
class front_screens {
public:
    /// Reads the screens' data from `files` (which must hold a supported Hyperspeed release).
    /// `campaign` is the one the menus lead into (null when this copy lacks what it needs; the
    /// menus then offer no game); it goes back to the first menu of these screens, which must
    /// therefore live as long as it is played.
    static core::result<std::unique_ptr<front_screens>> load(const vfs::vfs& files,
                                                             common::campaign* campaign);

    const content::font& font() const { return font_; }
    /// The campaign the menus lead into (null when there is none).
    common::campaign* engine() const { return campaign_; }

    /// What the game stops at when the opening is over (the real title is not done).
    std::unique_ptr<ui::screen> make_title_screen();
    /// The opening in its order: the logos, the title's animation, then the briefing and its
    /// credits. A key during the logos ends them, one during the title's animation ends the whole
    /// opening.
    std::unique_ptr<ui::screen> make_opening();
    /// The first part of the opening: the logos. Null if the pictures are not there.
    std::unique_ptr<ui::screen> make_intro();
    /// The part after the logos: the title's animation. Null if its file is not there.
    std::unique_ptr<ui::screen> make_title_animation();
    /// The part after that: the briefing. Null if its files are not there.
    std::unique_ptr<ui::screen> make_briefing();
    /// The part after that, in the docking bay's cockpit: the five pages of credits. Null if the
    /// cockpit's files are not there.
    std::unique_ptr<ui::screen> make_credits();
    /// The first menu of the game, in the same cockpit. Its choices
    /// lead nowhere yet. Null if the cockpit's files are not there.
    std::unique_ptr<ui::screen> make_options_menu();
    /// The choice of an alien for a practice fight (the menu's third choice; each choice leads to
    /// the fight). Null if the fight's data is not there.
    std::unique_ptr<ui::screen> make_alien_menu();
    std::unique_ptr<ui::screen> make_cluster_menu();
    /// The viewer of the player's ships (the menu's last choice). Null if the models are not there.
    std::unique_ptr<ui::screen> make_ship_view();

private:
    front_screens() = default;

    std::unique_ptr<const supply::content_source> own_content_; ///< without a campaign
    const supply::content_source* content_ = nullptr;
    common::campaign* campaign_ = nullptr; ///< (not owned)
    content::font font_;
    std::vector<std::string> logos_;              ///< the pictures the game opens with
    std::string title_animation_;                 ///< the animation file that follows them
    std::string briefing_animation_;              ///< the one after that (the officer who walks in)
    std::string briefing_text_;                   ///< the file of what the commander says
    std::string briefing_font_file_;              ///< the file of fonts the text is set in
    std::string briefing_colours_;                ///< the name of the briefing's colours
    std::string end_colours_;                     ///< the name of the colours it ends with
    std::string walk_animation_, drop_animation_; ///< the animations after it
    /// The ship pages: the sets' model files (named as the program names them) and what they show.
    struct ship_plan {
        std::string file;
        std::vector<int> order;
        std::vector<int> distances;
    };
    std::vector<ship_plan> ship_plans_;
    std::shared_ptr<const space3d::trig> trig_;
    // The cockpit the credits and the menu are drawn in.
    bool menu_assets(screens::cockpit_menu_screen::assets& a);
    std::string cockpit_name_;
    flight::starfield::tables star_tables_;
    std::vector<screens::combat_screen::assets::light_rect> lights_;
    std::array<int, 6> glow_shades_{};
    flight::palette_blink::tables blink_tables_;
    combat::ship_systems new_ship_;
    combat::original_ship_model new_model_; ///< the same ship, as the cockpit's lights ask for it
    std::vector<std::vector<std::string>>
        pages_; ///< the words of the credits' pages, then the menu's
    std::shared_ptr<const content::image> cockpit_;
    std::optional<content::palette> ship_palette_;
};

/// The pages around a journey, going back to the first menu of these screens. `screens` gives them
/// for the campaign asking (null: the pages underneath answer).
std::unique_ptr<hooks::port_pages>
make_port_pages(std::unique_ptr<hooks::port_pages> next,
                std::function<front_screens*(hooks::campaign_view&)> screens);

} // namespace starspeed::games::hyperspeed
