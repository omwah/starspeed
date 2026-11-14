#include "games/hyperspeed/hyperspeed_game.h"

#include "formats/original/exe.h"
#include "formats/original/fnt.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"
#include "formats/original/cat.h"
#include "games/common/screens/animation_screen.h"
#include "games/hyperspeed/briefing_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/slide_screen.h"
#include "import/detect.h"
#include "import/manifest.h"

namespace starspeed::games::hyperspeed {

using core::errc;
using core::fail;

namespace {
/// The NUL-ended name at the start of a table row.
std::string name_of(const core::byte_vector& row) {
    std::string name;
    for (const auto c : row) {
        if (c == 0)
            break;
        name.push_back(static_cast<char>(c));
    }
    return name;
}
} // namespace

core::result<std::unique_ptr<hyperspeed_game>> hyperspeed_game::load(const vfs::vfs& files) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    if (detected->build->game != import::game_id::hyperspeed)
        return fail(errc::unsupported, "this is not Hyperspeed");

    std::unique_ptr<hyperspeed_game> g(new hyperspeed_game);
    g->files_ = &files;

    auto manifest = import::shipped_manifest(detected->build->id);
    if (!manifest)
        return std::unexpected(manifest.error());
    auto exe = files.read(detected->exe_name);
    if (!exe)
        return std::unexpected(exe.error());
    auto prog = formats::build_program_image(*exe);
    if (!prog)
        return std::unexpected(prog.error());
    auto content = import::extract_content(*prog, *manifest);
    if (!content)
        return std::unexpected(content.error());
    for (const char* id : {"intro.pictures", "intro.presents"})
        if (const auto it = content->blobs.find(id); it != content->blobs.end())
            for (const auto& row : it->second)
                if (auto name = name_of(row); !name.empty())
                    g->logos_.push_back(std::move(name));

    // The animations the opening plays: the fourth of the VGA names is the title's.
    if (const auto* name = content->strings.find("intro.animation.3"))
        g->title_animation_ = *name;

    if (const auto* name = content->strings.find("intro.animation.0"))
        g->briefing_animation_ = *name;
    auto first_name = [&](const char* id) {
        if (const auto it = content->blobs.find(id); it != content->blobs.end() && !it->second.empty())
            return name_of(it->second.front());
        return std::string{};
    };
    g->briefing_text_ = first_name("intro.text");
    g->briefing_font_file_ = first_name("intro.font");
    g->briefing_colours_ = first_name("intro.briefing_colours");

    // The body font: the second font of SPACE.FNT.
    auto fnt_bytes = files.read("space.fnt");
    if (!fnt_bytes)
        return std::unexpected(fnt_bytes.error());
    auto fonts = formats::parse_fnt(*fnt_bytes);
    if (!fonts)
        return std::unexpected(fonts.error());
    if (fonts->size() < 2 || (*fonts)[1].glyphs.empty())
        return fail(errc::bad_format, "space.fnt has no usable font");
    g->font_ = (*fonts)[1];
    return g;
}

std::unique_ptr<ui::screen> hyperspeed_game::make_title_screen() {
    std::vector<screens::title_screen::entry> entries;
    entries.push_back({"QUIT", true, []() { return ui::screen_action::quit(); }});
    return std::make_unique<screens::title_screen>("HYPERSPEED", std::move(entries));
}

std::unique_ptr<ui::screen> hyperspeed_game::make_intro() {
    if (logos_.empty())
        return nullptr;
    std::vector<std::shared_ptr<const content::image>> pictures;
    for (const auto& name : logos_) {
        auto bytes = files_->read(name);
        if (!bytes)
            return nullptr;
        auto img = formats::load_pic_image(*bytes);
        if (!img)
            return nullptr;
        pictures.push_back(std::make_shared<const content::image>(std::move(*img)));
    }
    return std::make_unique<screens::slide_screen>(std::move(pictures));
}

std::unique_ptr<ui::screen> hyperspeed_game::make_title_animation() {
    if (title_animation_.empty())
        return nullptr;
    auto bytes = files_->read(title_animation_);
    if (!bytes)
        return nullptr;
    auto pan = formats::parse_pan(*bytes);
    if (!pan || !pan->background)
        return nullptr;
    return std::make_unique<screens::animation_screen>(
        std::make_shared<const formats::pan_file>(std::move(*pan)));
}

std::unique_ptr<ui::screen> hyperspeed_game::make_briefing() {
    if (briefing_animation_.empty() || briefing_text_.empty() || briefing_font_file_.empty() ||
        briefing_colours_.empty())
        return nullptr;
    briefing_assets assets;

    auto pan_bytes = files_->read(briefing_animation_);
    if (!pan_bytes)
        return nullptr;
    auto pan = formats::parse_pan(*pan_bytes);
    if (!pan || !pan->background)
        return nullptr;
    assets.figure = std::make_shared<const formats::pan_file>(std::move(*pan));

    // The colours: a member of the catalog of palettes, named like the file but for its extension.
    auto catalog_bytes = files_->read("pal3d.cat");
    if (!catalog_bytes)
        return nullptr;
    auto members = formats::parse_cat(*catalog_bytes);
    if (!members)
        return nullptr;
    std::string member = briefing_colours_.substr(0, briefing_colours_.find('.')) + ".PAL";
    for (auto& c : member)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    bool found = false;
    for (const auto& m : *members) {
        std::string name = m.name;
        for (auto& c : name)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (name != member)
            continue;
        auto pic = formats::parse_pic(formats::cat_member(*catalog_bytes, m));
        if (!pic || !pic->palette)
            return nullptr;
        assets.colours = pic->palette->colors;
        found = true;
        break;
    }
    if (!found)
        return nullptr;

    // The words: a count, that many offsets, the size of the text, and the text (pages end in
    // NUL, lines in a carriage return).
    auto text = files_->read(briefing_text_);
    if (!text || text->size() < 4)
        return nullptr;
    auto word = [&](std::size_t at) { return static_cast<std::size_t>((*text)[at] | (*text)[at + 1] << 8); };
    const std::size_t count = word(0);
    if (text->size() < 2 * count + 4)
        return nullptr;
    const std::size_t size = word(2 + 2 * count), base = 4 + 2 * count;
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t from = base + word(2 + 2 * i);
        std::string page;
        while (from < text->size() && from < base + size && (*text)[from] != 0)
            page.push_back(static_cast<char>((*text)[from++]));
        assets.pages.push_back(std::move(page));
    }

    // The font: the file's fonts are numbered from one, and the original loads the ninth.
    auto fnt_bytes = files_->read(briefing_font_file_);
    if (!fnt_bytes)
        return nullptr;
    auto fonts = formats::parse_fnt(*fnt_bytes);
    if (!fonts || fonts->size() < 9)
        return nullptr;
    assets.font = (*fonts)[8];
    return std::make_unique<briefing_screen>(std::move(assets));
}

} // namespace starspeed::games::hyperspeed
