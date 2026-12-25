// A talk held over a live cockpit (see the header).
#include "games/common/screens/live_call.h"

#include "games/common/audio/cue_names.h"
#include "games/common/screens/screens.h"
#include "games/common/ui/talk_boxes.h"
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

// The words wrapped in the speaker's lettering at the size it has at full screen.
void live_call::wrap(const render::renderer& r) {
    auto* const conversation = talk();
    if (!conversation || !std::exchange(wrap_due_, false))
        return;
    if (const auto* const shown_in = conversation->shown_translator()) {
        letters_ = shown_in->text_font;
        // (The talk's space is finer than the cockpit's: the same lettering is as large on the
        // picture where a unit of the cockpit's holds as many of its pixels.)
        const int cockpit_width = std::max(1, cockpit_width_);
        letters_.detail =
            std::max(1, letters_.detail) *
            std::max(1, (shown_in->layout.space.width + cockpit_width / 2) / cockpit_width);
    }
    lines_ = ui::wrap_text(r, letters_, words_, look_.captions_width);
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
        // (It opens at the page being shown: the letters said before it.)
        int letters = 0;
        for (std::size_t i = 0;
             i < std::min(lines_.size(), static_cast<std::size_t>(page_) * lines_of_a_page); ++i)
            letters += spoken_letters(lines_[i]);
        conversation->set_presenter(nullptr);
        conversation->open_at(r, letters);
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
            end(&ctx);
            ctx.play(cues::call_hung_up);
            return out;
        }
        if (out.pause)
            return out;
        break;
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
        end(nullptr);
    return out;
}

void live_call::end(ui::screen_context* silence) {
    if (state_ == state::full)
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

void live_call::draw_over(ui::screen_context& ctx, const render::rect& window,
                          const render::rect& screen, const pens& colours) {
    auto* const conversation = talk();
    if (!conversation || state_ == state::ended || state_ == state::full)
        return;
    auto& r = ctx.renderer;
    wrap(r);
    // The picture: the whole window; opening from a line across its middle, and growing from it to
    // the whole screen.
    render::rect area = window;
    if (state_ == state::connecting) {
        area.h = std::max(2, window.h * std::min(ticks_, look_.connect_ticks) /
                                 std::max(1, look_.connect_ticks));
        area.y = window.y + (window.h - area.h) / 2;
    } else if (state_ == state::growing) {
        const int of = std::max(1, look_.grow_ticks), at = std::min(ticks_, of);
        const auto between = [&](int from, int to) { return from + (to - from) * at / of; };
        area = {between(window.x, screen.x), between(window.y, screen.y),
                between(window.w, screen.w), between(window.h, screen.h)};
    }
    r.fill_rect({}, pen(colours.ground), area);
    conversation->draw_call_scene(r, area);
    if (state_ == state::connecting || state_ == state::growing)
        return;
    const auto& small = ctx.cockpit_font ? *ctx.cockpit_font : ctx.font;
    const int high = small.rows_in_units();
    // The speaker's name and the signal light.
    const int name_width = r.text_width(small, told_.speaker);
    r.fill_rect({}, pen(colours.ground), {area.x + 6, area.y + 6, name_width + 28, high + 8});
    write(r, small, area.x + 12, area.y + 10, colours.text, colours.ground, told_.speaker);
    r.fill_rect({}, pen(colours.highlight),
                {area.x + 20 + name_width, area.y + 8 + high / 2, 7, 7});
    // An answer is wanted: its word, blinking.
    if (state_ == state::waiting && (age_ / (ticks_per_second / 2)) % 2 == 0) {
        const int width = r.text_width(small, look_.answer_words);
        const int x = area.x + area.w - width - 18;
        r.fill_rect({}, pen(colours.ground), {x, area.y + 6, width + 12, high + 8});
        write(r, small, x + 6, area.y + 10, colours.highlight, colours.ground, look_.answer_words);
    }
    // The captions, over a soft shade at the window's foot.
    if (lines_.empty())
        return;
    const int line = letters_.rows_in_units() + 2;
    const int top = look_.captions_y - line;
    const int deep = std::max(0, area.y + area.h - top);
    if (shade_.width != area.w || shade_.height != deep)
        shade_ = soft_shade(area.w, deep, 205);
    r.draw_sprite({}, area.x, top, shade_);
    const std::size_t from = static_cast<std::size_t>(page_) * lines_of_a_page;
    for (std::size_t i = 0; i < lines_of_a_page && from + i < lines_.size(); ++i) {
        const auto& text = lines_[from + i];
        write(r, letters_,
              look_.captions_x + (look_.captions_width - r.text_width(letters_, text)) / 2,
              look_.captions_y + static_cast<int>(i) * line, colours.text, colours.ground, text);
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
}

} // namespace starspeed::games::screens
