#include "games/common/ui/control_schemes.h"

#include "core/words.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <vector>

namespace starspeed::games::ui {

namespace {

using content::rgb;

/// A scheme as it is written: its names, and its colours.
struct written_scheme {
    control_scheme named;
    scheme_colours colours;
};

constexpr written_scheme schemes[] = {
    {{"ember", "Ember"},
     {{24, 8, 6},
      {57, 36, 36},
      {92, 46, 34},
      {140, 57, 26},
      {230, 72, 26},
      {249, 215, 160},
      {136, 96, 76},
      {228, 180, 113},
      {246, 131, 19},
      {255, 214, 130},
      {156, 94, 30},
      {120, 38, 36},
      {170, 60, 39}}},
    {{"lagoon", "Lagoon"},
     {{8, 37, 53},
      {10, 43, 58},
      {22, 77, 79},
      {9, 95, 140},
      {48, 156, 185},
      {213, 240, 232},
      {82, 133, 126},
      {164, 201, 194},
      {142, 191, 187},
      {255, 232, 150},
      {32, 98, 96},
      {120, 38, 36},
      {144, 70, 31}}},
    {{"forest", "Forest"},
     {{8, 20, 10},
      {20, 40, 24},
      {39, 73, 71},
      {44, 104, 66},
      {100, 200, 116},
      {213, 215, 197},
      {113, 133, 114},
      {167, 175, 161},
      {100, 200, 116},
      {255, 214, 130},
      {44, 104, 66},
      {112, 54, 75},
      {142, 61, 70}}},
    {{"orchid", "Orchid"},
     {{20, 10, 34},
      {42, 35, 60},
      {70, 54, 124},
      {113, 72, 130},
      {150, 120, 210},
      {244, 242, 232},
      {116, 100, 140},
      {198, 169, 202},
      {200, 110, 220},
      {251, 188, 92},
      {113, 72, 130},
      {120, 38, 36},
      {142, 61, 70}}},
    {{"slate", "Slate"},
     {{33, 35, 40},
      {37, 45, 47},
      {60, 64, 78},
      {96, 100, 116},
      {140, 144, 158},
      {244, 242, 232},
      {128, 128, 128},
      {188, 190, 200},
      {200, 200, 200},
      {255, 255, 255},
      {96, 100, 116},
      {112, 54, 75},
      {142, 61, 70}}},
    {{"brass", "Brass"},
     {{32, 30, 24},
      {56, 43, 33},
      {90, 67, 43},
      {115, 70, 31},
      {244, 176, 66},
      {249, 215, 160},
      {137, 117, 80},
      {211, 149, 70},
      {250, 203, 104},
      {255, 232, 150},
      {139, 91, 41},
      {120, 38, 36},
      {144, 70, 31}}},
    {{"rose", "Rose"},
     {{42, 20, 36},
      {64, 30, 50},
      {112, 54, 75},
      {142, 61, 70},
      {228, 150, 165},
      {250, 226, 214},
      {140, 100, 115},
      {234, 189, 170},
      {243, 168, 170},
      {249, 215, 160},
      {138, 72, 112},
      {120, 38, 36},
      {170, 60, 39}}},
    {{"phosphor", "Phosphor"},
     {{2, 4, 12},
      {2, 4, 12},
      {15, 36, 30},
      {22, 58, 69},
      {44, 104, 66},
      {100, 200, 116},
      {44, 104, 66},
      {94, 149, 144},
      {100, 200, 116},
      {213, 215, 197},
      {44, 104, 66},
      {57, 36, 36},
      {92, 46, 34}}},
    {{"paper", "Paper"},
     {{213, 215, 197},
      {244, 242, 232},
      {199, 186, 182},
      {250, 203, 104},
      {116, 67, 74},
      {8, 10, 24},
      {140, 121, 113},
      {60, 64, 78},
      {120, 38, 36},
      {120, 56, 40},
      {121, 176, 174},
      {219, 167, 123},
      {243, 168, 109}}},
    {{"glacier", "Glacier"},
     {{188, 200, 220},
      {244, 242, 232},
      {150, 154, 185},
      {120, 170, 230},
      {46, 64, 120},
      {8, 10, 24},
      {112, 115, 130},
      {32, 46, 92},
      {46, 64, 120},
      {14, 20, 44},
      {94, 149, 144},
      {214, 158, 153},
      {228, 166, 152}}},
    {{"contrast", "High contrast"},
     {{2, 4, 12},
      {2, 4, 12},
      {2, 4, 12},
      {38, 48, 101},
      {255, 255, 255},
      {255, 255, 255},
      {140, 144, 158},
      {255, 255, 255},
      {255, 232, 150},
      {255, 214, 130},
      {24, 96, 104},
      {120, 38, 36},
      {170, 60, 39}}},
};

/// Every scheme's names: the default's, then the others' in the order written.
constexpr auto names = [] {
    std::array<control_scheme, std::size(schemes) + 1> out{};
    out[0] = {default_scheme, "Midnight"};
    for (std::size_t i = 1; i < out.size(); ++i)
        out[i] = schemes[i - 1].named;
    return out;
}();

/// What the entries of the default theme (`default_theme`), from 216, are the colours of.
constexpr int first_default = 216;
constexpr rgb default_colours[] = {
    {8, 10, 24},   {14, 20, 44},    {22, 32, 66},    {32, 46, 92},    {46, 64, 120},
    {66, 88, 152}, {110, 136, 196}, {72, 92, 140},   {244, 242, 232}, {250, 226, 170},
    {60, 64, 78},  {96, 100, 116},  {140, 144, 158}, {188, 190, 200}, {244, 176, 66},
    {156, 94, 30}, {255, 214, 130}, {70, 196, 184},  {24, 96, 104},   {214, 78, 62},
    {120, 38, 36}};

/// A colour's lightness, in 65535ths of white's. (Rounded to a whole number, so that every
/// machine chooses the same entries.)
int lightness(const rgb& c) {
    static const auto of_part = [] {
        std::array<int, 256> out{};
        for (int i = 0; i < 256; ++i) {
            const double v = i / 255.0;
            const double linear = v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
            out[static_cast<std::size_t>(i)] = static_cast<int>(std::lround(linear * 65535.0));
        }
        return out;
    }();
    return (2126 * of_part[c.r] + 7152 * of_part[c.g] + 722 * of_part[c.b]) / 10000;
}

/// The colours of a scheme found in a palette.
class chooser {
public:
    explicit chooser(const content::palette& palette) : palette_(palette) {}

    /// The entry nearest to `wanted` of those at least `least` (hundredths) in contrast from every
    /// one of `grounds`; with none that far, the one that comes furthest.
    int nearest(const rgb& wanted, const std::vector<int>& grounds = {}, int least = 0) const {
        int best = 1, best_contrast = -1;
        long best_far = 0;
        for (int i = 1; i < 256; ++i) {
            const auto& c = palette_.colors[static_cast<std::size_t>(i)];
            int apart = least;
            for (const int ground : grounds)
                apart = std::min(apart, contrast(c, at(ground)));
            const long r = c.r - wanted.r, g = c.g - wanted.g, b = c.b - wanted.b;
            const long far = 3 * r * r + 6 * g * g + 2 * b * b;
            // (Of two alike the later, where a palette keeps its interface's colours.)
            if (apart > best_contrast || (apart == best_contrast && far <= best_far))
                best = i, best_contrast = apart, best_far = far;
        }
        return best;
    }

    /// The contrast of two entries.
    int apart(int a, int b) const { return contrast(at(a), at(b)); }

private:
    rgb at(int colour) const { return rgb_in(palette_, colour); }

    const content::palette& palette_;
};

/// The default theme's colours in a palette, whatever entries it keeps them in.
control_theme default_in(const chooser& find) {
    control_theme out = default_theme();
    const auto wanted = [](int entry) {
        return default_colours[static_cast<std::size_t>(entry - first_default)];
    };
    for (auto& [name, entry] : out)
        if (entry >= 0)
            entry = find.nearest(wanted(entry));
    // (Then what words are read on, by the words; and then the marks, by what they are drawn on.)
    const auto settle = [&](std::string_view name, bool ground) {
        std::vector<int> against;
        int least = 0;
        for (const auto& pair : legible_colours())
            if (pair.least != track_apart && (ground ? pair.ground : pair.mark) == name &&
                (!ground || pair.least == words_apart)) {
                against.push_back(out.find(ground ? pair.mark : pair.ground)->second);
                least = std::max(least, pair.least);
            }
        if (least > 0)
            out.find(name)->second =
                find.nearest(wanted(default_theme().find(name)->second), against, least);
    };
    for (const auto& pair : legible_colours())
        settle(pair.ground, true);
    for (const auto& pair : legible_colours())
        settle(pair.mark, false);
    out.find("scroll_track")->second =
        find.nearest(wanted(default_theme().find("scroll_track")->second),
                     {out.find("scroll_bar")->second}, track_apart);
    return out;
}

} // namespace

int legible_entry(const content::palette& palette, int wanted, int against, int least) {
    const chooser find(palette);
    if (!is_own_colour(wanted))
        return find.nearest(rgb_in(palette, wanted), {against}, least);
    // (A colour of its own goes towards white or black, whichever is read sooner, only as far as it
    // must.)
    const auto from = rgb_of_own(wanted), ground = rgb_in(palette, against);
    constexpr int steps = 32;
    const auto towards = [&](int end, int step) {
        const auto part = [&](std::uint8_t c) {
            return static_cast<std::uint8_t>(c + (end - c) * step / steps);
        };
        return rgb{part(from.r), part(from.g), part(from.b)};
    };
    for (int step = 0; step <= steps; ++step)
        for (const int end : {255, 0})
            if (const auto c = towards(end, step); contrast(c, ground) >= least)
                return own_colour(c);
    return own_colour(contrast({255, 255, 255}, ground) >= contrast({0, 0, 0}, ground)
                          ? rgb{255, 255, 255}
                          : rgb{0, 0, 0});
}

std::span<const legible_colour> legible_colours() {
    static constexpr legible_colour all[] = {
        {"text", "background", words_apart},
        {"text", "panel", words_apart},
        {"row_text", "background", words_apart},
        {"row_text", "panel", words_apart},
        {"row_focus_text", "row_focus", words_apart},
        {"row_focus_text", "row_pressed", words_apart},
        {"row_text", "row_pressed", words_apart},
        {"button_text", "button", words_apart},
        {"focus_text", "focus", words_apart},
        {"focus_text", "tab_focus", words_apart},
        {"danger_text", "danger", words_apart},
        {"pressed_text", "pressed", words_apart},
        {"field_text", "field", words_apart},
        {"field_text", "field_typing", words_apart},
        {"tip_text", "tip", words_apart},
        {"heading", "background", words_apart},
        {"heading", "panel", words_apart},
        {"tab_text", "tab", words_apart},
        {"tab_current_text", "tab_current", words_apart},
        {"text_greyed", "background", marks_apart},
        {"text_greyed", "panel", marks_apart},
        {"text_greyed", "greyed", marks_apart},
        {"mark", "background", marks_apart},
        {"mark", "panel", marks_apart},
        {"mark", "row_focus", marks_apart},
        {"mark", "focus", marks_apart},
        {"focus_edge", "background", marks_apart},
        {"focus_edge", "panel", marks_apart},
        {"row_focus_edge", "background", marks_apart},
        {"row_focus_edge", "panel", marks_apart},
        {"tab_focus_edge", "background", marks_apart},
        {"field_typing_edge", "background", marks_apart},
        {"field_typing_edge", "panel", marks_apart},
        // (A check box and its tick, a switch's edge and knob and a pair's edge and fill are
        // drawn in the colours of the row's words, which the lines above hold to. These are for
        // what is drawn inside them: a switch's filled track under its knob, and the words on a
        // pair's filled side.)
        {"switch_on", "row_text", marks_apart},
        {"switch_on", "row_focus_text", marks_apart},
        {"switch_off", "row_text", words_apart},
        {"switch_off", "row_focus_text", words_apart},
        {"slider_thumb", "slider_track", marks_apart},
        {"slider_thumb_focus", "slider_track", marks_apart},
        {"scroll_bar", "panel", marks_apart},
        {"scroll_bar", "scroll_track", track_apart},
    };
    return all;
}

std::span<const content::rgb> default_scheme_colours() {
    return default_colours;
}

std::span<const control_scheme> control_schemes() {
    return names;
}

int scheme_index(std::string_view name) {
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i].name == name)
            return static_cast<int>(i);
    return -1;
}

std::string no_such_scheme(std::string_view name) {
    std::string all;
    for (std::size_t i = 0; i < names.size(); ++i)
        all += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + std::string(names[i].name);
    return core::tr("control_schemes.there_no_colour_scheme_called", {std::string(name), all});
}

int contrast(const content::rgb& a, const content::rgb& b) {
    const int la = lightness(a) + 3277, lb = lightness(b) + 3277; // (a twentieth of white)
    return 100 * std::max(la, lb) / std::min(la, lb);
}

const scheme_colours* colours_of_scheme(std::string_view name) {
    const int index = scheme_index(name);
    return index <= 0 ? nullptr : &schemes[static_cast<std::size_t>(index - 1)].colours;
}

control_theme scheme_theme(std::string_view name, const content::palette& palette) {
    const auto* const colours = colours_of_scheme(name);
    return colours ? scheme_theme(*colours, palette) : default_in(chooser(palette));
}

control_theme scheme_theme(const scheme_colours& s, const content::palette& palette) {
    const chooser find(palette);
    constexpr int words = words_apart, marks = marks_apart;
    // (The words first, and what they are read on so that they can be.)
    const int text = find.nearest(s.text, {find.nearest(s.ground)}, words);
    const auto under_words = [&](const rgb& wanted) { return find.nearest(wanted, {text}, words); };
    const int ground = under_words(s.ground), panel = under_words(s.panel),
              raised = under_words(s.raised), lit = under_words(s.lit),
              danger = under_words(s.danger), risk = under_words(s.risk);
    const int on = find.nearest(s.on, {text}, marks);
    const int dim = find.nearest(s.dim, {ground, panel}, marks);
    const int quiet = find.nearest(s.quiet, {ground, panel, on}, marks);
    const int tab = find.nearest(s.quiet, {panel}, words);
    const int heading = find.nearest(s.heading, {ground, panel}, words);
    const int accent = find.nearest(s.accent, {ground, panel, raised, lit}, marks);
    const int pressed = find.nearest(s.ground, {accent}, words);
    const int edge = find.nearest(s.edge, {ground, panel}, marks);
    const int track =
        find.apart(edge, dim) >= track_apart ? dim : find.nearest(s.raised, {edge}, track_apart);
    return {{"background", ground},
            {"backdrop_mid", panel},
            {"backdrop_low", raised},
            {"star", text},
            {"star_dim", edge},
            {"text", text},
            {"text_greyed", dim},
            {"heading", heading},
            {"mark", accent},
            {"panel", panel},
            {"panel_edge", edge},
            {"panel_shade", raised},
            {"tip", ground},
            {"tip_edge", accent},
            {"tip_text", text},
            {"button", raised},
            {"button_edge", edge},
            {"button_text", text},
            {"highlight", edge},
            {"focus", lit},
            {"focus_edge", accent},
            {"focus_text", text},
            {"focus_highlight", text},
            {"pressed", accent},
            {"pressed_edge", text},
            {"pressed_text", pressed},
            {"greyed", panel},
            {"greyed_edge", dim},
            {"greyed_highlight", dim},
            {"danger", danger},
            {"danger_edge", edge},
            {"danger_focus", risk},
            {"danger_text", text},
            {"row_text", text},
            {"row_focus", raised},
            {"row_focus_edge", accent},
            {"row_focus_text", text},
            {"row_pressed", lit},
            {"row_pressed_edge", accent},
            {"switch_off", ground},
            {"switch_edge", edge},
            {"switch_on", on},
            {"switch_on_edge", edge},
            {"switch_knob", quiet},
            {"switch_knob_edge", edge},
            {"switch_knob_focus", text},
            {"slider_track", ground},
            {"slider_edge", edge},
            {"slider_thumb", quiet},
            {"slider_thumb_edge", edge},
            {"slider_thumb_focus", accent},
            {"field", ground},
            {"field_edge", edge},
            {"field_focus_edge", accent},
            {"field_typing", ground},
            {"field_typing_edge", accent},
            {"field_text", text},
            {"tab", panel},
            {"tab_edge", edge},
            {"tab_text", tab},
            {"tab_current", lit},
            {"tab_current_edge", edge},
            {"tab_current_text", text},
            {"tab_focus", lit},
            {"tab_focus_edge", accent},
            {"scroll_bar", edge},
            {"scroll_track", track}};
}

control_theme theme_in(const page_scheme& scheme, const content::palette& palette) {
    auto theme = scheme.colours ? scheme_theme(*scheme.colours, palette)
                                : scheme_theme(scheme.name, palette);
    const auto found = theme;
    const chooser find(palette);
    for (const auto& [name, colour] : scheme.own) {
        if (!theme.contains(name) || (!colour && name.starts_with("panel")))
            continue;
        theme[name] = colour ? find.nearest(*colour) : -1;
    }
    // (One that cannot be read on what is under it, or that others cannot be read on, is the
    // scheme's again.)
    for (const auto& pair : legible_colours()) {
        auto& mark = theme.find(pair.mark)->second;
        auto& ground = theme.find(pair.ground)->second;
        if (mark < 0 || ground < 0 || find.apart(mark, ground) >= pair.least)
            continue;
        if (scheme.own.contains(pair.mark))
            mark = found.find(pair.mark)->second;
        if (scheme.own.contains(pair.ground))
            ground = found.find(pair.ground)->second;
    }
    return theme;
}

control_theme theme_as_it_is(const page_scheme& scheme) {
    // (The scheme's colours alone are chosen among: its parts, the single ones and the toolkit's;
    // and its parts lighter and darker, so that one that is hard to read keeps its hue.)
    const auto* const parts = scheme.colours ? &*scheme.colours : colours_of_scheme(scheme.name);
    std::vector<rgb> colours;
    if (parts)
        for (const auto& c : scheme_colour_names)
            colours.push_back(parts->*c.colour);
    else
        colours.assign(default_scheme_colours().begin(), default_scheme_colours().end());
    const auto known = default_theme();
    for (const auto& [name, colour] : scheme.own)
        if (colour && known.contains(name))
            colours.push_back(*colour);
    for (const auto& colour : toolkit_colours())
        colours.push_back(colour);
    constexpr int steps = 8;
    if (parts)
        for (int step = 1; step < steps; ++step)
            for (const int end : {255, 0})
                for (const auto& c : scheme_colour_names) {
                    const auto& from = parts->*c.colour;
                    const auto part = [&](std::uint8_t of) {
                        return static_cast<std::uint8_t>(of + (end - of) * step / steps);
                    };
                    colours.push_back({part(from.r), part(from.g), part(from.b)});
                }
    content::palette shades;
    shades.colors.fill(colours.back());
    for (std::size_t i = 0; i < std::min(colours.size(), shades.colors.size() - 1); ++i)
        shades.colors[i + 1] = colours[i];
    auto theme = theme_in(scheme, shades);
    for (auto& [name, colour] : theme)
        if (colour >= 0)
            colour = own_colour(rgb_in(shades, colour));
    return theme;
}

std::vector<int> put_scheme_colours(std::string_view name, const std::optional<scheme_colours>& own,
                                    std::span<const bool, 256> used, content::palette& palette) {
    const auto* const scheme = own ? &*own : colours_of_scheme(name);
    std::vector<rgb> colours;
    if (scheme)
        for (const auto& c : scheme_colour_names)
            colours.push_back(scheme->*c.colour);
    else
        colours.assign(default_scheme_colours().begin(), default_scheme_colours().end());
    std::vector<int> put;
    int entry = 255;
    for (std::size_t i = colours.size(); i-- > 0;) {
        while (entry > 0 && used[static_cast<std::size_t>(entry)])
            --entry;
        if (entry <= 0)
            break;
        palette.colors[static_cast<std::size_t>(entry)] = colours[i];
        put.push_back(entry--);
    }
    return put;
}

const control_theme& scheme_finder::in(const content::palette& palette) {
    if (!of_ || of_->colors != palette.colors) {
        of_ = palette;
        theme_ = theme_in(scheme_, palette);
    }
    return theme_;
}

const control_theme& scheme_finder::in(const render::renderer& r) {
    if (!r.draws_own_colours())
        return in(r.palette());
    if (!as_it_is_)
        as_it_is_ = theme_as_it_is(scheme_);
    return *as_it_is_;
}

} // namespace starspeed::games::ui
