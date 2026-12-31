#pragma once
// A form while it is up (mod_page.h): what the script last described of it, the values the player
// has given what the script says no value of, and the controls laid out from both. Each time the
// script describes the page anew, the controls keep the focus, what is typed or held and where
// they are scrolled, by the items' ids (form_json.h).

#include "core/error.h"
#include "games/common/screens/form_json.h"
#include "games/common/screens/mod_page.h"
#include "games/common/screens/page_draw.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/screen.h"

#include <map>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

class form_view {
public:
    explicit form_view(form_sources from) : from_(std::move(from)) {}

    /// Takes what the script describes. What is wrong with it is an error, and nothing changes.
    core::result<void> show(const nlohmann::json& form);

    const form_look& look() const { return look_; }
    const form_item& items() const { return items_; }
    const ui::control_set& controls() const { return set_; }
    /// The item kept by that id (an item with none of its own is `button:Done`), or null.
    const form_item* find(std::string_view id) const;

    /// What the player asks in a tick.
    struct asked {
        bool back = false;
        /// What was worked: the items' functions, by their numbers, and what each is given.
        struct work {
            std::string id;
            int row = 0; ///< of a list, from 1
            form_value value;
            bool chosen = false; ///< (a button or a row, which sounds)
        };
        std::vector<work> worked;
    };
    asked handle(ui::screen_context& ctx);
    /// Lays the page out as it now is, at the end of every tick that may have changed it.
    void settle(ui::screen_context& ctx);
    /// Does what the player did: the page keeps the value, and the number of the function to run is
    /// given back (-1: there is none), or nothing where the item is not there to be worked now.
    std::optional<int> take(const asked::work& work);
    /// Whether the script keeps the player on the page: Escape is for the Pause menu.
    bool held() const { return items_.hold; }
    /// Whether a text field is being typed in.
    bool typing() const { return set_.typing(); }
    void draw(ui::screen_context& ctx);

    /// What of the page reaches beyond the part of it the controls are laid out in: a sentence for
    /// each, with every tab on show in its turn (none: all fits).
    std::vector<std::string> beyond(const render::renderer& r, const content::font& font) const;

private:
    void lay_out(ui::screen_context& ctx);

    form_sources from_;
    std::string look_of_; ///< the keys `look_` was read from
    form_look look_;
    std::bitset<256> item_entries_; ///< what the items' pictures and words were drawn in so far
    form_item items_;
    /// What the player gave the items whose value the script does not say, by their ids.
    struct kept {
        int value = 0;
        std::string typed;
    };
    std::map<std::string, kept, std::less<>> kept_;
    kept_pictures pictures_; ///< those in full colour, at the size they are drawn
    ui::control_set set_;
    bool changed_ = true; ///< it is to be laid out again
    bool stir_ = false;   ///< the tick has input, which may move what is shown
    bool stirred_ = true; ///< and the one before it had, which may still move it
};

} // namespace starspeed::games::screens
