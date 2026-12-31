#pragma once
// The page of a new game on which the player makes the pilot: a suit, its colours and a name. The
// same page changes the looks alone later in the game.

#include "games/common/screens/pilot.h"
#include "games/common/ui/screen.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace starspeed::games::screens {

/// Up and down move between the parts, left and right change the suit or the colours, the pointer
/// chooses what it clicks. In the name's field the keys type (letters, digits, space, '-', ''' and
/// '.'; Shift for capitals, and a word's first letter is a capital by itself): the first key typed
/// takes the suggestion's place. "Random name" takes another of the pack's names by chance, so a
/// gamepad can choose one. An empty name takes the suggestion. Backing out leaves no game begun.
///
/// Made with the pilot the game holds, it changes the suit and the colours alone: it opens on them,
/// the name is shown and cannot be chosen, and `begin` is told of what is kept (it may give no
/// screen: the page closes). Backing out changes nothing.
class pilot_screen final : public ui::screen {
public:
    enum class part { suit, colours, name, another, begin, back };
    using begin_with = std::function<std::unique_ptr<ui::screen>(const pilot_choice&)>;

    pilot_screen(std::shared_ptr<const pilot_page> page, begin_with begin);
    pilot_screen(std::shared_ptr<const pilot_page> page, pilot_choice held, begin_with keep);

    std::string_view name() const override { return "pilot"; }
    core::layout_space layout() const override { return {960, 540}; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    part focus() const { return focus_; }
    const pilot_choice& choice() const { return choice_; }
    bool looks_only() const { return looks_only_; }

    /// Where a part is drawn, in the page's units (for the pointer and for tests): the suits and
    /// the colours by their number.
    struct box {
        int x = 0, y = 0, w = 0, h = 0;
        bool holds(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    };
    box suit_box(std::size_t n) const;
    box colour_box(std::size_t n) const;
    static box name_box() { return {380, 354, 300, 34}; }
    static box another_box() { return {692, 354, 200, 34}; }
    static box begin_box() { return {692, 460, 200, 40}; }
    static box back_box() { return {380, 460, 160, 40}; }

private:
    void choose_suit(std::size_t n);
    void choose_colours(std::size_t n);
    void suggest(std::size_t n);
    /// A suggestion by chance, never the name shown (where the pack has another).
    void suggest_by_chance();
    void type(const input::input_state& in);
    ui::screen_action finish();
    const content::image& figure();

    std::shared_ptr<const pilot_page> page_;
    begin_with begin_;
    bool looks_only_ = false;
    pilot_choice choice_;
    part focus_ = part::begin;
    std::size_t suggestion_ = 0;
    bool suggested_ = false;   ///< a suggestion has been made (at the first tick)
    std::uint32_t chance_ = 0; ///< the page's own random numbers, seeded at its first tick
    bool fresh_ = true;        ///< the name is a suggestion, which the first key typed replaces
    std::uint64_t tick_ = 0;
    std::optional<content::image> figure_, background_;
    sprite_pictures entries_;      ///< both, for a display of 256 colours
    sprite_pictures figure_sized_; ///< the figure at the size shown
};

} // namespace starspeed::games::screens
