#include "games/common/screens/pilot_screen.h"

#include "games/common/ui/ui.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

namespace starspeed::games::screens {

content::image true_colour(const content::image& picture, bool clear) {
    if (picture.format == content::pixel_format::rgba8)
        return picture;
    content::image out;
    if (!picture.pal || !picture.valid())
        return out;
    out.width = picture.width;
    out.height = picture.height;
    out.format = content::pixel_format::rgba8;
    out.pixels.resize(picture.pixels.size() * 4);
    for (std::size_t i = 0; i < picture.pixels.size(); ++i) {
        const auto entry = picture.pixels[i];
        const auto& c = picture.pal->colors[entry];
        out.pixels[i * 4] = c.r;
        out.pixels[i * 4 + 1] = c.g;
        out.pixels[i * 4 + 2] = c.b;
        out.pixels[i * 4 + 3] = clear && entry == 0 ? 0 : 255;
    }
    return out;
}

std::array<render::color_index, 256> pilot_table(const pilot_suit& suit, std::size_t scheme) {
    std::array<render::color_index, 256> table{};
    for (std::size_t i = 0; i < table.size(); ++i)
        table[i] = static_cast<render::color_index>(i);
    if (scheme < suit.schemes.size())
        for (const auto& ramp : suit.ramps) {
            const auto to = suit.schemes[scheme].colours.find(ramp.id);
            if (to == suit.schemes[scheme].colours.end())
                continue;
            for (std::size_t i = 0;
                 i < to->second.size() && static_cast<std::size_t>(ramp.first) + i < table.size();
                 ++i)
                table[static_cast<std::size_t>(ramp.first) + i] =
                    static_cast<render::color_index>(to->second[i]);
        }
    return table;
}

sprite_dye pilot_dye(const pilot_suit& suit, std::size_t scheme) {
    sprite_dye out;
    out.table = pilot_table(suit, scheme);
    for (const auto& ramp : suit.ramps) {
        if (!ramp.mask) {
            out.runs.emplace_back(ramp.first, ramp.count);
            continue;
        }
        // (One the scheme says nothing of keeps its colours.)
        dyed_cloth cloth{*ramp.mask, ramp.drawn, ramp.drawn};
        if (scheme < suit.schemes.size())
            if (const auto to = suit.schemes[scheme].cloths.find(ramp.id);
                to != suit.schemes[scheme].cloths.end())
                cloth.to = to->second;
        out.cloths.push_back(std::move(cloth));
    }
    return out;
}

std::shared_ptr<const animation::sprite_sheet> standing_only(const animation::sprite_sheet& sheet) {
    auto out = std::make_shared<animation::sprite_sheet>();
    out->tags = sheet.tags;
    out->hit = sheet.hit;
    out->palette = sheet.palette;
    out->masked = sheet.masked;
    out->pal_first = sheet.pal_first, out->pal_last = sheet.pal_last;
    out->late = sheet.late;
    const int tag = sheet.tag_index(pilot_standing_tag);
    const int kept = tag < 0 ? -1 : sheet.tags[static_cast<std::size_t>(tag)].from;
    out->frames.resize(sheet.frames.size());
    for (std::size_t i = 0; i < sheet.frames.size(); ++i) {
        const auto& from = sheet.frames[i];
        auto& to = out->frames[i];
        if (static_cast<int>(i) == kept) {
            to = from;
            continue;
        }
        to.x = from.x, to.y = from.y, to.w = from.w, to.h = from.h;
        to.origin_x = from.origin_x, to.origin_y = from.origin_y, to.ticks = from.ticks;
    }
    return out;
}

std::optional<render::rect> solid_part(const content::image& picture) {
    if (picture.format != content::pixel_format::rgba8 || !picture.valid())
        return std::nullopt;
    int left = picture.width, top = picture.height, right = -1, bottom = -1;
    for (int y = 0; y < picture.height; ++y)
        for (int x = 0; x < picture.width; ++x)
            if (picture
                    .pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                             static_cast<std::size_t>(x)) *
                                4 +
                            3] >= 128) {
                left = std::min(left, x), right = std::max(right, x);
                top = std::min(top, y), bottom = y;
            }
    if (right < 0)
        return std::nullopt;
    return render::rect{left, top, right - left + 1, bottom - top + 1};
}

content::image pilot_picture(const pilot_suit& suit, std::size_t scheme) {
    if (!suit.sheet || (!suit.sheet->palette && !suit.sheet->masked))
        return {};
    const int tag = suit.sheet->tag_index(pilot_standing_tag);
    if (tag < 0)
        return {};
    const auto& frame = suit.sheet->drawn(suit.sheet->tags[static_cast<std::size_t>(tag)].from);
    const auto& art = frame.picture;
    if (art.format == content::pixel_format::rgba8)
        return dyed(frame, pilot_dye(suit, scheme), mask_colours(*suit.sheet));
    if (art.format != content::pixel_format::indexed8 || !art.valid())
        return {};
    // (Cut to what is drawn, so that the figure fills its place whatever room the frame leaves.)
    int left = art.width, top = art.height, right = -1, bottom = -1;
    for (int y = 0; y < art.height; ++y)
        for (int x = 0; x < art.width; ++x)
            if (art.pixels[static_cast<std::size_t>(y) * art.width + x] != 0) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
    if (right < 0)
        return {};
    const auto table = pilot_table(suit, scheme);
    content::image cut;
    cut.width = right - left + 1;
    cut.height = bottom - top + 1;
    cut.pal = suit.sheet->palette;
    cut.pixels.reserve(static_cast<std::size_t>(cut.width) * cut.height);
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) {
            const auto entry = art.pixels[static_cast<std::size_t>(y) * art.width + x];
            cut.pixels.push_back(entry ? static_cast<std::uint8_t>(table[entry]) : 0);
        }
    return true_colour(cut, true);
}

namespace {

constexpr int figure_x = 60, figure_y = 80, figure_w = 260, figure_h = 420;
constexpr int rows_x = 380, rows_w = 512;
constexpr int suits_y = 130, colours_y = 226;
/// The entries the swatches' colours are put at, below the toolkit's.
constexpr int swatches_first = 224;
constexpr std::size_t swatches_most = 8;

} // namespace

pilot_screen::pilot_screen(std::shared_ptr<const pilot_page> page, begin_with begin)
    : page_(std::move(page)), begin_(std::move(begin)) {
    if (page_->background)
        background_ = true_colour(*page_->background, false);
}

pilot_screen::pilot_screen(std::shared_ptr<const pilot_page> page, pilot_choice held,
                           begin_with keep)
    : pilot_screen(std::move(page), std::move(keep)) {
    looks_only_ = true;
    choice_ = std::move(held);
    focus_ = part::suit;
    suggested_ = true;
}

pilot_screen::box pilot_screen::suit_box(std::size_t n) const {
    const int count = std::max<int>(static_cast<int>(page_->suits.size()), 1);
    const int w = (rows_w - (count - 1) * 10) / count;
    return {rows_x + static_cast<int>(n) * (w + 10), suits_y, w, 40};
}

pilot_screen::box pilot_screen::colour_box(std::size_t n) const {
    return {rows_x + static_cast<int>(n) * 56, colours_y, 46, 46};
}

void pilot_screen::choose_suit(std::size_t n) {
    if (n >= page_->suits.size() || n == choice_.suit)
        return;
    choice_.suit = n;
    choice_.scheme = std::min(choice_.scheme, page_->suits[n].schemes.size() - 1);
    figure_.reset();
    figure_sized_ = {};
    entries_ = {};
}

void pilot_screen::choose_colours(std::size_t n) {
    if (n >= page_->suits[choice_.suit].schemes.size() || n == choice_.scheme)
        return;
    choice_.scheme = n;
    figure_.reset();
    figure_sized_ = {};
    entries_ = {};
}

void pilot_screen::suggest(std::size_t n) {
    if (page_->names.empty())
        return;
    suggestion_ = n % page_->names.size();
    choice_.name = page_->names[suggestion_];
    fresh_ = true;
}

void pilot_screen::suggest_by_chance() {
    std::vector<std::size_t> others;
    for (std::size_t i = 0; i < page_->names.size(); ++i)
        if (page_->names[i] != choice_.name)
            others.push_back(i);
    if (others.empty())
        return;
    chance_ = chance_ * 1664525U + 1013904223U;
    suggest(others[(chance_ >> 16) % others.size()]);
}

void pilot_screen::type(const input::input_state& in) {
    const bool shift = in.code_down("key:left_shift") || in.code_down("key:right_shift");
    const auto add = [&](char c) {
        if (fresh_) {
            choice_.name.clear();
            fresh_ = false;
        }
        if (choice_.name.size() >= static_cast<std::size_t>(page_->name_length))
            return;
        const bool starts =
            choice_.name.empty() || choice_.name.back() == ' ' || choice_.name.back() == '-';
        if (c >= 'a' && c <= 'z' && (shift || starts))
            c = static_cast<char>(c - 'a' + 'A');
        // (No space leads a name, and no two stand together.)
        if (c == ' ' && (choice_.name.empty() || choice_.name.back() == ' '))
            return;
        choice_.name += c;
    };
    for (char c = 'a'; c <= 'z'; ++c)
        if (in.code_pressed(std::string("key:") + c))
            add(c);
    for (char c = '0'; c <= '9'; ++c)
        if (in.code_pressed(std::string("key:") + c))
            add(c);
    for (const char c : {'\'', '.'})
        if (in.code_pressed(std::string("key:") + c))
            add(c);
    // (A key's name has '_' for its hyphen and its spaces.)
    if (in.code_pressed("key:_") || in.code_pressed("key:keypad_-"))
        add('-');
    if (in.code_pressed("key:space"))
        add(' ');
    if (in.code_pressed("key:backspace")) {
        fresh_ = false;
        if (!choice_.name.empty())
            choice_.name.pop_back();
    }
}

ui::screen_action pilot_screen::finish() {
    auto chosen = choice_;
    if (!looks_only_) {
        while (!chosen.name.empty() && chosen.name.back() == ' ')
            chosen.name.pop_back();
        if (chosen.name.empty() && suggestion_ < page_->names.size())
            chosen.name = page_->names[suggestion_];
    }
    auto next = begin_ ? begin_(chosen) : nullptr;
    return next ? ui::screen_action::replace(std::move(next)) : ui::screen_action::pop();
}

ui::screen_action pilot_screen::update(ui::screen_context& ctx) {
    const auto& in = ctx.input;
    tick_ = ctx.tick;
    if (!suggested_) {
        // (The page's chance is seeded by the tick it opened at: the same run, a recording played
        // again included, is offered the same names, and no random number of the game is drawn.)
        suggested_ = true;
        chance_ = static_cast<std::uint32_t>(ctx.tick) * 2654435761U;
        suggest(chance_ >> 16);
    }
    if (in.pressed("ui.back"))
        return ui::screen_action::pop();

    const int px = in.pointer_x(), py = in.pointer_y();
    const bool clicked = in.code_pressed("mouse:left");
    if (clicked || in.pointer_dx() != 0 || in.pointer_dy() != 0) {
        for (std::size_t i = 0; i < page_->suits.size(); ++i)
            if (suit_box(i).holds(px, py)) {
                focus_ = part::suit;
                if (clicked)
                    choose_suit(i);
            }
        for (std::size_t i = 0; i < page_->suits[choice_.suit].schemes.size(); ++i)
            if (colour_box(i).holds(px, py)) {
                focus_ = part::colours;
                if (clicked)
                    choose_colours(i);
            }
        if (!looks_only_ && name_box().holds(px, py) && clicked)
            focus_ = part::name;
        if (!looks_only_ && another_box().holds(px, py)) {
            focus_ = part::another;
            if (clicked)
                suggest_by_chance();
        }
        if (begin_box().holds(px, py)) {
            focus_ = part::begin;
            if (clicked)
                return finish();
        }
        if (back_box().holds(px, py)) {
            focus_ = part::back;
            if (clicked)
                return ui::screen_action::pop();
        }
        if (clicked)
            return ui::screen_action::none();
    }

    const int at = static_cast<int>(focus_);
    // (Where the name stays as it is, the keys go from the colours to the buttons and back.)
    if (in.pressed("ui.up"))
        focus_ = looks_only_ && focus_ >= part::begin ? part::colours
                 : focus_ == part::back               ? part::another
                                                      : static_cast<part>(std::max(at - 1, 0));
    else if (in.pressed("ui.down"))
        focus_ = looks_only_ && focus_ == part::colours
                     ? part::begin
                     : static_cast<part>(std::min(at + 1, static_cast<int>(part::begin)));
    const bool left = in.pressed("ui.left"), right = in.pressed("ui.right");
    if (left != right) {
        const auto step = [right](std::size_t n, std::size_t count) {
            return (n + (right ? 1 : count - 1)) % count;
        };
        if (focus_ == part::suit)
            choose_suit(step(choice_.suit, page_->suits.size()));
        else if (focus_ == part::colours)
            choose_colours(step(choice_.scheme, page_->suits[choice_.suit].schemes.size()));
        else if (focus_ == part::name && right)
            focus_ = part::another;
        else if (focus_ == part::another && left)
            focus_ = part::name;
        else if (focus_ == part::begin && left)
            focus_ = part::back;
        else if (focus_ == part::back && right)
            focus_ = part::begin;
    }

    // (In the name's field Space types; Return, and the pad's button, take the name.)
    const bool entered = in.code_pressed("key:return") || in.code_pressed("key:keypad_enter") ||
                         in.code_pressed("pad:south");
    if (focus_ == part::name) {
        type(in);
        if (entered)
            focus_ = part::begin;
        return ui::screen_action::none();
    }
    if (!entered && !in.pressed("ui.select"))
        return ui::screen_action::none();
    switch (focus_) {
    case part::suit:
        focus_ = part::colours;
        break;
    case part::colours:
        focus_ = looks_only_ ? part::begin : part::name;
        break;
    case part::another:
        suggest_by_chance();
        break;
    case part::begin:
        return finish();
    case part::back:
        return ui::screen_action::pop();
    case part::name:
        break;
    }
    return ui::screen_action::none();
}

const content::image& pilot_screen::figure() {
    if (!figure_)
        figure_ = pilot_picture(page_->suits[choice_.suit], choice_.scheme);
    return *figure_;
}

void pilot_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    const auto& colors = ctx.colors;
    const auto& words = page_->words;
    const auto& suit = page_->suits[choice_.suit];
    ui::install_ui_palette(r);
    // The swatches: each scheme's first two colours, at entries of the palette of their own.
    std::array<content::rgb, swatches_most * 2> swatches{};
    const auto* const colours = suit.sheet && suit.sheet->palette ? &*suit.sheet->palette : nullptr;
    const std::size_t shown = std::min(suit.schemes.size(), swatches_most);
    for (std::size_t i = 0; i < shown; ++i) {
        std::size_t n = 0;
        // (A ramp's colour is told by the middle of what it becomes.)
        for (const auto& [ramp, to] : suit.schemes[i].colours)
            if (colours && !to.empty() && n < 2)
                swatches[i * 2 + n++] = colours->colors[to[to.size() / 2]];
        // (A cloth the scheme says nothing of keeps the colours it is drawn in.)
        for (const auto& ramp : suit.ramps) {
            const auto dyed = suit.schemes[i].cloths.find(ramp.id);
            const auto& to = dyed != suit.schemes[i].cloths.end() ? dyed->second : ramp.drawn;
            if (ramp.mask && !to.empty() && n < 2)
                swatches[i * 2 + n++] = to[to.size() / 2];
        }
        if (n == 1)
            swatches[i * 2 + 1] = swatches[i * 2];
    }
    r.set_palette(swatches_first, swatches);

    const auto fill = [&](const box& b, render::color_index colour) {
        r.fill_rect({}, {colour, render::color_op::replace}, {b.x, b.y, b.w, b.h});
    };
    const auto text = [&](int x, int y, std::string_view said, render::color_index colour) {
        render::text_style style;
        style.fg = colour;
        r.draw_text({}, ctx.font, style, x, y, said);
    };
    const auto middle = [&](const box& b, std::string_view said, render::color_index colour) {
        text(b.x + (b.w - r.text_width(ctx.font, said)) / 2,
             b.y + (b.h - ctx.font.rows_in_units()) / 2, said, colour);
    };
    const auto frame = [&](const box& b, render::color_index colour, int thick) {
        fill({b.x - thick, b.y - thick, b.w + 2 * thick, thick}, colour);
        fill({b.x - thick, b.y + b.h, b.w + 2 * thick, thick}, colour);
        fill({b.x - thick, b.y, thick, b.h}, colour);
        fill({b.x + b.w, b.y, thick, b.h}, colour);
    };
    // A button: lit where it is the choice in hand, framed where the keys are on it.
    const auto button = [&](const box& b, std::string_view said, bool chosen, bool here) {
        fill(b, chosen ? colors.highlight : colors.button);
        if (here)
            frame(b, colors.text, 3);
        middle(b, said, chosen ? colors.highlight_text : colors.text);
    };

    // (A display of 256 colours is given the nearest of them.)
    const auto as_shown = [&](const content::image& full) -> const content::image& {
        return r.draws_full_colour() ? full : entries_.entries_of(full, r.palette());
    };
    r.clear(0, colors.background);
    if (background_)
        r.draw_sprite_scaled({}, 0, 0, 960, 540, as_shown(*background_));
    else
        fill({figure_x - 10, figure_y - 10, figure_w + 20, figure_h + 20}, colors.panel);
    const auto& picture = figure();
    if (picture.width > 0 && picture.height > 0) {
        // (Fitted to its place by its own shape, the feet at the bottom; a soft shadow lies about
        // it and does not count.)
        const auto solid =
            solid_part(picture).value_or(render::rect{0, 0, picture.width, picture.height});
        int w = figure_w, h = figure_w * solid.h / solid.w;
        const bool by_height = h > figure_h;
        if (by_height) {
            h = figure_h;
            w = figure_h * solid.w / solid.h;
        }
        const int left = figure_x + (figure_w - w) / 2, top = figure_y + figure_h - h;
        const bool smooth = std::ranges::any_of(suit.sheet->frames, [](const auto& f) {
            return f.picture.format == content::pixel_format::rgba8;
        });
        if (smooth && r.draws_full_colour()) {
            const int num = by_height ? figure_h : figure_w, den = by_height ? solid.h : solid.w;
            const int k = r.pixels_per_unit();
            const auto& drawn =
                figure_sized_.sized_of(picture, -solid.x, -solid.y, num, den, false, k);
            r.draw_sprite_scaled({}, left + drawn.x, top + drawn.y, drawn.picture.width / k,
                                 drawn.picture.height / k, drawn.picture);
        } else {
            r.draw_sprite_scaled({}, left, top, w, h, as_shown(picture));
        }
    }

    text(rows_x, 40, looks_only_ && !words.looks_title.empty() ? words.looks_title : words.title,
         colors.highlight);
    fill({rows_x, 76, rows_w, 2}, colors.frame);
    text(rows_x, suits_y - 30, words.suit, focus_ == part::suit ? colors.text : colors.dim);
    for (std::size_t i = 0; i < page_->suits.size(); ++i)
        button(suit_box(i), page_->suits[i].name, i == choice_.suit,
               focus_ == part::suit && i == choice_.suit);

    text(rows_x, colours_y - 30, words.colours, focus_ == part::colours ? colors.text : colors.dim);
    for (std::size_t i = 0; i < shown; ++i) {
        const auto b = colour_box(i);
        fill({b.x, b.y, b.w, 29}, static_cast<render::color_index>(swatches_first + 2 * i));
        fill({b.x, b.y + 29, b.w, b.h - 29},
             static_cast<render::color_index>(swatches_first + 2 * i + 1));
        if (i == choice_.scheme)
            frame(b, focus_ == part::colours ? colors.text : colors.highlight, 3);
    }
    if (choice_.scheme < suit.schemes.size())
        text(rows_x, colours_y + 56, suit.schemes[choice_.scheme].name, colors.text);

    const auto field = name_box();
    text(rows_x, field.y - 28, words.name, focus_ == part::name ? colors.text : colors.dim);
    button(back_box(), words.back, false, focus_ == part::back);
    button(begin_box(), looks_only_ && !words.looks_done.empty() ? words.looks_done : words.begin,
           focus_ == part::begin, focus_ == part::begin);
    if (looks_only_) {
        // (The name alone, in no field: it is not to be changed.)
        text(field.x, field.y + (field.h - ctx.font.rows_in_units()) / 2, choice_.name,
             colors.text);
        return;
    }
    fill(field, colors.panel);
    frame(field, focus_ == part::name ? colors.highlight : colors.frame,
          focus_ == part::name ? 3 : 1);
    text(field.x + 10, field.y + (field.h - ctx.font.rows_in_units()) / 2, choice_.name,
         colors.text);
    if (focus_ == part::name && (tick_ / 35) % 2 == 0)
        fill({field.x + 12 + r.text_width(ctx.font, choice_.name), field.y + 7, 2, field.h - 14},
             colors.highlight);
    button(another_box(), words.another, false, focus_ == part::another);
}

} // namespace starspeed::games::screens
