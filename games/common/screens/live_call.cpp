// A talk held over a live cockpit (see the header).
#include "games/common/screens/live_call.h"

#include "games/common/audio/cue_names.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/ui.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace starspeed::games::screens {

namespace {

constexpr int ticks_per_second = 70;
/// The least a page of captions stays up.
constexpr int least_page_ticks = 2 * ticks_per_second;
/// How long the word of a tap of the held key stays.
constexpr int tap_shown_ticks = 2 * ticks_per_second;
constexpr std::size_t lines_of_a_page = conversation_screen::lines_of_a_caption;

render::pen pen(int colour) {
    return {static_cast<render::color_index>(colour), render::color_op::replace};
}

/// Words with a shadow under them, to be read over any picture.
void write(render::renderer& r, const content::font& font, int x, int y, render::color_index colour,
           render::color_index ground, const std::string& text) {
    render::text_style under, over;
    under.fg = ground;
    over.fg = colour;
    r.draw_text({}, font, under, x + 1, y + 1, text);
    r.draw_text({}, font, over, x, y, text);
}

} // namespace

/// The talk's presenter while the call is on the view screen.
class live_call::presenter final : public talk_presenter {
public:
    explicit presenter(live_call& call) : call_(call) {}
    void show(const std::string&, const std::string& words,
              const std::vector<std::string>&) override {
        call_.shown(words);
    }
    std::optional<int> taken() override {
        // (No reply is chosen on the view screen: only a speech that has nothing to answer goes
        // on by itself.)
        if (!std::exchange(call_.go_on_, false))
            return std::nullopt;
        return 0;
    }

private:
    live_call& call_;
};

live_call::live_call(std::unique_ptr<ui::screen> talk, talk_layout::live_call_look look,
                     handlers told)
    : look_(std::move(look)), told_(std::move(told)),
      presenter_(std::make_shared<presenter>(*this)) {
    if (auto* const conversation = dynamic_cast<conversation_screen*>(talk.get()))
        conversation->set_presenter(presenter_, true);
    talk_.hold(std::move(talk));
}

live_call::~live_call() = default;

conversation_screen* live_call::talk() {
    return dynamic_cast<conversation_screen*>(talk_.talk());
}

const conversation_screen* live_call::talk() const {
    return dynamic_cast<const conversation_screen*>(talk_.talk());
}

void live_call::shown(const std::string& words) {
    words_ = words;
    wrap_due_ = true;
    page_ = 0;
    page_ticks_ = 0;
    go_on_ = false;
    if (state_ == state::waiting)
        state_ = state::speaking, ticks_ = 0;
}

// (The words are broken as the full screen breaks them, so that they do not move to other lines
// as the call takes the screen.)
void live_call::wrap(const render::renderer& r) {
    auto* const conversation = talk();
    if (!conversation || !std::exchange(wrap_due_, false))
        return;
    lines_ = conversation->captions_now(r);
    conversation->hear_words();
}

int live_call::pages() const {
    return static_cast<int>((lines_.size() + lines_of_a_page - 1) / lines_of_a_page);
}

int live_call::page_time() const {
    int letters = 0;
    for (std::size_t i = static_cast<std::size_t>(page_) * lines_of_a_page;
         i < std::min(lines_.size(), (static_cast<std::size_t>(page_) + 1) * lines_of_a_page); ++i)
        letters += spoken_letters(lines_[i]);
    return std::max(least_page_ticks,
                    letters * ticks_per_second / std::max(1, look_.letters_per_second));
}

void live_call::answer() {
    if (state_ == state::speaking || state_ == state::waiting)
        state_ = state::growing, ticks_ = 0;
}

void live_call::reopen(bool full) {
    state_ = full ? state::growing : state::speaking;
    ticks_ = full ? look_.grow_ticks : 0;
}

void live_call::go_full(const render::renderer& r) {
    state_ = state::full;
    ticks_ = 0;
    input_break_ = true;
    go_on_ = false;
    if (auto* const conversation = talk()) {
        conversation->set_presenter(nullptr);
        conversation->show_caption_page(r, page_);
    }
}

void live_call::take_full_keys(ui::screen_context& ctx, step& out) {
    const auto& in = ctx.input;
    const auto* const conversation = talk();
    if (in.pressed("talk.pause")) {
        holding_ = false;
        out.pause = true;
        return;
    }
    const bool alt = in.code_down("key:left_alt") || in.code_down("key:right_alt");
    if (in.pressed("talk.hang_up") && !alt) {
        hung_up_ = true;
        return;
    }
    // (A press that closes the list of what was said is for the list.)
    if (in.pressed("talk.hang_up_hold") && !(conversation && conversation->review_open())) {
        holding_ = true;
        held_ = 0;
    }
    if (!holding_)
        return;
    if (!in.down("talk.hang_up_hold")) {
        holding_ = false;
        tapped_ = tap_shown_ticks;
    } else if (++held_ >= look_.hold_ticks) {
        holding_ = false;
        hung_up_ = true;
    }
}

live_call::step live_call::update(ui::screen_context& ctx) {
    step out;
    if (state_ == state::ended || !talk_)
        return out;
    if (++age_ == 1)
        ctx.play(cues::call_placed);
    ++ticks_;
    if (tapped_ > 0)
        --tapped_;
    switch (state_) {
    case state::connecting:
        if (ticks_ >= look_.connect_ticks)
            state_ = state::speaking, ticks_ = 0;
        break;
    case state::speaking:
        if (lines_.empty() && wrap_due_)
            break;
        if (++page_ticks_ < page_time())
            break;
        if (page_ + 1 < pages()) {
            ++page_;
            page_ticks_ = 0;
        } else if (const auto* const conversation = talk();
                   conversation && conversation->only_goes_on()) {
            go_on_ = true;
            page_ticks_ = 0;
        } else {
            state_ = state::waiting, ticks_ = 0;
        }
        break;
    case state::growing:
        if (ticks_ == 1)
            ctx.play(cues::call_answered);
        // (A key ends it at once; the key that asked for it is this tick's.)
        if (ticks_ >= look_.grow_ticks ||
            (ticks_ > 1 && (ctx.input.any_pressed() || ctx.input.code_pressed("mouse:left") ||
                            ctx.input.code_pressed("mouse:right"))))
            go_full(ctx.renderer);
        return talk_step(ctx, std::move(out), state_ == state::full);
    case state::full:
        take_full_keys(ctx, out);
        if (hung_up_) {
            if (auto* const conversation = talk())
                conversation->stop_tune(ctx);
            ctx.play(cues::call_hung_up);
            close();
            return out;
        }
        if (out.pause)
            return out;
        break;
    case state::closing: {
        // (The words go, the picture shrinks to the view screen, and there goes out, at twice the
        // pace it came.)
        const int shrink = from_full_ ? words_fade_ticks + look_.grow_ticks : 0;
        if (ticks_ >= shrink + (look_.connect_ticks + 1) / 2)
            end(nullptr);
        return out;
    }
    case state::waiting:
    case state::ended:
        break;
    }
    return talk_step(ctx, std::move(out), false);
}

live_call::step live_call::talk_step(ui::screen_context& ctx, step out, bool just_full) {
    // (On the tick the call reaches full screen the talk takes no key: the one that ended the
    // growing is not its.)
    static const input::bindings none;
    static const input::input_state idle(none);
    ui::screen_context quiet{ctx.renderer,    idle,        ctx.font,         ctx.colors,
                             ctx.line_height, ctx.sound,   ctx.cockpit_font, ctx.layout,
                             ctx.tick,        ctx.sub_tick};
    auto asked = talk_.update(just_full ? quiet : ctx);
    wrap(ctx.renderer);
    out.through = std::move(asked.through);
    if (asked.page) {
        out.page = std::move(asked.page);
        page_out_ = true;
    }
    // (A talk that ran to its end has stopped its own tune.)
    if (asked.over)
        close();
    return out;
}

void live_call::close() {
    from_full_ = state_ == state::full;
    if (from_full_)
        input_break_ = true;
    holding_ = false;
    state_ = state::closing;
    ticks_ = 0;
}

void live_call::end(ui::screen_context* silence) {
    if (state_ == state::full || state_ == state::closing)
        input_break_ = true;
    if (auto* const conversation = talk(); conversation && silence)
        conversation->stop_tune(*silence);
    state_ = state::ended;
    talk_.end();
}

void live_call::cut(ui::screen_context* ctx) {
    if (state_ == state::ended)
        return;
    concluded_ = true;
    if (told_.cutting)
        told_.cutting();
    end(ctx);
    if (told_.dropped)
        told_.dropped();
}

std::function<std::unique_ptr<ui::screen>()> live_call::conclude() {
    if (state_ != state::ended || std::exchange(concluded_, true) || !told_.conclude)
        return {};
    return told_.conclude();
}

void live_call::uncovered() {
    if (std::exchange(page_out_, false) && told_.page_closed)
        told_.page_closed();
    if (auto* const conversation = talk())
        conversation->restart_tune();
}

// The picture comes up: the view screen darkens over space, and the picture comes out of the dark.
void live_call::draw_coming(render::renderer& r, const render::rect& window,
                            const render::rect& screen, int tick) {
    auto* const conversation = talk();
    const int all = std::max(1, look_.connect_ticks), dark = std::max(1, all * 2 / 5);
    if (tick < dark) {
        veil(r, window, {0, 0, 0}, 255 * tick / dark);
        return;
    }
    conversation->draw_call_frame(r, window, screen, 0, look_.captions_bottom);
    veil(r, window, {0, 0, 0}, 255 - 255 * (tick - dark) / std::max(1, all - dark));
}

void live_call::draw_over(ui::screen_context& ctx, const render::rect& window,
                          const render::rect& screen) {
    auto* const conversation = talk();
    if (!conversation || state_ == state::ended || full_screen())
        return;
    auto& r = ctx.renderer;
    wrap(r);
    // (Eased: from 0 to 256 with no sudden start or stop.)
    const auto eased = [this](int tick) {
        const int of = std::max(1, look_.grow_ticks);
        const int t = std::clamp(tick, 0, of) * 256 / of;
        return t * t * (3 * 256 - 2 * t) / (256 * 256);
    };
    const int foot = look_.captions_bottom;
    switch (state_) {
    case state::connecting:
        draw_coming(r, window, screen, ticks_);
        return;
    case state::growing:
        conversation->draw_call_frame(r, window, screen, eased(ticks_), foot);
        return;
    case state::closing: {
        const int shrunk = from_full_ ? words_fade_ticks + look_.grow_ticks : 0;
        if (ticks_ < shrunk)
            conversation->draw_call_frame(
                r, window, screen, eased(look_.grow_ticks - (ticks_ - words_fade_ticks)), foot);
        else
            draw_coming(r, window, screen, look_.connect_ticks - 2 * (ticks_ - shrunk));
        return;
    }
    default:
        break;
    }
    conversation->draw_call_frame(r, window, screen, 0, foot);
    // An answer is wanted: its word, blinking.
    if (state_ == state::waiting && (age_ / (ticks_per_second / 2)) % 2 == 0) {
        const auto& small = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
        const int high = small.rows_in_units();
        const int width = r.text_width(small, look_.answer_words);
        const int x = window.x + window.w - width - 18;
        veil(r, {x, window.y + 6, width + 12, high + 8}, {0, 0, 0}, 200);
        render::text_style words;
        words.fg = static_cast<render::color_index>(252); // (the toolkit's highlight)
        r.draw_text({}, small, words, x + 6, window.y + 10, look_.answer_words);
    }
}

void live_call::draw_full(ui::screen_context& ctx) {
    auto* const conversation = talk();
    if (!conversation)
        return;
    conversation->draw(ctx);
    const auto* const shown_in = conversation->shown_translator();
    if (!shown_in || !shown_in->layout.captions)
        return;
    // The keys that leave, always on the screen, in the bezel.
    auto& r = ctx.renderer;
    const auto& look = *shown_in->layout.captions;
    const auto& font = shown_in->label_font;
    const int high = font.rows_in_units(), y = (look.bezel_top - high) / 2;
    render::text_style words;
    words.fg = static_cast<render::color_index>(look.marks_colour);
    const std::string keys =
        tapped_ > 0 ? look_.tap_words : look_.hang_up_words + "     " + look_.pause_words;
    const int right = look.review_button.x - 32;
    const int x = right - r.text_width(font, keys);
    r.draw_text({}, font, words, x, y, keys);
    if (holding_) {
        // (The words of hanging up, filling as the key is held.)
        const int width = r.text_width(font, look_.holding_words) + 24;
        const render::rect box{x - width - 32, y - 4, width, high + 8};
        r.fill_rect({}, pen(look.bezel_line), box);
        r.fill_rect({}, pen(look.light_colour),
                    {box.x, box.y, width * held_ / std::max(1, look_.hold_ticks), box.h});
        write(r, font, box.x + 12, y, static_cast<render::color_index>(look.name_colour),
              static_cast<render::color_index>(look.bezel_colour), look_.holding_words);
    }
    // (The replies and the keys come up once the picture has the screen, and go before it
    // leaves.)
    const int shows =
        state_ == state::closing ? words_fade_ticks - ticks_ : std::min(ticks_, words_fade_ticks);
    const int hidden = 255 - 255 * shows / words_fade_ticks;
    veil(r, conversation->replies_area(), conversation->page_ground(), hidden);
    veil(r, {x - 4, 1, shown_in->layout.space.width - look.bezel_edge - x + 4, look.bezel_top - 2},
         r.palette().colors[static_cast<std::size_t>(look.bezel_colour)], hidden);
}

} // namespace starspeed::games::screens
