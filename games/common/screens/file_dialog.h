#pragma once

#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/window_layout.h"
#include "games/common/ui/scroll_bar.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::screens {

/// The original's file dialog (save and load): in the cockpit's dark view, a title, "Enter File
/// Name:" and the saved files in columns of ten, the chosen one in white. Files that do not fit in
/// the columns are scrolled to, a column at a time, with a scroll bar at the right: by the arrows,
/// the wheel, a click on the bar, or Page Up and Page Down (as many columns as are shown). The
/// arrows choose, typing makes a name, Return (or the gamepad's choosing button) takes it and
/// Escape gives up; the system's pointer, left free, chooses the file it is over, and a click on
/// one takes it. A name that cannot be opened is said so (in red) and the dialog starts again.
///
/// A dialog that saves (`set_new_name`) lets a gamepad, which types nothing, name a new file: up
/// from the top row puts the name where a typed one stands, down takes it away again, and where
/// there is no file yet the choosing button takes it.
class file_dialog_screen final : public screen {
public:
    std::string_view name() const override { return "file_dialog"; }
    struct assets {
        cockpit_panel::assets cockpit;
        content::palette palette;
        content::font font;
        instrument_readings instruments; ///< what the panels show
        window_pages_layout layout;      ///< where everything is (the original's by default)
        std::shared_ptr<const content::image>
            backdrop; ///< the layout's backdrop, when not the cockpit
        std::shared_ptr<const content::image> view; ///< the layout's picture in full colour, if any
        /// What to write at the right of a file's place, beside its name (none: nothing); asked
        /// once for each file, as the dialog opens.
        std::function<std::string(const std::string& name)> note;
    };
    /// What taking a name came to: an error to say (empty if it worked), and a screen to go on to.
    struct outcome {
        std::string error;
        std::unique_ptr<screen> next;
    };
    using accept = std::function<outcome(const std::string& name)>;
    /// `sink`: where the screen that follows a successful name goes (the dialog then closes);
    /// without one the dialog is replaced by it.
    file_dialog_screen(assets a, std::string title, std::string prompt, std::vector<std::string> files,
                       accept on_accept, std::shared_ptr<std::unique_ptr<screen>> sink = nullptr);

    core::layout_space layout() const override { return assets_.layout.space; }
    screen_action update(screen_context& ctx) override;
    /// The name a gamepad can give a new file: the first of `stem`1, `stem`2, ... that no file
    /// listed has (letters' case and a file's ending aside).
    void set_new_name(const std::string& stem);
    void draw(screen_context& ctx) override;
    const std::string& typed() const { return typed_; }
    std::size_t selected() const { return selected_; }
    /// The first file shown (the top of the first column).
    std::size_t first_shown() const { return first_column_ * rows(); }
    /// The bar beside the columns, counted in columns (there is one only where they do not fit).
    ui::scroll_bar bar() const;

private:
    std::size_t rows() const {
        return static_cast<std::size_t>(std::max(1, assets_.layout.dialog.rows));
    }
    std::size_t columns() const {
        return static_cast<std::size_t>(std::max(1, assets_.layout.dialog.columns));
    }
    /// How many columns the files take.
    std::size_t files_columns() const { return (files_.size() + rows() - 1) / rows(); }
    /// The left of the first column, from the window's: the layout's.
    int list_x() const { return assets_.layout.dialog.list.x - shift_; }
    /// Moves the columns shown by `by`, the chosen file staying among them.
    void scroll(int by);

    assets assets_;
    std::string title_, prompt_;
    std::vector<std::string> files_;
    std::vector<std::string> notes_; ///< of `files_`, where `assets::note` gives them
    accept on_accept_;
    std::shared_ptr<std::unique_ptr<screen>> sink_;
    std::unique_ptr<cockpit_panel> panel_;
    std::string typed_, error_;
    std::string new_name_; ///< what a gamepad may name a new file (empty: the dialog only loads)
    std::size_t selected_ = 0;
    std::size_t first_column_ = 0; ///< the first column shown
    int shift_ = 0; ///< how far left the columns stand to keep their names clear of the bar
};

} // namespace starspeed::games::screens
