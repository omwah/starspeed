#pragma once
// The screen that plays a sequence, and what it and a menu page draw.

#include "content/content.h"
#include "games/common/sequence/sequence.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/screen.h"

#include <bitset>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::sequence {

/// Where a game's pictures come from, by name (null: there is none of that name).
using picture_source = std::function<std::shared_ptr<const content::image>(std::string_view)>;

/// Makes the screen of a 3D scene by its name (null where it cannot be: the error stream says why).
using scene3d_maker = std::function<std::unique_ptr<ui::screen>(std::string_view)>;
/// Makes the screen of a room by its name, entered by an entry (empty: none), with no arguments
/// (null where it cannot be: the error stream says why).
using room_maker =
    std::function<std::unique_ptr<ui::screen>(std::string_view name, std::string_view entry)>;

/// A picture or words on a page.
struct page_item {
    std::shared_ptr<const content::image> picture; ///< (null: the item is words)
    bool colours = true;                           ///< whether a picture's colours are put up
    std::string words;
    int x = 0, y = 0;
    int colour = 250; ///< as a layout holds one (ui/colour_places.h)
    align place = align::left;
};

/// Draws an item in `ctx`'s font (a picture's colours first, when it brings them).
void draw_item(ui::screen_context& ctx, const page_item& item);

/// Plays a sequence. Its steps run, as many as take no time, at each tick; a wait holds what is
/// shown, a step that asks for a key waits for one (a key or pad button, or a click; one press
/// answers one step). Backing out (Escape) ends it at any step. A 3D scene's step plays the scene
/// over it, and it goes on as the scene ends. When the steps are over the screen goes, and the one
/// under it is back.
class sequence_screen final : public ui::screen {
public:
    /// `name` is what the screen reports; `pictures` gives the pictures the steps name, `scenes`
    /// the 3D scenes (none: a 3D scene's step plays nothing) and `rooms` the rooms (none: a
    /// room's step enters nothing).
    sequence_screen(std::string name, sequence steps, picture_source pictures,
                    scene3d_maker scenes = {}, room_maker rooms = {});

    std::string_view name() const override { return name_; }
    core::layout_space layout() const override { return steps_.space; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    /// Whether the steps are over.
    bool finished() const { return at_ >= steps_.steps.size(); }
    /// What is shown now, oldest first.
    const std::vector<page_item>& shown() const { return shown_; }
    /// The most pictures and words shown at once: past it, the oldest goes.
    static constexpr std::size_t most_shown = 4096;

private:
    /// Shows `item` over what is shown.
    void show(page_item item);

    /// The most steps that run in one tick (so that a loop with no wait in it cannot hold the
    /// program).
    static constexpr int steps_a_tick = 1000;

    std::string name_;
    sequence steps_;
    picture_source pictures_;
    scene3d_maker scenes_;
    room_maker rooms_;
    std::map<std::string, std::shared_ptr<const content::image>, std::less<>> loaded_;
    std::size_t at_ = 0; ///< the step running
    int held_ = -1;      ///< ticks left of the wait running (-1: none has started)
    std::vector<page_item> shown_;
    int background_ = 0;
    std::map<const content::image*, std::bitset<256>> used_; ///< the entries each picture names
    /// A picture in full colour as a display of 256 colours shows it: in the nearest of `of`.
    struct in_entries {
        content::palette of;
        std::shared_ptr<const content::image> picture;
    };
    std::map<const content::image*, in_entries> nearest_;
    ui::kept_places places_;
    /// The palette without the words' own colours, once there were any: what the screen came up
    /// on, and what each picture shown since has put in it.
    std::optional<content::palette> found_palette_;
};

} // namespace starspeed::games::sequence
