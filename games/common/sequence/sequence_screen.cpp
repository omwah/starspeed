#include "games/common/sequence/sequence_screen.h"

#include "games/common/ui/ui.h"

#include <algorithm>
#include <span>
#include <utility>

namespace starspeed::games::sequence {

void draw_item(ui::screen_context& ctx, const page_item& item) {
    auto& r = ctx.renderer;
    if (item.picture) {
        if (item.colours)
            ui::install_image_palette(r, *item.picture);
        r.draw_sprite({}, item.x, item.y, *item.picture);
        return;
    }
    render::text_style style;
    style.fg = render::ink(item.colour);
    int x = item.x;
    if (item.place != align::left) {
        const int width = r.text_width(ctx.font, item.words);
        x -= item.place == align::centre ? width / 2 : width;
    }
    r.draw_text({}, ctx.font, style, x, item.y, item.words, render::clip_all);
}

sequence_screen::sequence_screen(std::string name, sequence steps, picture_source pictures,
                                 scene3d_maker scenes, room_maker rooms)
    : name_(std::move(name)), steps_(std::move(steps)), pictures_(std::move(pictures)),
      scenes_(std::move(scenes)), rooms_(std::move(rooms)) {}

ui::screen_action sequence_screen::update(ui::screen_context& ctx) {
    if (ctx.input.pressed("ui.back")) // (Escape always leaves a sequence)
        return ui::screen_action::pop();
    // (A key, or a click that chooses, answers one step only.)
    bool key = ctx.input.any_pressed() || ctx.input.pressed("ui.select");
    for (int ran = 0; ran < steps_a_tick && !finished(); ++ran) {
        const step& s = steps_.steps[at_];
        switch (s.what) {
        case step::kind::label:
            ++at_;
            break;
        case step::kind::clear:
            shown_.clear();
            background_ = s.number;
            ++at_;
            break;
        case step::kind::picture: {
            auto at = loaded_.find(s.name);
            if (at == loaded_.end())
                at = loaded_.emplace(s.name, pictures_ ? pictures_(s.name) : nullptr).first;
            if (at->second) // (a picture the game lacks is left out)
                show({at->second, s.colours, {}, s.x, s.y, 0, align::left});
            ++at_;
            break;
        }
        case step::kind::text:
            show({nullptr, false, s.name, s.x, s.y, s.number, s.place});
            ++at_;
            break;
        case step::kind::sound:
            ctx.play(s.name);
            ++at_;
            break;
        case step::kind::jump:
            at_ = s.to;
            break;
        case step::kind::scene3d: {
            // (Played over the sequence, which goes on at the next step when it is back on top.)
            ++at_;
            if (auto scene = scenes_ ? scenes_(s.name) : nullptr)
                return ui::screen_action::push(std::move(scene));
            return ui::screen_action::none();
        }
        case step::kind::room: {
            // (Entered over the sequence, which goes on at the next step as it is left.)
            ++at_;
            if (auto room = rooms_ ? rooms_(s.name, s.entry) : nullptr)
                return ui::screen_action::push(std::move(room));
            return ui::screen_action::none();
        }
        case step::kind::wait:
            if (held_ < 0)
                held_ = s.number;
            if (held_ > 0) {
                --held_;
                return ui::screen_action::none();
            }
            held_ = -1;
            ++at_;
            break;
        case step::kind::input:
            if (key) {
                key = false;
                held_ = -1;
                at_ = s.then.empty() ? at_ + 1 : s.to;
                break;
            }
            if (s.number == 0)
                return ui::screen_action::none();
            if (held_ < 0)
                held_ = s.number;
            if (held_ > 0) {
                --held_;
                return ui::screen_action::none();
            }
            held_ = -1;
            ++at_;
            break;
        }
    }
    return finished() ? ui::screen_action::pop() : ui::screen_action::none();
}

void sequence_screen::show(page_item item) {
    if (shown_.size() >= most_shown) // (the oldest goes: it is drawn over by now)
        shown_.erase(shown_.begin());
    shown_.push_back(std::move(item));
}

void sequence_screen::draw(ui::screen_context& ctx) {
    auto& r = ctx.renderer;
    // The words' colours that are no entries are put in entries of the palette the last picture
    // leaves, where no picture on display and no other colour is.
    const auto own = [](const page_item& item) {
        return !item.picture && ui::is_own_colour(item.colour);
    };
    // (Once one has been, the palette is told from what the pictures brought, not from the
    // renderer's, which has it in an entry a later picture may be drawn in.)
    // (A display of 256 colours shows a picture in full colour in the nearest of them, which are
    // known once every picture has put its own up. One in full colour draws all as it is.)
    const auto in_full = [](const page_item& item) {
        return item.picture && item.picture->format == content::pixel_format::rgba8;
    };
    const bool nearest = !r.draws_full_colour() && std::ranges::any_of(shown_, in_full);
    if (r.draws_own_colours() || (!nearest && !found_palette_ && !ui::is_own_colour(background_) &&
                                  std::ranges::none_of(shown_, own))) {
        r.clear(0, render::ink(background_));
        for (const auto& item : shown_)
            draw_item(ctx, item);
        ui::install_ui_palette(r); // (240-255 stay the toolkit's, whatever a picture brings)
        return;
    }
    if (!found_palette_)
        found_palette_ = r.palette();
    std::bitset<256> used;
    std::vector<int> colours{background_};
    for (const auto& item : shown_) {
        if (!item.picture) {
            colours.push_back(item.colour);
            continue;
        }
        if (item.colours && item.picture->pal)
            for (int i = std::max(0, item.picture->pal_first);
                 i <= std::min(255, item.picture->pal_last); ++i)
                found_palette_->colors[static_cast<std::size_t>(i)] =
                    item.picture->pal->colors[static_cast<std::size_t>(i)];
        const auto [at, fresh] = used_.try_emplace(item.picture.get());
        if (fresh)
            at->second = ui::entries_used(*item.picture);
        used |= at->second;
    }
    r.set_palette(0, found_palette_->colors);
    const auto under = ui::palette_under(r, nullptr);
    if (nearest)
        for (const auto& item : shown_)
            if (in_full(item)) {
                auto& made = nearest_[item.picture.get()];
                if (!made.picture || made.of.colors != under.colors)
                    made = {under, std::make_shared<const content::image>(
                                       render::in_nearest_entries(*item.picture, under))};
                used |= ui::entries_used(*made.picture);
            }
    auto& places = places_.in(under, used, std::move(colours));
    places.show(r);
    r.clear(0, render::ink(places.entry(background_)));
    for (auto item : shown_) {
        item.colour = places.entry(item.colour);
        item.colours = false; // (they are up)
        if (nearest && in_full(item))
            item.picture = nearest_.at(item.picture.get()).picture;
        draw_item(ctx, item);
    }
    ui::install_ui_palette(r); // (entries 240-255 stay the toolkit's, whatever a picture brings)
}

} // namespace starspeed::games::sequence
