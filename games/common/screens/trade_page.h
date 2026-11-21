#pragma once

#include "content/content.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/screen.h"
#include "render/renderer.h"

#include <array>
#include <functional>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The trading page of the original: a full screen with the player's items on the left, the race's on
/// the right, the table between them with the value bar under it, and the buttons below. This draws it
/// from the trade model; where each piece goes is the original's own (read from its tables).
class trade_page {
public:
    struct cut {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    };
    struct place {
        int x = 0, y = 0;
    };
    struct button {
        cut area;
        int number = 0;
    };
    struct assets {
        std::shared_ptr<const content::image> sheet;    ///< the sheet the pieces are cut from
        std::shared_ptr<const content::image> backdrop; ///< the page's picture
        content::palette palette;
        content::font label_font, button_font;
        std::vector<cut> item_cuts;    ///< where each picture is cut from the sheet
        std::vector<int> item_picture; ///< which picture each item has
        std::vector<button> buttons;
        std::vector<cut> left_slots, right_slots; ///< the lists' rows (corners)
        std::vector<place> offer_slots, request_slots;
        std::vector<place> left_resource_slots, right_resource_slots, offer_resource_slots,
            request_resource_slots;
        std::vector<int> marker_places; ///< where the value marker rests (13 places)
        std::vector<std::string> labels; ///< the buttons' words: two sets of six
        std::vector<std::string> resource_labels; ///< the resources page's four buttons
        std::string title, resource_title, count_format, price_format, resource_count_format;
        std::vector<std::string> item_names; ///< what is said of each item below the table
    };
    struct state {
        const trade::session* session = nullptr;
        std::string race_name;
        bool deals_in_resources = false; ///< the race has resources too (the page has another button)
        int left_offset = 0, right_offset = 0; ///< how far each list is scrolled
        int hovered_left = -1, hovered_right = -1; ///< the row the pointer is on, if any
        bool resources = false;                    ///< the resources page is up (the components page under it)
        int selected_button = -1;                  ///< the button marked (the keys move it)
        std::string caption;                       ///< what is said under the value bar
    };

    explicit trade_page(assets a);
    const assets& data() const { return assets_; }
    /// The page's palette (the picture's own colours over the game's).
    const content::palette& palette() const { return assets_.palette; }
    void draw(render::renderer& r, const state& s) const;

    /// The items the lists show, in order.
    static std::vector<int> left_items(const trade::session& s);
    static std::vector<int> right_items(const trade::session& s);

private:
    assets assets_;
    std::vector<content::image> pictures_;
    content::image button_, marker_, bar_;
    void draw_lists(render::renderer& r, const state& s) const;
    void draw_value_bar(render::renderer& r, const state& s, trade::category c) const;
    void draw_resources(render::renderer& r, const state& s) const;
    void draw_table(render::renderer& r, const state& s) const;
};

/// The trading page as a screen: the original's, played with the pointer (click an item to put it on the
/// table, a button to settle, clear or leave) or with the keys (the arrows pick an item, select puts it on
/// the table; accept, cancel and back do what the buttons do). The engine-room and value views of the
/// original are not here.
class original_trade_screen final : public ui::screen {
public:
    original_trade_screen(std::shared_ptr<const trade_page> page, std::string race,
                          const trade::price_row& prices, trade::ship_cargo& cargo,
                          std::function<void(const trade::deal&)> on_deal = nullptr);

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;
    const trade::session& session() const { return session_; }

private:
    int row_at(const std::vector<trade_page::cut>& slots, int x, int y) const;
    int button_at(int x, int y) const;
    int resource_row_at(const std::vector<trade_page::place>& slots, int x, int y) const;
    ui::screen_action press(int button);

    std::shared_ptr<const trade_page> page_;
    std::string race_;
    trade::ship_cargo* cargo_;
    trade::session session_;
    std::function<void(const trade::deal&)> on_deal_;
    bool right_ = false, keyed_ = false, resources_ = false;
    int cursor_ = 0, left_offset_ = 0, right_offset_ = 0;
    int hover_left_ = -1, hover_right_ = -1;
};

} // namespace starspeed::games::screens
