// The names a skin's colours go by, and the skin of colours alone that is made of them.
#include "games/common/ui/control_skin.h"

#include <initializer_list>
#include <utility>

namespace starspeed::games::ui {

const control_theme& default_theme() {
    static const control_theme theme{{"background", 216},
                                     {"backdrop_mid", 217},
                                     {"backdrop_low", 218},
                                     {"star", 224},
                                     {"star_dim", 223},
                                     // Words.
                                     {"text", 224},
                                     {"text_greyed", 227},
                                     {"heading", 233},
                                     {"mark", 230},
                                     // Panels and tips.
                                     {"panel", 217},
                                     {"panel_edge", 223},
                                     {"panel_shade", 219},
                                     {"tip", 216},
                                     {"tip_edge", 230},
                                     {"tip_text", 224},
                                     // Buttons.
                                     {"button", 219},
                                     {"button_edge", 223},
                                     {"button_text", 224},
                                     {"highlight", 222},
                                     {"focus", 221},
                                     {"focus_edge", 230},
                                     {"focus_text", 224},
                                     {"focus_highlight", 224},
                                     {"pressed", 222},
                                     {"pressed_edge", 232},
                                     {"pressed_text", 216},
                                     {"greyed", 217},
                                     {"greyed_edge", 226},
                                     {"greyed_highlight", 222},
                                     {"danger", 236},
                                     {"danger_edge", 235},
                                     {"danger_focus", 235},
                                     {"danger_text", 224},
                                     // List rows, and the controls that take a row.
                                     {"row_text", 224},
                                     {"row_focus", 219},
                                     {"row_focus_edge", 230},
                                     {"row_focus_text", 224},
                                     {"row_pressed", 221},
                                     {"row_pressed_edge", 232},
                                     // The switch.
                                     {"switch_off", 216},
                                     {"switch_edge", 223},
                                     {"switch_on", 234},
                                     {"switch_on_edge", 233},
                                     {"switch_knob", 229},
                                     {"switch_knob_edge", -1},
                                     {"switch_knob_focus", 224},
                                     // The slider.
                                     {"slider_track", 216},
                                     {"slider_edge", 223},
                                     {"slider_thumb", 229},
                                     {"slider_thumb_edge", -1},
                                     {"slider_thumb_focus", 230},
                                     // The text field.
                                     {"field", 216},
                                     {"field_edge", 223},
                                     {"field_focus_edge", 222},
                                     {"field_typing", 216},
                                     {"field_typing_edge", 230},
                                     {"field_text", 224},
                                     // Tabs.
                                     {"tab", 217},
                                     {"tab_edge", 223},
                                     {"tab_text", 229},
                                     {"tab_current", 220},
                                     {"tab_current_edge", 222},
                                     {"tab_current_text", 224},
                                     {"tab_focus", 221},
                                     {"tab_focus_edge", 230},
                                     // The scroll bar.
                                     {"scroll_bar", 222},
                                     {"scroll_track", 227}};
    return theme;
}

bool always_drawn(std::string_view name) {
    return name == "background" || name == "heading" || name == "scroll_bar" ||
           name == "text_greyed" || name.ends_with("text");
}

std::span<const std::string_view> look_parts() {
    static constexpr std::string_view all[] = {
        "default",      "words",        "panel",       "tip",         "button", "button.danger",
        "toggle",       "toggle_track", "toggle_on",   "toggle_knob", "slider", "slider_track",
        "slider_thumb", "choice",       "text_field",  "field_box",   "line",   "line_chosen",
        "heads",        "tab",          "tab_current", "scroll_bar"};
    return all;
}

std::optional<toggle_style> toggle_style_of(std::string_view name) {
    if (name == "check")
        return toggle_style::check;
    if (name == "switch")
        return toggle_style::toggle_switch;
    if (name == "pair")
        return toggle_style::pair;
    return std::nullopt;
}

std::string no_such_toggle_style(std::string_view name) {
    return "there is no style of on and off called '" + std::string(name) +
           "'. The styles are check (a check box), switch (a small switch with On or Off beside "
           "it) and pair (Off and On side by side), for example \"switch\".";
}

control_skin themed_skin(const control_theme& theme) {
    control_skin out;
    const auto colour = [&](const char* name) -> std::optional<int> {
        if (!name)
            return std::nullopt;
        const auto at = theme.find(name);
        return at != theme.end() ? at->second : default_theme().at(name);
    };
    const auto set = [&](const char* part, control_state state, const char* text,
                         const char* fill = nullptr, const char* frame = nullptr,
                         const char* mark = nullptr) {
        auto& look = out.looks[part][static_cast<std::size_t>(state)];
        look = {colour(text), colour(fill), colour(frame), colour(mark), nullptr};
    };
    using enum control_state;
    set("default", normal, "text", nullptr, nullptr, "mark");
    set("default", greyed, "text_greyed");
    set("heads", normal, "heading");
    set("panel", normal, "heading", "panel", "panel_edge");
    set("tip", normal, "tip_text", "tip", "tip_edge");
    set("scroll_bar", normal, nullptr, "scroll_track", nullptr, "scroll_bar");
    set("button", normal, "button_text", "button", "button_edge");
    set("button", focused, "focus_text", "focus", "focus_edge");
    set("button", held, "pressed_text", "pressed", "pressed_edge");
    set("button", greyed, nullptr, "greyed", "greyed_edge");
    set("button.danger", normal, "danger_text", "danger", "danger_edge");
    set("button.danger", focused, "danger_text", "danger_focus", "focus_edge");
    for (const char* const row : {"toggle", "slider", "choice", "text_field", "line"}) {
        set(row, normal, "row_text");
        set(row, focused, "row_focus_text", "row_focus", "row_focus_edge");
        set(row, held, nullptr, "row_pressed", "row_pressed_edge");
    }
    // (An edge and a bar, no ground: the line with the focus is told by its ground and an arrow.)
    set("line_chosen", normal, "row_text", nullptr, "panel_edge", "mark");
    set("toggle_track", normal, nullptr, "switch_off");
    set("toggle_on", normal, nullptr, "switch_on");
    set("slider_track", normal, nullptr, "slider_track", "slider_edge");
    set("slider_thumb", normal, nullptr, "slider_thumb");
    set("slider_thumb", focused, nullptr, "slider_thumb_focus");
    set("field_box", normal, "field_text", "field", "field_edge");
    set("field_box", focused, nullptr, nullptr, "field_focus_edge");
    set("field_box", held, nullptr, "field_typing", "field_typing_edge");
    set("tab", normal, "tab_text", "tab", "tab_edge");
    set("tab_current", normal, "tab_current_text", "tab_current", "tab_current_edge");
    set("tab_current", focused, "focus_text", "tab_focus", "tab_focus_edge");
    return out;
}

} // namespace starspeed::games::ui
