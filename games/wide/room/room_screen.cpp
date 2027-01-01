// The screen of a room (see the header).
#include "games/wide/room/room_screen.h"

#include "core/words.h"
#include "games/common/audio/cue_names.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/sprite_draw.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/ui.h"
#include "games/wide/present/particles.h"
#include "games/wide/room/full_colour.h"
#include "games/wide/screens/photo.h"
#include "render/renderer.h"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <set>
#include <span>
#include <utility>

namespace starspeed::games::room {

namespace {

/// How long the room's sounds take to fade as it is left.
constexpr double end_fade_seconds = 0.1;
/// The game's clock.
constexpr int ticks_per_second = 70;

/// The most lines of words a box shows at once (more are paged).
constexpr int most_lines = 4;

/// While one lives, the room's script may ask which keys are down (`r.down`).
class hearing_scope {
public:
    hearing_scope(director& d, const input::input_state& keys) : d_(d) { d_.hear(&keys); }
    ~hearing_scope() { d_.hear(nullptr); }
    hearing_scope(const hearing_scope&) = delete;
    hearing_scope& operator=(const hearing_scope&) = delete;

private:
    director& d_;
};

} // namespace

// ---- a talk shown in the room -------------------------------------------------------------------

/// The room as a talk's presenter: the node's words over the object that speaks for the talk (it
/// talks as long as their letters take), and its offers in the strip.
class screen::presenter final : public screens::talk_presenter {
public:
    presenter(director& d, int object) : d_(d), object_(object) {}

    void show(const spoken& shown) override {
        end_line();
        auto said = line_of(shown);
        express(said ? said->object : -1, shown.expression);
        // (Words that go on by themselves are up for their time, with no offers: the key that skips
        // speech ends them sooner.)
        if (shown.goes_on) {
            if (!said) {
                over_ = true;
                return;
            }
            const auto time = *shown.goes_on > 0
                                  ? *shown.goes_on
                                  : dialog::reading_ticks(screens::spoken_letters(shown.words));
            auto going = *said;
            going.turned_from = d_.tick();
            going.until = d_.tick() + time;
            going.talk_until = std::min(going.talk_until, going.until);
            going.skippable = going.waited = true;
            if (const auto up = d_.say(std::move(going))) {
                line_ = *up;
                return;
            }
        }
        auto offers = shown.offers;
        // (What a script gives may be more than a strip holds: the last of them are left out.)
        std::size_t bytes = 0;
        for (const auto& offer : offers)
            bytes += offer.size();
        const auto all = offers.size();
        while (offers.size() > 1 && (offers.size() > static_cast<std::size_t>(ceilings::answers) ||
                                     bytes > ceilings::answer_bytes)) {
            bytes -= offers.back().size();
            offers.pop_back();
        }
        if (offers.size() < all)
            std::fputs(core::tr("room_screen.talk_offers_left_out",
                                {std::to_string(all), std::to_string(offers.size()),
                                 std::to_string(ceilings::answers),
                                 std::to_string(ceilings::answer_bytes)})
                           .c_str(),
                       stderr);
        choice_up up;
        for (std::size_t i = 0; i < offers.size(); ++i)
            up.numbers.push_back(static_cast<int>(i) + 1);
        up.answers = std::move(offers);
        up.talk = true;
        up.lit = shown.first + 1;
        if (const auto* own = d_.setup().boxes.find("strip");
            own && own->kind == ui::box_kind::answers)
            up.look = *own;
        // (Past the ceiling of words, the offers come up alone.)
        auto made = d_.put_choice(up, said);
        if (!made)
            made = d_.put_choice(std::move(up), std::nullopt);
        serial_ = made ? *made : 0;
    }

    std::optional<int> taken() override {
        if (std::exchange(over_, false))
            return 0;
        if (line_ != 0 && d_.take_line_end(line_)) {
            line_ = 0;
            return 0;
        }
        if (const auto number = d_.take_answer(serial_))
            return *number - 1;
        return std::nullopt;
    }

    /// The talk is over: its words and its offers go.
    void end() {
        end_line();
        express(-1, {});
        if (d_.choice() && d_.choice()->serial == serial_)
            d_.drop_choice();
    }

private:
    /// The words as a line over the object that says them: the one the talk is with, or the one the
    /// state names (none: there is nothing to say, or no such object).
    std::optional<line> line_of(const spoken& shown) {
        int by = object_;
        std::string speaker = shown.speaker;
        if (!shown.by.empty()) {
            if (const int found = d_.find(shown.by); found >= 0)
                by = found;
            else if (untold_.insert(shown.by).second)
                std::fputs(core::tr("room_screen.talk_speaker_not_in_room", {shown.by}).c_str(),
                           stderr);
            // (Another is named only where the conversation names them.)
            if (!shown.name.empty() || by != object_)
                speaker = shown.name;
        }
        if (shown.words.empty() || by < 0 || by >= d_.count())
            return std::nullopt;
        line said;
        said.object = by;
        said.text = shown.words;
        said.speaker = std::move(speaker);
        if (const auto* own = d_.setup().boxes.find("speech");
            own && own->kind == ui::box_kind::words)
            said.look = *own;
        const auto& o = d_.at(by);
        if (d_.is_actor(by))
            said.tag = d_.costume_tag(by, "talk");
        else if (o.figure && o.figure->sheet().tag_index("talk") >= 0)
            said.tag = "talk";
        said.talk_until = d_.tick() + speaking_ticks(screens::spoken_letters(shown.words));
        return said;
    }

    /// The face of the 3D model at `by` comes to `look`, and the one the talk changed before goes
    /// back to its own. (A sprite has no face: nothing is done.)
    void express(int by, const std::string& look) {
        constexpr std::int64_t ticks = 15;
        const bool shows =
            !look.empty() && by >= 0 && by < d_.count() && d_.at(by).live.has_value();
        if (changed_ >= 0 && changed_ < d_.count() && d_.at(changed_).live &&
            !(shows && by == changed_))
            static_cast<void>(d_.express(changed_, {}, 100, ticks, scene3d::ease::in_out));
        changed_ = -1;
        if (!shows)
            return;
        if (const auto done = d_.express(by, look, 100, ticks, scene3d::ease::in_out); done)
            changed_ = by;
        else if (untold_looks_.insert(look).second)
            std::fputs(core::tr("room_screen.talk_expression", {done.error().message}).c_str(),
                       stderr);
    }

    void end_line() {
        over_ = false;
        if (line_ == 0)
            return;
        d_.unsay(line_);
        static_cast<void>(d_.take_line_end(line_));
        line_ = 0;
    }

    director& d_;
    int object_ = -1;
    int serial_ = 0;
    std::int64_t line_ = 0;        ///< the words up that go on by themselves (0: none)
    bool over_ = false;            ///< a node that goes on by itself had nothing to show
    std::set<std::string> untold_; ///< speakers the room has not, each told of once
    int changed_ = -1;             ///< the object whose face the talk has changed (-1: none)
    std::set<std::string> untold_looks_; ///< expressions its models have not, each told of once
};

screen::screen(assets a) : assets_(std::move(a)), name_("room." + assets_.script->name()) {
    scheme_ = ui::scheme_finder(assets_.menu_scheme);
    // The walk-behinds: the backdrop's pixels inside each polygon (a pixel by its middle), clear
    // outside it, cut once.
    const auto& back = assets_.backdrop;
    if (back && back->format == content::pixel_format::rgba8)
        for (std::size_t i = 3; i < back->pixels.size() && !half_clear_; i += 4)
            half_clear_ = back->pixels[i] != 0 && back->pixels[i] != 255;
    for (const auto& wb : assets_.room->walk_behinds()) {
        cut made;
        if (back && back->valid() && !wb.points.empty()) {
            int left = back->width, top = back->height, right = 0, bottom = 0;
            for (const auto& [x, y] : wb.points) {
                left = std::min(left, x), top = std::min(top, y);
                right = std::max(right, x + 1), bottom = std::max(bottom, y + 1);
            }
            left = std::max(left, 0), top = std::max(top, 0);
            right = std::min(right, back->width), bottom = std::min(bottom, back->height);
            if (right > left && bottom > top) {
                auto& p = made.picture;
                p.width = right - left, p.height = bottom - top;
                p.format = back->format;
                p.pal = back->pal, p.pal_first = back->pal_first, p.pal_last = back->pal_last;
                const auto bpp = static_cast<std::size_t>(back->bytes_per_pixel());
                p.pixels.assign(static_cast<std::size_t>(p.width) * p.height * bpp, 0);
                // (Row by row, the runs inside the polygon, kept to the backdrop.)
                for (int y = top; y < bottom; ++y)
                    for (const auto& [from, to] : polygon_row(wb.points, y)) {
                        // (Compared before they are cast: a run beside the picture ends before 0.)
                        const auto first = std::max<std::int64_t>(from, left);
                        const auto last = std::min<std::int64_t>(to, right);
                        if (first >= last)
                            continue;
                        const auto a = static_cast<std::size_t>(first);
                        const auto b = static_cast<std::size_t>(last);
                        const auto row = static_cast<std::size_t>(y);
                        const auto from_at =
                            (row * static_cast<std::size_t>(back->width) + a) * bpp;
                        const auto to_at = ((row - static_cast<std::size_t>(top)) *
                                                static_cast<std::size_t>(p.width) +
                                            (a - static_cast<std::size_t>(left))) *
                                           bpp;
                        std::copy_n(back->pixels.data() + from_at, (b - a) * bpp,
                                    p.pixels.data() + to_at);
                    }
                made.x = left, made.y = top;
            }
        }
        behinds_.push_back(std::move(made));
    }
    if (assets_.lighting)
        emitters_ =
            groups_of(assets_.emitters, assets_.lighting->effects, assets_.room->setup().space);
}

screen::~screen() {
    // (A room that goes with its game, never left, drops its threads and stops its sounds.)
    if (!over_) {
        assets_.script->drop();
        stop_voices(sound_);
    }
    // (A talk shown in it goes with it, telling nothing: as a screen that goes with its game,
    // what it would tell may be gone already.)
}

void screen::end_talk() {
    if (presenter_)
        presenter_->end();
    presenter_.reset();
    // (A talk left before its end, as the room is left, tells where it was left, then ends as a
    // talk does: its species met, its standings held, talk_closed. One that has ended did so.)
    talk_.end();
    assets_.room->talk_ended(talk_serial_);
}

bool screen::start_talk(ui::screen_context&, const talk_asked& asked,
                        std::unique_ptr<ui::screen>& page) {
    std::string why;
    talk_serial_ = asked.serial;
    if (!assets_.talk) {
        failure_ = core::tr("room_screen.r_talk_program_shows_no");
        return false;
    }
    if (assets_.talks_as_menus && assets_.talks_as_menus()) {
        // (On the talk's own page over the room: its thread goes on as the room comes back.)
        page = assets_.talk(asked, nullptr, why);
        if (!page) {
            failure_ = "r.talk(\"" + asked.name + "\"): " + why;
            return false;
        }
        // (Held in the room, the leave key opens the Pause menu over the page too. The game is
        // not saved there, as no talk in a room is.)
        if (auto* const talk = dynamic_cast<screens::conversation_screen*>(page.get());
            talk && assets_.pause && assets_.room->held())
            talk->set_leave_page([pause = assets_.pause] {
                auto asked_there = std::make_shared<screens::pause_request>();
                asked_there->over_room = true;
                asked_there->may_save = false;
                asked_there->over_page = true;
                return pause(std::move(asked_there));
            });
        talk_page_ = true;
        return true;
    }
    presenter_ = std::make_shared<presenter>(*assets_.room, asked.object);
    auto made = assets_.talk(asked, presenter_, why);
    if (!made) {
        presenter_.reset();
        failure_ = "r.talk(\"" + asked.name + "\"): " + why;
        return false;
    }
    talk_.hold(std::move(made));
    return true;
}

bool screen::start_looks(std::uint64_t serial, std::unique_ptr<ui::screen>& page) {
    if (!assets_.looks) {
        failure_ = core::tr("room_screen.r_pilot_looks_program_opens");
        return false;
    }
    std::string why;
    looks_kept_ = std::make_shared<std::optional<pilot_worn>>();
    page = assets_.looks(looks_kept_, why);
    if (!page) {
        failure_ = core::tr("room_screen.r_pilot_looks", {why});
        return false;
    }
    looks_page_ = true;
    looks_serial_ = serial;
    return true;
}

bool screen::start_trade(const trade_asked& asked, std::unique_ptr<ui::screen>& page) {
    if (!assets_.trade) {
        failure_ = core::tr("room_screen.r_trade_program_opens_no");
        return false;
    }
    std::string why;
    page = assets_.trade(asked.species, why);
    if (!page) {
        failure_ = core::tr("room_screen.r_trade_species", {std::to_string(asked.species), why});
        return false;
    }
    trade_page_ = true;
    trade_serial_ = asked.serial;
    trader_ = asked.object;
    deals_before_ = assets_.deals ? assets_.deals() : 0;
    return true;
}

bool screen::start_visit(const visit_asked& asked, std::unique_ptr<ui::screen>& page) {
    std::string why = core::tr("room_screen.r_visit_program_opens_no");
    if (assets_.visit) {
        why.clear();
        page = assets_.visit(asked.to, why);
    }
    if (!page) {
        failure_ = core::tr("room_screen.r_visit", {asked.to.room, why});
        return false;
    }
    visit_serial_ = asked.serial;
    return true;
}

void screen::play_tune(ui::screen_context& ctx, std::string_view cue) {
    tune_ = cue == "stop" ? std::string_view(cues::silence) : cue;
    if (assets_.tunes)
        ++*assets_.tunes;
    ctx.play(tune_);
}

// ---- words and choices --------------------------------------------------------------------------

const content::font& screen::font_of(const content::font& own, const std::string& name) const {
    if (name.empty() || !assets_.font)
        return own;
    auto at = fonts_.find(name);
    if (at == fonts_.end())
        at = fonts_.emplace(name, assets_.font(name)).first;
    return at->second ? *at->second : own;
}

const content::font& screen::words_font(const ui::screen_context& ctx, bool small) const {
    return font_of(game_font(ctx, small), assets_.words_in);
}

const content::font& screen::game_font(const ui::screen_context& ctx, bool small) const {
    const auto& cut = small && ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    if (assets_.words.as_cut())
        return cut;
    auto& made = enlarged_[small ? 1 : 0];
    if (!made)
        made = enlarged(cut, assets_.words);
    return *made;
}

screen::box_base screen::base_of(const content::font& font) const {
    // (The measures of the default talk page for the font, in the room's units.)
    box_base b;
    const auto& space = assets_.room->setup().space;
    b.text = std::max(1, font.rows_in_units());
    const int gap = space.height >= 300 ? std::max(2, b.text / 4) : 1;
    b.row = b.text + gap;
    b.margin = std::max(6, space.height / 40);
    b.pad = std::max(3, b.row / 3);
    b.button_h = b.row + 4;
    b.step = b.button_h + 2;
    return b;
}

const screen::shaped& screen::shape_of(const render::renderer& r, const content::font& font,
                                       const ui::theme& colours, const line& said) const {
    if (const auto at = shapes_.find(said.id); at != shapes_.end())
        return at->second;
    // (Measured and wrapped once, as the words come up: they do not change.)
    const auto& space = assets_.room->setup().space;
    const auto b = base_of(font);
    shaped made;
    auto& look = made.look;
    look.pad = b.pad, look.row = b.row, look.text = b.text;
    look.colour = colours.text.number(), look.speaker_colour = colours.highlight.number();
    look.pages_colour = colours.dim.number();
    look.panel = colours.panel.number(), look.frame = colours.frame.number();
    look.speaker = !said.speaker.empty();
    look = ui::apply(look, said.look);
    // (As wide as its longest line needs, up to its `w` or two fifths of the room; as tall as its
    // lines, four at most, and the page count where there are more; never more than the room.)
    const int widest =
        std::min(space.width, said.look.w ? *said.look.w
                                          : std::min(space.width - 2 * b.margin,
                                                     std::max(space.width * 2 / 5, 160)));
    const int frame = 2 * look.pad + 2;
    made.lines = ui::wrap_text(r, font, said.text, std::max(1, widest - frame));
    int need = look.speaker ? r.text_width(font, said.speaker) : 0;
    for (const auto& one : made.lines)
        need = std::max(need, r.text_width(font, one));
    made.w = std::clamp(need + frame + 1, frame + 1, std::max(frame + 1, widest));
    const int shown = std::clamp(static_cast<int>(made.lines.size()), 1, most_lines);
    made.h = 2 * look.pad + (look.speaker ? look.row : 0) + shown * look.row;
    if (static_cast<int>(made.lines.size()) > most_lines)
        made.h += look.text;
    if (said.look.h)
        made.h = *said.look.h;
    made.w = std::max(1, std::min(made.w, space.width));
    made.h = std::max(1, std::min(made.h, space.height));
    look.area = {0, 0, made.w, made.h};
    made.pages = ui::words_box::pages_of(look, made.lines.size());
    return shapes_.emplace(said.id, std::move(made)).first->second;
}

ui::words_box_look screen::speech_look(const render::renderer& r, const content::font& font,
                                       const ui::theme& colours, const line& said) const {
    const auto& d = *assets_.room;
    const auto& space = d.setup().space;
    const auto& made = shape_of(r, font, colours, said);
    auto look = made.look;
    // (Over the place its object says it from, or that it is said at: its foot a little above it,
    // kept in the room.)
    std::pair<int, int> at{space.width / 2, space.height / 2};
    if (said.at)
        at = *said.at;
    else if (said.object >= 0 && said.object < d.count())
        at = d.speaker_place(said.object);
    int x = said.look.x ? *said.look.x : at.first - made.w / 2;
    int y = said.look.y ? *said.look.y : at.second - made.h - base_of(font).pad;
    x = std::clamp(x, 0, std::max(0, space.width - made.w));
    y = std::clamp(y, 0, std::max(0, space.height - made.h));
    look.area = {x, y, made.w, made.h};
    for (int* const colour :
         {&look.colour, &look.speaker_colour, &look.pages_colour, &look.panel, &look.frame})
        *colour = entry_of(*colour);
    return look;
}

ui::placed_answers screen::strip_placed(const ui::screen_context& ctx, const choice_up& up) const {
    const auto& r = ctx.renderer;
    const auto& font = font_of(words_font(ctx), up.look.font);
    const auto& space = assets_.room->setup().space;
    const auto b = base_of(font);
    ui::answer_list_look look;
    // (As wide as its answers need, two thirds of the room at the widest: a longer answer goes on
    // in a second line. Along the bottom, over the small line there where one is up.)
    const int room = std::max(1, space.width - 2 * b.margin);
    look.w = std::min(room, std::max(space.width * 2 / 3, 200));
    look.rows = std::clamp(static_cast<int>(up.answers.size()), 1, most_lines);
    look.button_h = b.button_h, look.step = b.step, look.pad = b.pad, look.text = b.text;
    look.row = b.row, look.inset = std::max(2, b.pad / 2), look.most_h = space.height / 2;
    look.least_w = 10 * b.text;
    look.foot = foot_hint_shown() ? foot_hint_top(ctx) - b.pad : space.height - b.margin;
    look = ui::apply(look, up.look);
    look.rows = std::max(1, look.rows), look.least_w = std::min(look.least_w, look.w);
    if (look.most_h == 0) // (a corner or rows of the box's own: no further than the room)
        look.most_h = std::max(1, look.foot ? *look.foot : space.height - look.y);
    if (up.look.x) {
        if (!up.look.w)
            look.w = std::max(1, std::min(look.w, space.width - b.margin - look.x));
        return strip_.place(r, font, look);
    }
    const auto standing = [&](ui::box_align at, int widest) {
        look.stands = at, look.w = widest, look.least_w = std::min(look.least_w, widest);
        look.x = at == ui::box_align::centre ? (space.width - look.w) / 2
                 : at == ui::box_align::left ? b.margin
                                             : space.width - b.margin - look.w;
        return strip_.place(r, font, look);
    };
    if (strip_stood_ != up.serial) {
        // (In the middle, or to the side where it would be over the face or the words of who
        // speaks there, no wider than half the room where a wider one would be over them at either
        // side: settled as the choice comes up, so that it stays where it is.)
        const auto over = [](const render::rect& a, const render::rect& of) {
            const auto along = [](int p, int size, int q, int length) {
                return static_cast<long long>(
                    std::max(0, std::min(p + size, q + length) - std::max(p, q)));
            };
            return along(a.x, a.w, of.x, of.w) * along(a.y, a.h, of.y, of.h);
        };
        long long least = -1;
        const int widest = look.w;
        const auto hides = [&](ui::box_align at, int w) {
            const auto area = standing(at, w).area;
            long long hidden = 0;
            for (const auto& said : assets_.room->lines()) {
                // (In the words' own font, whatever the menu's is.)
                const auto& words = font_of(words_font(ctx), said.look.font);
                hidden += over(area, speech_look(r, words, ctx.colors, said).area);
                if (said.object < 0 || said.object >= assets_.room->count())
                    continue;
                if (const auto who = assets_.room->bounds(said.object))
                    hidden += over(area, {who->x, who->y, who->w, std::max(1, who->h / 2)});
            }
            if (least < 0 || hidden < least)
                least = hidden, strip_stands_ = at, strip_widest_ = w;
        };
        for (const int w : {widest, std::min(widest, std::max(space.width / 2, 200))})
            for (const auto at : {ui::box_align::centre, ui::box_align::left, ui::box_align::right})
                if (least != 0)
                    hides(at, w);
        strip_stood_ = up.serial;
    }
    return standing(strip_stands_, strip_widest_);
}

std::optional<ui::placed_answers> screen::strip_drawn(const ui::screen_context& ctx) const {
    const auto& up = assets_.room->choice();
    if (!up)
        return std::nullopt;
    return strip_placed(ctx, *up);
}

void screen::show_choice() {
    const auto& up = assets_.room->choice();
    if (!up || up->serial == strip_shown_)
        return;
    strip_shown_ = up->serial;
    std::vector<ui::menu::item> items;
    for (const auto& words : up->answers)
        items.push_back({words, true});
    strip_.set_items(std::move(items));
    // (The default answer is the one chosen as it comes up; a talk's, the one its state names.)
    strip_.select(std::max(0, up->shown_as(up->lit >= 0 ? up->lit : up->fallback)));
}

void screen::answer_choice(ui::screen_context& ctx) {
    auto& d = *assets_.room;
    show_choice();
    const auto up = *d.choice();
    const auto& in = ctx.input;
    const auto number_of = [&](int shown) {
        return shown >= 0 && static_cast<std::size_t>(shown) < up.numbers.size()
                   ? up.numbers[static_cast<std::size_t>(shown)]
                   : up.fallback;
    };
    // (A leave key that does not leave the room takes a script's choice's default.)
    if (in.pressed("room.leave") && up.fallback >= 1) {
        d.answer(up.fallback);
        return;
    }
    // (The one answer there is, "Go on" say, goes on through the pages of the words first.)
    const auto take = [&](int shown) {
        if (up.answers.size() != 1 || !next_page(ctx, false))
            d.answer(number_of(shown));
    };
    int chosen = -1;
    if (strip_.point(in, strip_placed(ctx, up), chosen)) {
        if (chosen >= 0)
            take(chosen);
        return;
    }
    // (Tab and a pad's shoulders go through the answers too, round from the last to the first.)
    const int count = static_cast<int>(strip_.items().size());
    if (count > 0 && (in.pressed("room.next") || in.pressed("room.previous"))) {
        const bool back = in.pressed("room.previous") || in.code_down("key:left_shift") ||
                          in.code_down("key:right_shift");
        strip_.select((strip_.selected() + (back ? count - 1 : 1)) % count);
        return;
    }
    if (strip_.handle(in) == ui::menu::result::chosen)
        take(strip_.selected());
}

bool screen::point_at_pages(ui::screen_context& ctx) {
    const auto& d = *assets_.room;
    const auto& in = ctx.input;
    if (!in.code_pressed("mouse:left") && ui::list_notches(in) == 0)
        return false;
    // (Over the answers a click is theirs, and the wheel too where they scroll.)
    bool wheel = true;
    if (d.choice()) {
        show_choice();
        const auto at = strip_placed(ctx, *d.choice());
        if (ui::inside(at.area, in.pointer_x(), in.pointer_y())) {
            if (in.code_pressed("mouse:left"))
                return false;
            wheel = !at.bar.needed();
        }
    }
    bool turned = false;
    for (const auto& said : d.lines()) {
        const auto& font = font_of(words_font(ctx), said.look.font);
        const int pages = shape_of(ctx.renderer, font, ctx.colors, said).pages;
        if (pages > 1 &&
            pages_[said.id].point(in, ctx.renderer, font,
                                  speech_look(ctx.renderer, font, ctx.colors, said), pages, wheel))
            turned = true;
    }
    return turned;
}

bool screen::next_page(ui::screen_context& ctx, bool skippable) {
    bool turned = false;
    for (const auto& said : assets_.room->lines()) {
        if (skippable && !said.skippable)
            continue;
        const auto& font = font_of(words_font(ctx), said.look.font);
        const int pages = shape_of(ctx.renderer, font, ctx.colors, said).pages;
        if (pages > 1 && pages_[said.id].go_on(pages))
            turned = true;
    }
    return turned;
}

bool screen::failed(room_script::state s) {
    if (s != room_script::state::failed)
        return false;
    if (failure_.empty())
        failure_ = assets_.script->error();
    if (failure_.empty())
        failure_ = core::tr("room_screen.script_failed");
    return true;
}

void screen::stop_voices(audio::cue_player* sound) {
    if (sound)
        for (const auto& [handle, voice] : voices_)
            sound->stop_voice(voice, end_fade_seconds);
    voices_.clear();
}

ui::screen_action screen::finish(ui::screen_context& ctx) {
    over_ = true;
    // (A save held for the room's rest is let go as the room is left: nothing is saved.)
    save_held_ = false;
    auto& d = *assets_.room;
    if (talk_)
        end_talk();
    // (Left by the player or by `r.leave`, its `on_leave` runs; an error runs nothing.)
    if (failure_.empty())
        assets_.script->left(d);
    else
        assets_.script->drop();
    if (failure_.empty() && !assets_.script->error().empty())
        failure_ = assets_.script->error();
    // (A script's own error is told as it is raised. What the room could not do for it is told
    // here.)
    if (!failure_.empty() && assets_.script->error().empty())
        std::fputs(
            core::tr("room_screen.room_closed_because", {assets_.script->name(), failure_}).c_str(),
            stderr);
    for (const auto& order : d.take_sounds())
        if (order.what == sound_order::kind::music)
            play_tune(ctx, order.cue);
    stop_voices(sound_ ? sound_ : ctx.sound);
    if (assets_.script->options().music_stops_after)
        play_tune(ctx, cues::silence);
    if (found_palette_)
        ctx.renderer.set_palette(0,
                                 std::span<const content::rgb>(found_palette_->colors.data(), 256));
    if (assets_.left)
        assets_.left();
    if (assets_.done)
        assets_.done(*this);
    // (Left for another room, by an exit or `r.go_to`: it takes this one's place. One left at
    // its first tick counts on from those before it, up to the technical ceiling.)
    if (failure_.empty() && d.going() && assets_.go) {
        const int chain = d.tick() == 0 ? assets_.chain + 1 : 0;
        std::string why;
        if (chain > ceilings::goes_at_once)
            why = core::tr("room_screen.rooms_have_been_gone_through",
                           {std::to_string(ceilings::goes_at_once)});
        else if (auto next = assets_.go(*d.going(), chain, why))
            return ui::screen_action::replace(std::move(next));
        std::fputs(core::tr("room_screen.room_goes_on_room_which",
                            {assets_.script->name(), d.going()->room, why})
                       .c_str(),
                   stderr);
    }
    return ui::screen_action::pop();
}

void screen::play_sounds(ui::screen_context& ctx) {
    for (auto& order : assets_.room->take_sounds()) {
        switch (order.what) {
        case sound_order::kind::start:
            if (order.cue.empty())
                break;
            if (const auto voice = ctx.start_voice(order.cue); voice != 0) {
                voices_[order.handle] = voice;
                sound_ = ctx.sound;
            }
            break;
        case sound_order::kind::stop:
            if (const auto at = voices_.find(order.handle); at != voices_.end()) {
                ctx.stop_voice(at->second,
                               static_cast<double>(order.fade_ticks) / ticks_per_second);
                voices_.erase(at);
            }
            break;
        case sound_order::kind::music:
            play_tune(ctx, order.cue);
            break;
        }
    }
    // (A voice that has ended by itself is let go.)
    for (auto at = voices_.begin(); at != voices_.end();)
        at = ctx.sound && !ctx.voice_playing(at->second) ? voices_.erase(at) : std::next(at);
}

void screen::drop_pending() {
    if (pending_walk_ != 0)
        static_cast<void>(assets_.room->take_walk_end(pending_walk_));
    pending_walk_ = 0;
    pending_act_ = -1;
}

int screen::walking_player() const {
    // (A hidden player's actor is walked by no click.)
    const auto& d = *assets_.room;
    const int player = d.player();
    return player >= 0 && d.walks() && d.at(player).record.shown ? player : -1;
}

void screen::walk_player(int x, int y) {
    auto& d = *assets_.room;
    const int player = walking_player();
    if (player < 0)
        return;
    // (Past the ceiling of walks in a tick, the click goes nowhere.)
    if (d.walk(player, x, y, false))
        drop_pending();
}

bool screen::walk_by_arrows(const ui::screen_context& ctx) {
    auto& d = *assets_.room;
    const int player = walking_player();
    if (!assets_.arrows_walk || player < 0)
        return false;
    if (d.arrows_of_script()) {
        d.steer(player, 0, 0); // (one the arrows walked as the script took them stands)
        return false;
    }
    // (Held, or pressed and let go within the tick.)
    const auto& in = ctx.input;
    const auto held = [&in](const char* action) {
        return in.down(action) || in.pressed(action) ? 1 : 0;
    };
    int across = held("ui.right") - held("ui.left");
    int down = held("ui.down") - held("ui.up");
    // (One held as the actor was sent to what is nearest lets it go there, until it is let go or
    // another is pressed.)
    if (arrows_wait_) {
        arrows_wait_ = (across != 0 || down != 0) && !in.pressed("ui.left") &&
                       !in.pressed("ui.right") && !in.pressed("ui.up") && !in.pressed("ui.down");
        if (arrows_wait_)
            across = down = 0;
    }
    if (across != 0 || down != 0) {
        drop_pending();
        // (What was pointed at is let go: the act key then finds what the actor has come to.)
        pointed_ = -1;
        by_keys_ = true;
    }
    d.steer(player, across, down);
    return true;
}

int screen::nearest_thing() const {
    const auto& d = *assets_.room;
    const int player = walking_player();
    if (player < 0)
        return -1;
    const auto& me = d.at(player).record;
    int nearest = -1;
    long long least = 0;
    for (const int index : d.key_order()) {
        const auto& to = d.at(index).record.walk_to;
        const auto b = d.bounds(index);
        if (index == player || (!to && !b))
            continue;
        const long long dx = (to ? to->first : b->x + b->w / 2) - static_cast<long long>(me.x);
        const long long dy = (to ? to->second : b->y + b->h / 2) - static_cast<long long>(me.y);
        if (const auto far = dx * dx + dy * dy; nearest < 0 || far < least)
            nearest = index, least = far;
    }
    return nearest;
}

int screen::near_thing() const {
    const auto& d = *assets_.room;
    const int player = walking_player();
    if (!assets_.keys_play || player < 0 || d.arrows_of_script())
        return -1;
    // (Near: no farther than twice the actor's height from where a click would send the actor, or
    // from where the thing stands.)
    std::int64_t least = std::int64_t{2} * d.height_of(player) * 256;
    int nearest = -1;
    for (const int index : d.key_order()) {
        if (index == player)
            continue;
        const auto& thing = d.at(index);
        std::int64_t far = std::numeric_limits<std::int64_t>::max();
        if (const auto& to = thing.record.walk_to)
            far = d.distance_to(player, to->first, to->second);
        if (thing.figure)
            far = std::min(far, d.distance_to(player, thing.record.x, thing.record.y));
        else if (const auto b = d.bounds(index); b && !thing.record.walk_to)
            far = d.distance_to(player, b->x + b->w / 2, b->y + b->h);
        if (far < least || (far == least && nearest < 0))
            least = far, nearest = index;
    }
    return nearest;
}

int screen::near_shown() const {
    const auto& d = *assets_.room;
    return assets_.script->blocking() || d.choice() || static_cast<bool>(talk_) || pending_act_ >= 0
               ? -1
               : near_thing();
}

void screen::act(int index) {
    auto& d = *assets_.room;
    if (index < 0 || index >= d.count() || !d.pointable(index))
        return;
    const int player = walking_player();
    const auto& to = d.at(index).record.walk_to;
    if (player >= 0 && to) {
        // (A walk refused, past a ceiling of walks in a tick, does nothing: neither the walk
        // nor the act.)
        auto walk = d.walk(player, to->first, to->second, true);
        if (!walk)
            return;
        drop_pending();
        pending_act_ = index;
        pending_walk_ = *walk;
        // (Where it stands there already, it is acted on at once.)
        if (!d.walk_up(*walk))
            arrive();
        return;
    }
    act_now(index);
}

void screen::arrive() {
    auto& d = *assets_.room;
    const int index = pending_act_;
    const auto how = d.take_walk_end(pending_walk_);
    pending_act_ = -1;
    pending_walk_ = 0;
    if (how == walk_end::short_of && index >= 0 && index < d.count())
        short_of_.push_back(d.at(index).record.id);
    if (!how || *how == walk_end::stopped || index < 0 || index >= d.count() || !d.pointable(index))
        return;
    // (The actor turns to it: the way its `facing` says, or toward the middle of its area.)
    if (const int player = d.player(); player >= 0) {
        if (const auto& way = d.at(index).record.walk_facing)
            d.face(player, *way);
        else if (const auto b = d.bounds(index))
            d.face_toward(player, b->x + b->w / 2, b->y + b->h / 2);
    }
    act_now(index);
}

void screen::act_now(int index) {
    auto& d = *assets_.room;
    if (index < 0 || index >= d.count() || !d.pointable(index))
        return;
    if (assets_.clicked)
        assets_.clicked(d.at(index).record.id);
    // (An exit leaves the room, back or on to another: its `on_click` is not run.)
    if (const auto& exit = d.at(index).record.exit) {
        if (exit->leave && assets_.alone)
            pause_asked_ = true;
        else if (exit->leave)
            d.leave();
        else
            d.go_to({exit->room, exit->entry, {}});
        return;
    }
    bool taken = false;
    static_cast<void>(failed(assets_.script->click(d, index, taken)));
}

bool screen::act_on(int index) {
    if (!waits_for_player() || index < 0 || index >= assets_.room->count() ||
        !assets_.room->pointable(index))
        return false;
    pointed_ = index;
    by_keys_ = true;
    act(index);
    return true;
}

void screen::click_at(int x, int y) {
    auto& d = *assets_.room;
    point_under(x, y);
    if (d.hit(x, y) >= 0)
        act(pointed_);
    else
        walk_player(x, y);
}

void screen::point_under(int x, int y) {
    const auto& d = *assets_.room;
    const int under = d.hit(x, y);
    // (Where the arrows are the script's, what is pointed at stays so until something else is.)
    if (under < 0 && pointed_ >= 0 && d.arrows_of_script())
        return;
    pointed_ = under;
    by_keys_ = false;
}

void screen::answer_alone() {
    auto& d = *assets_.room;
    const auto& up = *d.choice();
    if (up.numbers.empty())
        return;
    int taken = up.fallback >= 0 ? up.fallback : up.numbers.front();
    if (answers_used_ < assets_.answers->size()) {
        const int asked = (*assets_.answers)[answers_used_++];
        if (up.shown_as(asked) >= 0)
            taken = asked;
    } else if (up.talk) {
        // A talk may come back to its offers (a question answered, then the same offers again):
        // each is taken in turn, or a talk whose first offer comes back would never end.
        const auto times = [&](int number) {
            return std::ranges::count_if(met_, [&](const choice_met& met) {
                return met.taken == number && met.words == up.answers;
            });
        };
        taken = *std::ranges::min_element(up.numbers, {}, times);
    }
    met_.push_back({taken, up.numbers, up.answers});
    d.answer(taken);
}

void screen::point(ui::screen_context& ctx) {
    auto& d = *assets_.room;
    const auto& in = ctx.input;
    const auto order = d.key_order();
    // The pointer points at what is under it: tried again at every tick (what is under it moves,
    // hides, shows and changes too), unless the keys chose since it last moved.
    if (!by_keys_ || in.pointer_dx() != 0 || in.pointer_dy() != 0)
        point_under(in.pointer_x(), in.pointer_y());
    const bool arrows_walk = walk_by_arrows(ctx);
    // (The arrows go through the things, unless they walk the player's actor or are the script's.)
    const bool arrows_point = !arrows_walk && !d.arrows_of_script();
    // The keys go from one thing to the next (Shift with Tab: back).
    int way = 0;
    if (in.pressed("room.next"))
        way = in.code_down("key:left_shift") || in.code_down("key:right_shift") ? -1 : 1;
    else if (in.pressed("room.previous") ||
             (arrows_point && (in.pressed("ui.left") || in.pressed("ui.up"))))
        way = -1;
    else if (arrows_point && (in.pressed("ui.right") || in.pressed("ui.down")))
        way = 1;
    if (way != 0 && !order.empty()) {
        const auto at = std::ranges::find(order, pointed_);
        if (at == order.end()) {
            pointed_ = way > 0 ? order.front() : order.back();
        } else {
            const auto n = static_cast<long long>(order.size());
            const long long next = ((at - order.begin()) + way + n) % n;
            pointed_ = order[static_cast<std::size_t>(next)];
        }
        by_keys_ = true;
    }
    // (The keys that play the actor. One with Alt held is the program's.)
    if (arrows_walk && assets_.keys_play && !in.code_down("key:left_alt") &&
        !in.code_down("key:right_alt")) {
        if (in.pressed("room.act_near")) {
            if (const int near = near_thing(); near >= 0) {
                pointed_ = near;
                by_keys_ = true;
                arrows_wait_ = true;
                act(near);
            }
            return;
        }
        if (in.pressed("room.jump")) {
            // (The space bar is the act key's too: here it is the jump's. A click still counts.)
            d.jump(walking_player());
            if (!in.code_pressed("mouse:left"))
                return;
        }
    }
    if (!in.pressed("room.act"))
        return;
    if (in.code_pressed("mouse:left")) {
        // (A click acts on what is under the pointer; where nothing is, it walks the player's
        // actor there, in a room with one.)
        point_under(in.pointer_x(), in.pointer_y());
        if (d.hit(in.pointer_x(), in.pointer_y()) >= 0)
            act(pointed_);
        else
            walk_player(in.pointer_x(), in.pointer_y());
    } else if (pointed_ >= 0 && d.pointable(pointed_)) {
        act(pointed_);
    } else if (!order.empty()) {
        // (With nothing chosen, the key chooses the first, or, where the arrows walk, the nearest.)
        const int near = arrows_walk ? nearest_thing() : -1;
        pointed_ = near >= 0 ? near : order.front();
        by_keys_ = true;
    }
}

void screen::hear_keys(const ui::screen_context& ctx) {
    // (The room's own keys went first: what one of them began, or the way out it took, goes before
    // the script's. A key with Alt held is the program's, as over the chart and a cockpit.)
    auto& script = *assets_.script;
    auto& d = *assets_.room;
    const auto& in = ctx.input;
    if (in.code_down("key:left_alt") || in.code_down("key:right_alt"))
        return;
    for (const auto& name : script.keys()) {
        if (script.blocking() || d.leaving() || pause_asked_ || !failure_.empty())
            return;
        if (!in.pressed(name))
            continue;
        // (The player's actor goes on to where it was sent, but acts on nothing there.)
        drop_pending();
        static_cast<void>(failed(script.key(d, name)));
    }
}

bool screen::at_rest() const {
    const auto& d = *assets_.room;
    return begun_ && !over_ && !assets_.script->blocking() && !d.choice() && !talk_ &&
           !talk_page_ && !trade_page_ && !looks_page_ && visit_serial_ == 0 && !d.talking() &&
           !d.leaving() && pending_act_ < 0;
}

bool screen::asks_player() const {
    return assets_.room->choice().has_value() || static_cast<bool>(talk_);
}

nlohmann::json screen::kept() const {
    nlohmann::json args = nlohmann::json::object();
    if (!assets_.arguments.empty())
        args = nlohmann::json::parse(assets_.arguments, nullptr, false);
    if (args.is_discarded())
        args = nlohmann::json::object();
    return {{"name", assets_.script->name()},
            {"args", std::move(args)},
            {"state", kept_json(assets_.room->kept())}};
}

void screen::ask_to_save() {
    std::string refusal;
    if (assets_.files && at_rest())
        assets_.files(true, kept(), nullptr, refusal);
}

std::optional<ui::screen_action> screen::file_keys(ui::screen_context& ctx) {
    if (!assets_.files)
        return std::nullopt;
    if (*loaded_)
        return ui::screen_action::restart(std::move(*loaded_));
    const auto& in = ctx.input;
    const bool alt = in.down("flight.alt");
    bool saving = alt && in.pressed("flight.guided_missile");
    const bool loading = !saving && alt && in.pressed("flight.load");
    // (A save asked for while a handler blocks is held, and taken as the room comes to rest.)
    if (saving && !at_rest()) {
        save_held_ = true;
        return std::nullopt;
    }
    if (!saving && !loading && save_held_ && at_rest())
        saving = true;
    // (Save game, chosen in the Pause menu over the room.)
    if (const auto asked = std::exchange(paused_, nullptr);
        asked && asked->what == screens::pause_request::choice::save)
        saving = true;
    if (!saving && !loading)
        return std::nullopt;
    // (The load key, or the save taken, lets a held save go.)
    save_held_ = false;
    std::string refusal;
    if (auto dialog = assets_.files(saving, saving ? kept() : nlohmann::json(), loaded_, refusal))
        return ui::screen_action::push(std::move(dialog));
    // (Refused: the game's words say why, over the room, for three seconds.)
    if (!refusal.empty()) {
        auto& d = *assets_.room;
        if (refused_ != 0)
            d.clear_caption(refused_);
        caption said;
        said.text = refusal;
        said.x = d.setup().space.width / 2;
        said.y = 8;
        said.align = sequence::align::centre;
        said.until = d.tick() + 3 * ticks_per_second;
        if (auto made = d.add_caption(std::move(said)))
            refused_ = *made;
    }
    return std::nullopt;
}

// ---- photo mode ---------------------------------------------------------------------------------

namespace {
/// The closest the picture is looked at, percent, and one step of the way.
constexpr int closest_zoom = 400, zoom_by = 25;
} // namespace

int screen::shown_per_unit() const {
    return assets_.presentation
               ? std::max(1, assets_.presentation->pixels_per_unit(assets_.room->setup().space))
               : 1;
}

std::optional<render::rect> screen::photo_part() const {
    if (!photo_)
        return std::nullopt;
    const auto& space = assets_.room->setup().space;
    const int w = space.width * 100 / photo_->zoom, h = space.height * 100 / photo_->zoom;
    return render::rect{std::clamp(static_cast<int>(photo_->x / 256) - w / 2, 0, space.width - w),
                        std::clamp(static_cast<int>(photo_->y / 256) - h / 2, 0, space.height - h),
                        w, h};
}

ui::screen_action screen::photo_update(ui::screen_context& ctx) {
    const auto& in = ctx.input;
    if (in.pressed("camera.leave") || in.pressed("flight.cinematic_next")) {
        photo_.reset();
        photo_banner_.hide();
        return ui::screen_action::none();
    }
    photo_banner_.step();
    auto& p = *photo_;
    const auto& space = assets_.room->setup().space;
    const auto held = [&](const char* action) { return in.down(action) || in.pressed(action); };
    const auto axis = [&](const char* more, const char* less) {
        return (held(more) ? 1 : 0) - (held(less) ? 1 : 0);
    };
    // The lens: a step for each press of its keys or notch of the wheel, and on while held.
    const int closer = axis("flight.surge_forward", "flight.surge_back");
    p.zoom_held = closer != 0 ? p.zoom_held + 1 : 0;
    const auto notches = [&](const char* action) {
        int n = 0;
        for (const auto& code : in.bound().codes(action))
            n += in.times_pressed(code);
        return n > 0 || !in.pressed(action) ? n : 1;
    };
    int steps = notches("camera.zoom_in") - notches("camera.zoom_out");
    if (p.zoom_held == 1 || (p.zoom_held > screens::photo_step_wait / 2 &&
                             p.zoom_held % screens::photo_step_every == 0))
        steps += closer;
    p.zoom = std::clamp(p.zoom + steps * zoom_by, 100, closest_zoom);

    // Moving over the picture: the thrusters, the turn keys, the mouse and the stick, a part of
    // what is shown a tick.
    const std::int64_t step = std::int64_t{space.width} * 256 * 100 / p.zoom / 90;
    const int across = std::clamp(
        axis("flight.sway_right", "flight.sway_left") + axis("flight.right", "flight.left"), -1, 1);
    const int up = std::clamp(axis("flight.heave_up", "flight.heave_down") +
                                  axis("flight.pitch_up", "flight.pitch_down"),
                              -1, 1);
    p.x += across * step;
    p.y -= up * step;
    p.x += std::int64_t{in.mouse_steer_fine_dx()} * space.width * 100 / p.zoom / 320;
    p.y += std::int64_t{in.mouse_steer_fine_dy()} * space.width * 100 / p.zoom / 320;
    const auto pushed = [&](int v) { return std::abs(v) > 16 ? step * v / 127 : 0; };
    p.x += pushed(in.stick_x());
    p.y += pushed(in.stick_y());
    // (The middle stays where the part shown is inside the picture.)
    const std::int64_t half_w = std::int64_t{space.width} * 128 * 100 / p.zoom,
                       half_h = std::int64_t{space.height} * 128 * 100 / p.zoom;
    p.x = std::clamp(p.x, half_w, std::int64_t{space.width} * 256 - half_w);
    p.y = std::clamp(p.y, half_h, std::int64_t{space.height} * 256 - half_h);

    if (in.pressed("camera.save")) {
        const int per_unit = screens::save_pixels_per_unit(shown_per_unit(), space);
        const auto picture =
            screens::resampled(room_picture(ctx, per_unit), *photo_part(), per_unit,
                               space.width * per_unit, space.height * per_unit);
        screens::keep_photo(*assets_.camera_choice, picture, photo_banner_, assets_.views->banner);
    }
    return ui::screen_action::none();
}

content::image screen::room_picture(ui::screen_context& ctx, int per_unit) {
    picture_only_ = true;
    picture_per_unit_ = per_unit;
    auto picture = screens::picture_at(ctx, assets_.room->setup().space, per_unit,
                                       [this](ui::screen_context& to_file) { draw(to_file); });
    picture_only_ = false;
    picture_per_unit_ = 0;
    return picture;
}

void screen::draw_photo(ui::screen_context& ctx) {
    const auto& space = assets_.room->setup().space;
    const int per_unit = shown_per_unit();
    const auto part = *photo_part();
    const bool new_size = photo_->shown_per_unit != per_unit;
    if (new_size || photo_->whole.pixels.empty())
        photo_->whole = room_picture(ctx, per_unit);
    const auto& was = photo_->shown_part;
    if (new_size || was.x != part.x || was.y != part.y || was.w != part.w || was.h != part.h) {
        photo_->shown = screens::resampled(photo_->whole, part, per_unit, space.width * per_unit,
                                           space.height * per_unit);
        // (A renderer of 256 colours draws no picture in full colour.)
        if (!ctx.renderer.draws_full_colour()) {
            nearest_entries entries(ctx.renderer.palette());
            photo_->shown = in_entries(photo_->shown, entries);
        }
        photo_->shown_part = part;
        photo_->shown_per_unit = per_unit;
    }
    ctx.renderer.draw_sprite_scaled({}, 0, 0, space.width, space.height, photo_->shown);
    screens::draw_name(ctx, photo_banner_, assets_.views->banner, ctx.colors.text.number());
}

ui::screen_action screen::update(ui::screen_context& ctx) {
    if (over_)
        return ui::screen_action::pop();
    if (photo_)
        return photo_update(ctx);
    if (begun_ && ctx.input.pressed("flight.cinematic_next") &&
        screens::free_camera_offered(assets_.views.get(), assets_.camera_choice.get())) {
        const auto& space = assets_.room->setup().space;
        photo_ = std::make_unique<photo_state>();
        photo_->x = std::int64_t{space.width} * 128;
        photo_->y = std::int64_t{space.height} * 128;
        screens::show_name(photo_banner_, assets_.views->banner, assets_.camera_choice.get(),
                           core::tr(screens::photo_mode_name));
        return ui::screen_action::none();
    }
    auto& d = *assets_.room;
    auto& script = *assets_.script;
    const hearing_scope hearing(d, ctx.input);
    // (The save and load keys, where the game has them: the room, as it stands at rest, is kept.)
    if (begun_)
        if (auto opened = file_keys(ctx))
            return std::move(*opened);
    if (!begun_) {
        begun_ = true;
        if (assets_.entered)
            assets_.entered();
        const auto& music = script.options().music;
        if (music != "keep")
            play_tune(ctx, music == "silence" ? "stop" : music);
        if (failed(script.begin(d)))
            return finish(ctx);
    } else {
        if (script.options().skips) {
            // (A room that is watched: any of the keys that act or leave goes on to its end.)
            const bool asked = ctx.input.pressed("room.leave") || ctx.input.pressed("room.act") ||
                               !clicks_.empty();
            clicks_.clear();
            if (asked && failed(script.skip(d)))
                return finish(ctx);
        } else if (std::exchange(pause_asked_, false)) {
            if (auto opened = open_pause(); opened.what != ui::screen_action::kind::none)
                return opened;
        } else if (ctx.input.pressed("room.leave") && kept_in()) {
            // (Held in the room: the key skips what may be skipped, else it opens the Pause menu.)
            if (d.may_skip()) {
                d.skip_held();
                d.skip_lines();
            } else if (auto opened = open_pause(); opened.what != ui::screen_action::kind::none) {
                return opened;
            }
        } else if (ctx.input.pressed("room.leave") && script.options().leave_by_key) {
            return finish(ctx);
        }
        if (ctx.input.pressed("room.act") && d.may_skip() && script.blocking() && !d.choice() &&
            !talk_)
            d.skip_held();
        // (A room that was over this one has played a tune of its own: this one's comes back.)
        if (const auto before = std::exchange(tunes_before_, std::nullopt);
            before && *before != *assets_.tunes && !tune_.empty())
            play_tune(ctx, std::string(tune_));
        // (The room visited has been left: the thread that went there goes on.)
        if (const auto visited = std::exchange(visit_serial_, 0); visited != 0)
            d.visit_ended(visited);
        // (A talk on its own page has ended as the room comes back.)
        if (std::exchange(talk_page_, false))
            d.talk_ended(talk_serial_);
        // (The page of the pilot's looks has closed: the pilot stands there in what was kept.)
        if (std::exchange(looks_page_, false)) {
            const bool changed = looks_kept_->has_value();
            if (changed)
                if (auto worn = d.wear(std::move(**looks_kept_)); !worn) {
                    failure_ = core::tr("room_screen.r_pilot_looks", {worn.error().message});
                    return finish(ctx);
                }
            looks_kept_.reset();
            d.looks_ended(looks_serial_, changed);
        }
        // (The trade page has closed as the room comes back: its trader is told, then the thread
        // that asked for it goes on with the deals made.)
        if (std::exchange(trade_page_, false)) {
            const auto made = assets_.deals ? assets_.deals() - deals_before_ : 0;
            const int deals = static_cast<int>(std::min<std::uint64_t>(made, 2147483647));
            if (trader_ >= 0 && failed(script.traded(d, trader_, "close", deals)))
                return finish(ctx);
            d.trade_ended(trade_serial_, deals);
        }
        if (!d.leaving() && failed(script.run(d)))
            return finish(ctx);
    }
    if (!d.leaving()) {
        // (The arrows walk nobody while they are another's: a handler's, or a choice's.)
        if (const int player = d.player(); player >= 0 && (script.blocking() || d.choice()))
            d.steer(player, 0, 0);
        if (d.choice() && assets_.answers) {
            answer_alone();
        } else if (script.blocking() && !assets_.answers && point_at_pages(ctx)) {
            // (The wheel or a click turned a page of the words.)
        } else if (d.choice()) {
            answer_choice(ctx);
        } else if (script.blocking() && assets_.answers) {
            d.skip_lines();
        } else if (script.blocking()) {
            // (The speech-skip key ends the words a handler that blocks waits on, once their last
            // page is up; until then it turns to the next.)
            if (ctx.input.pressed("room.act") && !next_page(ctx, true))
                d.skip_lines();
        } else if (!clicks_.empty() && pending_act_ < 0) {
            const auto [x, y] = clicks_.front();
            clicks_.erase(clicks_.begin());
            click_at(x, y);
        } else {
            const auto walk_before = pending_walk_;
            point(ctx);
            // (A walk to a thing just begun is what the key did: its act is not dropped for the
            // script's.)
            if (pending_walk_ == 0 || pending_walk_ == walk_before)
                hear_keys(ctx);
        }
        // (Left and Right, Page Up and Page Down turn the pages of words that have more than one:
        // while a handler blocks, as the arrows go through the objects otherwise.)
        if (script.blocking())
            for (const auto& said : d.lines()) {
                auto& box = pages_[said.id];
                box.handle(ctx.input);
                const auto& made = shape_of(ctx.renderer, font_of(words_font(ctx), said.look.font),
                                            ctx.colors, said);
                box.hold(made.pages);
                // (Words that go on by themselves have their pages turned evenly over their time.)
                if (said.turned_from >= 0 && said.until > said.turned_from &&
                    (d.tick() - said.turned_from) * made.pages >=
                        (said.until - said.turned_from) * (box.page() + 1))
                    static_cast<void>(box.go_on(made.pages));
            }
    }
    // A talk a script asked for: shown in the room, or on its own page over it.
    std::unique_ptr<ui::screen> page;
    if (auto asked = d.take_talk(); asked && !d.leaving())
        if (!start_talk(ctx, *asked, page))
            return finish(ctx);
    // The page of the pilot's looks a script asked for: over the room.
    if (const auto asked = d.take_looks(); asked && !d.leaving() && !page)
        if (!start_looks(*asked, page))
            return finish(ctx);
    // A trade page a script asked for: over the room.
    if (auto asked = d.take_trade(); asked && !d.leaving() && !page) {
        if (!start_trade(*asked, page))
            return finish(ctx);
        if (trader_ >= 0 && failed(script.traded(d, trader_, "open", 0)))
            return finish(ctx);
    }
    if (talk_) {
        auto next = talk_.update(ctx);
        // (A game loaded or the program left from the talk: the room goes with the rest.)
        if (next.through.what != ui::screen_action::kind::none)
            return std::move(next.through);
        if (next.over)
            end_talk();
        // (A page of the talk's, a room among them, opens over this one: the talk goes on as it
        // is left.)
        if (next.page)
            page = std::move(next.page);
    }
    // Another room a script visits: over this one. (After the talk, whose page would take its
    // place: the visit then waits for that to close.)
    if (!page && !d.leaving())
        if (const auto asked = d.take_visit(); asked && !start_visit(*asked, page))
            return finish(ctx);
    if (!failure_.empty())
        return finish(ctx);
    if (failure_.empty() && !d.fault().empty())
        failure_ = d.fault();
    if (!failure_.empty())
        return finish(ctx);
    // (What the script points at, as the keys do.)
    if (const auto at = d.take_point()) {
        pointed_ = *at;
        by_keys_ = true;
    }
    if (pointed_ >= 0 && (pointed_ >= d.count() || !d.pointable(pointed_)))
        pointed_ = -1;
    // The names the frames fire: those of the tags begun at this tick, then, the sprites a tick
    // on, those of the frames that come up at the next.
    for (int part = 0; part < 2 && !d.leaving(); ++part) {
        if (part == 1) {
            d.step();
            // (The player's actor has come to what it was sent to act on.)
            if (pending_walk_ != 0 && !d.walk_up(pending_walk_) && !script.blocking())
                arrive();
            if (!failure_.empty())
                return finish(ctx);
        }
        if (const auto events = d.take_events(); !events.empty())
            if (failed(script.frame_events(d, events)))
                return finish(ctx);
        if (!d.fault().empty()) {
            failure_ = d.fault();
            return finish(ctx);
        }
    }
    for (const auto& [choice, answer] : d.take_answers_told())
        if (assets_.chose)
            assets_.chose(choice, answer);
    show_choice();
    // (What is kept of words that have gone goes with them.)
    if (pages_.size() > d.lines().size() || shapes_.size() > d.lines().size()) {
        std::set<std::int64_t> up;
        for (const auto& said : d.lines())
            up.insert(said.id);
        std::erase_if(pages_, [&up](const auto& kept) { return !up.contains(kept.first); });
        std::erase_if(shapes_, [&up](const auto& kept) { return !up.contains(kept.first); });
    }
    play_sounds(ctx);
    if (d.leaving())
        return finish(ctx);
    if (page) {
        if (assets_.tunes)
            tunes_before_ = *assets_.tunes;
        // (A page that leaves the room in view draws it behind itself, without its words.)
        page->opens_over({d.setup().space,
                          [this](ui::screen_context& on) {
                              picture_only_ = true;
                              draw(on);
                              picture_only_ = false;
                          },
                          [this](const ui::screen_context& on) -> const content::font& {
                              return game_font(on);
                          }});
        return ui::screen_action::push(std::move(page));
    }
    return ui::screen_action::none();
}

void screen::look_out() {
    panes_.emplace();
    if (!assets_.outside)
        return;
    for (const auto& [window, glass] : assets_.windows) {
        const auto [width, height] = view_size(window);
        const auto view = assets_.outside(window, width, height);
        if (!view)
            continue;
        const auto& made = panes_->emplace_back(glazed(window, *view, glass.get()));
        // (What the backdrop has painted there is not to come back with a walk-behind.)
        for (auto& wb : behinds_) {
            auto& p = wb.picture;
            const int left = std::max(made.x, wb.x), top = std::max(made.y, wb.y);
            const int right = std::min(made.x + made.picture.width, wb.x + p.width);
            const int foot = std::min(made.y + made.picture.height, wb.y + p.height);
            const auto bpp = static_cast<std::size_t>(p.bytes_per_pixel());
            for (int y = top; y < foot; ++y)
                for (int x = left; x < right; ++x) {
                    const auto from = static_cast<std::size_t>(y - made.y) *
                                          static_cast<std::size_t>(made.picture.width) +
                                      static_cast<std::size_t>(x - made.x);
                    const auto to =
                        static_cast<std::size_t>(y - wb.y) * static_cast<std::size_t>(p.width) +
                        static_cast<std::size_t>(x - wb.x);
                    if (made.picture.pixels[from * 4 + 3] >= 128)
                        std::fill_n(p.pixels.data() + to * bpp, bpp, std::uint8_t{0});
                }
        }
    }
}

namespace {
/// The entries the palette pictures of `sheet` and its layers are drawn in.
std::bitset<256> entries_drawn(const animation::sprite_sheet& sheet) {
    std::bitset<256> used;
    for (const auto& frame : sheet.frames)
        used |= ui::entries_used(frame.picture);
    for (const auto& layer : sheet.layers)
        if (layer.sheet)
            used |= entries_drawn(*layer.sheet);
    return used;
}
} // namespace

void screen::place_colours(render::renderer& r) {
    places_now_ = nullptr;
    if (r.draws_own_colours()) // (which draws them as they are)
        return;
    const auto& d = *assets_.room;
    std::vector<int> colours{assets_.colour};
    // (Photo mode's picture has no words.)
    if (!picture_only_) {
        for (const auto& c : d.captions())
            colours.push_back(c.colour);
        const auto take = [&](ui::box_record look) {
            for (const int* const colour : ui::colours_of(look))
                colours.push_back(*colour);
        };
        for (const auto& said : d.lines())
            take(said.look);
        if (d.choice())
            take(d.choice()->look);
    }
    if (std::ranges::none_of(colours, ui::is_own_colour))
        return;
    if (!backdrop_entries_) {
        backdrop_entries_ =
            assets_.backdrop ? ui::entries_used(*assets_.backdrop) : std::bitset<256>();
        for (const auto& pane : *panes_) // (made once, as the backdrop is)
            *backdrop_entries_ |= ui::entries_used(pane.picture);
    }
    auto used = *backdrop_entries_;
    for (int i = 0; i < d.count(); ++i) {
        const auto& o = d.at(i);
        if (!o.sheet)
            continue;
        const auto [at, fresh] = sheet_entries_.try_emplace(o.sheet);
        if (fresh)
            at->second = entries_drawn(*o.sheet);
        used |= at->second;
        const auto dyed = d.setup().dyes.find(o.record.sprite);
        if (dyed == d.setup().dyes.end())
            continue;
        // (A cloth dyed with no palette takes nothing from it.)
        const auto& table = dyed->second.table;
        const auto& runs = dyed->second.runs;
        for (std::size_t entry = 1; entry < table.size(); ++entry)
            if (at->second.test(entry))
                used.set(table[entry]);
        // (A sprite in full colour takes the dye's own colours from the palette.)
        for (const auto& [first, count] : runs)
            for (int entry = std::max(0, first); entry < std::min(256, first + count); ++entry)
                used.set(table[static_cast<std::size_t>(entry)]);
    }
    places_now_ = &places_.in(r.palette(), used, std::move(colours));
    places_now_->show(r);
}

const screen::made_ready* screen::ready_for(const render::renderer& r) {
    if (!assets_.backdrop || assets_.backdrop->format != content::pixel_format::rgba8 ||
        !assets_.backdrop->valid())
        return nullptr;
    if (r.draws_full_colour() && !half_clear_)
        return nullptr;
    const auto& colours = r.palette();
    auto& kept = r.draws_full_colour() ? ready_full_ : ready_entries_;
    if (kept && kept->colours.colors == colours.colors)
        return &*kept;
    kept.emplace();
    kept->colours = colours;
    const auto make = [&](const auto& readied) {
        kept->backdrop = readied(*assets_.backdrop);
        for (const auto& wb : behinds_)
            kept->behinds.push_back(readied(wb.picture));
    };
    if (r.draws_full_colour()) {
        make([&](content::image picture) {
            lay_on(picture, ui::rgb_in(colours, entry_of(assets_.colour)));
            return picture;
        });
    } else {
        nearest_entries entries(colours);
        make([&](const content::image& picture) { return in_entries(picture, entries); });
    }
    return &*kept;
}

std::optional<particle_amount> screen::particles_wanted() const {
    // (A picture of the palette's colours alone has no place for what is half clear.)
    if (emitters_.empty() || !assets_.presentation || !assets_.presentation->draws_meshes())
        return std::nullopt;
    const bool card = assets_.presentation->meshes_on_gpu();
    const auto level = settings::lights_drawn(
        assets_.lights ? *assets_.lights : settings::lights_choice::automatic, card);
    if (level == settings::lights_choice::off || assets_.lighting->particles <= 0)
        return std::nullopt;
    // (High has twice as many as Medium, as in a 3D scene.)
    const bool high = level == settings::lights_choice::high;
    particle_amount out;
    out.density = assets_.lighting->particles / 100.0 * (high ? 2 : 1);
    out.most = !card ? present::software_particles : high ? 4000 : 1000;
    out.per_unit = picture_per_unit_ > 0 ? picture_per_unit_ : shown_per_unit();
    out.density =
        density_held(emitters_, assets_.lighting->effects, assets_.room->setup().space, out);
    return out;
}

void screen::draw_particles(render::renderer& r, const emitter_group& group,
                            const particle_amount& amount) {
    auto marks = marks_of(group, assets_.lighting->effects, assets_.room->tick(), ticks_per_second,
                          amount.density, amount.per_unit);
    particles_drawn_ += marks.size();
    // (A renderer keeps the last layer put in for the card to draw, and draws those before it at
    // once: only the group in front is the card's. That one is put in whole, and though it is empty
    // at this tick, so that the card is not sent what lies over it anew each time a drip begins or
    // ends. The processor draws no more of a picture than the particles are on.)
    const bool the_cards =
        !picture_only_ && &group == &emitters_.back() && assets_.presentation->meshes_on_gpu();
    const auto on = the_cards ? group.reach : trimmed(group.reach, amount.per_unit, marks);
    if (on.w <= 0 || on.h <= 0)
        return;
    put_marks(particle_layer_, on, amount.per_unit, std::move(marks));
    r.place_layer({}, on.x, on.y, on.w, on.h, particle_layer_);
}

const figure_shape& screen::figure_of(const director::object& o) {
    if (o.live)
        return o.live->of->shape;
    const auto found = figures_.find(o.sheet);
    return found != figures_.end()
               ? found->second
               : figures_.emplace(o.sheet, figure_shape_of(*o.sheet)).first->second;
}

live_look screen::live_look_for(const render::renderer& r, content::palette& colours) const {
    const auto& camera = assets_.room->setup().camera;
    live_look out;
    if (camera.fine)
        out.per_unit = std::max(1, r.pixels_per_unit());
    const bool palette = camera.in_palette.value_or(
        assets_.backdrop && assets_.backdrop->format == content::pixel_format::indexed8);
    if (r.draws_full_colour() && !palette)
        return out;
    // (The toolkit's entries change with the scheme of its pages: no person is drawn in them.)
    colours = r.palette();
    for (std::size_t i = 240; i < colours.colors.size(); ++i)
        colours.colors[i] = colours.colors[1];
    out.entries = &colours;
    return out;
}

bool screen::lights_off() const {
    return assets_.lights && *assets_.lights == settings::lights_choice::off;
}

screens::sprite_light screen::light_at(int index) {
    const auto& d = *assets_.room;
    const auto& o = d.at(index);
    const int strength = o.record.light.value_or(o.record.actor ? assets_.people.light : 0);
    if (strength <= 0 || d.lamps().empty() || lights_off())
        return {};
    return light_on(d.lamps(), d.tick(), o.record.x, o.record.y - o.raised,
                    figure_of(o).tall * d.scale_of(index) / 100, strength);
}

int screen::shadow_at(int index) {
    const auto& o = assets_.room->at(index);
    if (!o.record.shown || !o.figure || assets_.room->holder_of(index) >= 0)
        return 0;
    const auto& own = o.record.shadow;
    const int rooms = o.record.actor ? assets_.people.shadow : 0;
    // (Its picture is measured only where a shadow may be drawn.)
    return own.value_or(rooms) > 0 ? shadow_strength(own, figure_of(o), rooms) : 0;
}

void screen::draw_shadow(render::renderer& r, int index, int strength) {
    const auto& o = assets_.room->at(index);
    const auto size = shadow_of(figure_of(o), assets_.room->scale_of(index));
    if (size.across <= 0)
        return;
    const int k = r.pixels_per_unit();
    auto& kept = shadows_[index];
    if (kept.size != size || kept.strength != strength || kept.per_unit != k)
        kept = {size, strength, k, shadow_picture(size, strength, k)};
    r.draw_sprite_scaled({}, o.record.x - size.across, o.record.y - o.raised - size.down,
                         2 * size.across + 1, 2 * size.down + 1, kept.picture);
}

std::vector<std::vector<int>> screen::shadows_among(const render::renderer& r,
                                                    const std::vector<drawn>& things) {
    std::vector<std::vector<int>> out(things.size());
    // (A picture of the palette's colours alone has no place for what is half clear.)
    if (!r.draws_full_colour() || lights_off())
        return out;
    const auto& d = *assets_.room;
    std::vector<floor_thing> floor;
    std::vector<bool> has(things.size());
    floor.reserve(things.size());
    for (std::size_t i = 0; i < things.size(); ++i) {
        const auto& item = things[i];
        if (item.behind >= 0) {
            floor.push_back(
                {0, d.walk_behinds()[static_cast<std::size_t>(item.behind)].baseline, true, 0});
            continue;
        }
        const auto& o = d.at(item.object);
        has[i] = shadow_at(item.object) > 0;
        // (One who rides a lift has its floor under it, in the same order as itself.)
        const int reach =
            has[i] && o.raised == 0 ? shadow_of(figure_of(o), d.scale_of(item.object)).down : 0;
        floor.push_back({o.record.layer, o.record.baseline.value_or(o.record.y),
                         o.record.actor && o.record.shown, reach});
    }
    const auto places = shadow_places(floor);
    for (std::size_t i = 0; i < things.size(); ++i)
        if (has[i])
            out[places[i]].push_back(things[i].object);
    return out;
}

void screen::draw(ui::screen_context& ctx) {
    if (photo_ && !picture_only_)
        return draw_photo(ctx);
    auto& r = ctx.renderer;
    const auto& d = *assets_.room;
    if (!found_palette_)
        found_palette_ = r.palette();
    if (!ui::is_own_colour(assets_.colour))
        r.clear(0, render::ink(assets_.colour));
    // The colours: the backdrop's (of one in full colour, which has none, the game's), or else
    // those of the first sprite that has them, as are the entries the game states nothing of; the
    // toolkit's over 240 to 255 (the names and the frame are drawn in them).
    const auto sprites_colours = [&d]() -> std::optional<content::image> {
        for (int i = 0; i < d.count(); ++i)
            if (const auto& sheet = d.at(i).sheet; sheet && sheet->palette) {
                content::image of;
                of.pal = sheet->palette;
                of.pal_first = sheet->pal_first, of.pal_last = sheet->pal_last;
                return of;
            }
        return std::nullopt;
    };
    if (assets_.backdrop && assets_.backdrop->format == content::pixel_format::indexed8) {
        ui::install_image_palette(r, *assets_.backdrop);
    } else if (assets_.backdrop && assets_.colours) {
        auto colours = assets_.colours->colors;
        if (!assets_.stated.all())
            if (const auto own = sprites_colours())
                for (int i = std::max(0, own->pal_first); i <= std::min(255, own->pal_last); ++i)
                    if (const auto at = static_cast<std::size_t>(i); !assets_.stated.test(at))
                        colours[at] = own->pal->colors[at];
        r.set_palette(0, colours);
    } else if (const auto own = sprites_colours()) {
        ui::install_image_palette(r, *own);
    }
    ui::install_ui_palette(r);
    // (The windows first: they are cut out of the walk-behinds.)
    if (!panes_)
        look_out();
    place_colours(r);
    if (ui::is_own_colour(assets_.colour))
        r.clear(0, render::ink(entry_of(assets_.colour)));
    const auto* const ready = ready_for(r);
    if (assets_.backdrop)
        r.draw_sprite({}, 0, 0, ready ? ready->backdrop : *assets_.backdrop);
    for (const auto& one : *panes_)
        r.draw_sprite({}, one.x, one.y, one.picture);
    // (The particles at a depth line go before the first thing drawn that is nearer than it; the
    // others over everything but the words.)
    const auto particles = particles_wanted();
    particles_drawn_ = 0;
    auto group = emitters_.begin();
    const auto given_off = [&](int layer, int y) {
        for (; particles && group != emitters_.end() && group->baseline &&
               (layer > 0 || (layer == 0 && y > *group->baseline));
             ++group)
            draw_particles(r, *group, *particles);
    };
    // (The pictures of those shown are unpacked side by side, then those of the others, so that
    // they are ready as they come in. A room that is only stepped, never drawn, unpacks none.)
    for (const bool shown : {true, false})
        for (int i = 0; i < d.count(); ++i)
            if (const auto& o = d.at(i); o.sheet && o.record.shown == shown)
                o.sheet->begin_pictures();
    const auto things = d.draw_list();
    content::palette live_colours;
    const auto look = live_look_for(r, live_colours);
    std::vector<int> live;
    for (const auto& item : things)
        if (item.object >= 0 && d.at(item.object).live && d.at(item.object).record.shown &&
            d.holder_of(item.object) < 0)
            live.push_back(item.object);
    live_.prepare(d, live, look);
    const auto shadows = shadows_among(r, things);
    for (std::size_t at = 0; at < things.size(); ++at) {
        const auto& item = things[at];
        for (const int whose : shadows[at])
            draw_shadow(r, whose, shadow_at(whose));
        if (item.behind >= 0) {
            given_off(0, d.walk_behinds()[static_cast<std::size_t>(item.behind)].baseline);
            const auto& wb = behinds_[static_cast<std::size_t>(item.behind)];
            if (wb.picture.width > 0)
                r.draw_sprite({}, wb.x, wb.y,
                              ready ? ready->behinds[static_cast<std::size_t>(item.behind)]
                                    : wb.picture);
            continue;
        }
        const auto& o = d.at(item.object);
        given_off(o.record.layer, o.record.baseline.value_or(o.record.y));
        if (!o.record.shown || !o.figure)
            continue;
        const auto dyed = d.setup().dyes.find(o.record.sprite);
        const auto* const dye = dyed != d.setup().dyes.end() ? &dyed->second : nullptr;
        const auto light = light_at(item.object);
        if (o.live) {
            // (What another holds is in that one's picture.)
            if (d.holder_of(item.object) >= 0)
                continue;
            if (const auto made = live_.of(d, item.object, light, look); made.picture)
                r.draw_sprite_scaled({}, made.x, made.y, made.w, made.h, *made.picture);
            continue;
        }
        // (An actor at its scale, about its feet.)
        if (const int percent = d.scale_of(item.object); percent != 100)
            o.figure->draw(r, {}, o.record.x, o.record.y - d.up_of(item.object), 0, 0,
                           {percent, 100}, dye, &light);
        else
            o.figure->draw(r, {}, 0, 0, o.record.x, o.record.y - d.up_of(item.object), {}, dye,
                           &light);
    }
    for (; particles && group != emitters_.end(); ++group)
        draw_particles(r, *group, *particles);
    // (Photo mode's picture is the room's painting and its people: no words or names.)
    if (picture_only_)
        return;
    for (const auto& c : d.captions()) {
        render::text_style style;
        style.fg = render::ink(entry_of(c.colour));
        int x = c.x;
        const auto& font = font_of(words_font(ctx), c.font);
        const int width = r.text_width(font, c.text);
        if (c.align == sequence::align::centre)
            x -= width / 2;
        else if (c.align == sequence::align::right)
            x -= width;
        r.draw_text({}, font, style, x, c.y, c.text);
    }
    // The words said, each in its box over who says it, and a choice's answers in the strip.
    const auto hint = ui::page_hint_for(ctx.input);
    for (const auto& said : d.lines()) {
        const auto& font = font_of(words_font(ctx), said.look.font);
        // (The hint only while the controls it names turn the pages.)
        pages_[said.id].draw_lines(r, font, speech_look(r, font, ctx.colors, said), said.speaker,
                                   &shape_of(r, font, ctx.colors, said).lines,
                                   assets_.script->blocking() ? &hint : nullptr);
    }
    if (const auto& up = d.choice()) {
        show_choice();
        const auto& font = font_of(words_font(ctx), up->look.font);
        // (As the interface's controls are drawn, in the game's scheme; the box's own colours over
        // it.)
        auto at = strip_placed(ctx, *up);
        auto own = up->look;
        for (int* const colour : ui::colours_of(own))
            *colour = entry_of(*colour);
        at.look = ui::recoloured(ui::dressed(at.look, scheme_.in(r)), own, r.palette());
        strip_.draw(r, font, at);
    }
    draw_foot_hint(ctx);
    // What is pointed at: its name over it, and a frame about it where the keys chose it and
    // the room has one. So is what the key that acts on the nearest thing would act on, with that
    // key before its name.
    const int near = near_shown();
    if (near >= 0 && near != pointed_)
        draw_name(ctx, near, true, true);
    if (!assets_.script->blocking() && pointed_ >= 0 && pointed_ < d.count() &&
        d.pointable(pointed_))
        draw_name(ctx, pointed_, by_keys_ || near == pointed_, near == pointed_);
}

void screen::draw_name(ui::screen_context& ctx, int index, bool framed, bool with_key) const {
    auto& r = ctx.renderer;
    const auto& d = *assets_.room;
    const auto b = d.bounds(index);
    if (!b)
        return;
    const auto& colours = ctx.colors;
    if (framed && assets_.outline)
        ui::draw_frame(r, {}, {b->x - 1, b->y - 1, b->w + 2, b->h + 2}, colours.highlight);
    const auto& space = d.setup().space;
    std::string text = *d.at(index).record.name;
    if (silent_name(text))
        return; // pointable, but with no tip to show: no box
    if (const auto key = with_key ? key_words(ctx, "room.act_near") : std::string(); !key.empty())
        text = core::tr("room_screen.key_and_name", {key, text});
    const auto& font = words_font(ctx);
    const int w = r.text_width(font, text) + 12;
    // (As high as the letters of its font, where they are higher than the screen's lines.)
    const int h = std::max(ctx.line_height, font.rows_in_units()) + 4;
    int x = b->x + b->w / 2 - w / 2;
    int y = b->y - h - 2;
    if (y < 0)
        y = b->y + b->h + 2;
    x = std::clamp(x, 0, std::max(0, space.width - w));
    y = std::clamp(y, 0, std::max(0, space.height - h));
    r.fill_rect({}, {colours.background, render::color_op::replace}, {x, y, w, h});
    ui::draw_frame(r, {}, {x, y, w, h}, colours.frame);
    render::text_style style;
    style.fg = colours.text;
    r.draw_text({}, font, style, x + 6, y + 2, text);
}

bool screen::kept_in() const {
    return assets_.room->held() || (assets_.alone && assets_.pause);
}

ui::screen_action screen::open_pause() {
    if (!assets_.pause)
        return ui::screen_action::none();
    paused_ = std::make_shared<screens::pause_request>();
    paused_->over_room = true;
    paused_->may_save = at_rest() && (!assets_.may_save || assets_.may_save());
    if (auto menu = assets_.pause(paused_))
        return ui::screen_action::push(std::move(menu));
    paused_.reset();
    return ui::screen_action::none();
}

// The small line at the foot of a room, naming the control that skips it (where it is watched) or
// leaves it, over a shadow of itself so that it reads on any picture.
bool screen::foot_hint_shown() const {
    const auto& options = assets_.script->options();
    const auto& d = *assets_.room;
    const bool skips = options.skips || d.may_skip();
    const auto& hint = d.may_skip()    ? d.held_skip_hint()
                       : options.skips ? options.skip_hint
                                       : options.leave_hint;
    return !hint.empty() && (skips || (options.leave_by_key && !kept_in()));
}

const content::font& screen::foot_hint_font(const ui::screen_context& ctx) const {
    // (Small under what is watched; as large as the things' names where the player goes about.)
    const bool skips = assets_.script->options().skips || assets_.room->may_skip();
    return words_font(ctx, skips);
}

int screen::foot_hint_top(const ui::screen_context& ctx) const {
    const int high = std::max(ctx.line_height, foot_hint_font(ctx).rows_in_units());
    return std::max(0, assets_.room->setup().space.height - high - high / 2);
}

std::string screen::key_words(const ui::screen_context& ctx, const char* action) {
    const auto& codes = ctx.input.bound().codes(action);
    const std::string_view wanted = ctx.input.pad_last() ? "pad:" : "key:";
    const auto at =
        std::ranges::find_if(codes, [&](const auto& code) { return code.starts_with(wanted); });
    return codes.empty() ? std::string() : ui::code_words(at != codes.end() ? *at : codes.front());
}

void screen::draw_foot_hint(ui::screen_context& ctx) const {
    const auto& options = assets_.script->options();
    const auto& d = *assets_.room;
    const auto& hint = d.may_skip()    ? d.held_skip_hint()
                       : options.skips ? options.skip_hint
                                       : options.leave_hint;
    if (!foot_hint_shown())
        return;
    const auto key = key_words(ctx, "room.leave");
    if (key.empty())
        return;
    std::string said = hint;
    if (const auto name = said.find("%s"); name != std::string::npos)
        said.replace(name, 2, key);
    auto& r = ctx.renderer;
    const auto& font = foot_hint_font(ctx);
    const auto& space = assets_.room->setup().space;
    const int x = std::max(0, (space.width - r.text_width(font, said)) / 2);
    const int y = foot_hint_top(ctx);
    render::text_style style;
    style.fg = ctx.colors.background;
    r.draw_text({}, font, style, x + 2, y + 2, said);
    style.fg = ctx.colors.text;
    r.draw_text({}, font, style, x, y, said);
}

} // namespace starspeed::games::room
