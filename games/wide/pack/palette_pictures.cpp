#include "games/wide/pack/palette_pictures.h"

#include "core/words.h"
#include "games/common/screens/trade_page_record.h"
#include "games/wide/pack/pack_content.h"
#include "wide/formats/png_read.h"

#include <cstddef>
#include <optional>
#include <utility>

namespace starspeed::games::pack {

namespace {

std::string path_of(const std::string& name) {
    return "pictures/" + name + ".png";
}

/// The picture `name` without its pixels; none if it is not there or cannot be read.
std::optional<content::image> about(const vfs::vfs& files, const std::string& name) {
    if (name.empty() || !plain_pack_path(name) || !files.exists(path_of(name)))
        return std::nullopt;
    const auto bytes = files.read(path_of(name));
    if (!bytes)
        return std::nullopt;
    auto image = formats::describe_png(*bytes);
    return image ? std::optional(std::move(*image)) : std::nullopt;
}

/// Notes the picture `name` in `out` if it is in full colour. `words` is the key of the message.
void judge(const vfs::vfs& files, const std::string& name, const std::string& file,
           const std::string& place, const char* words, std::vector<picture_fault>& out) {
    const auto image = about(files, name);
    if (image && image->format == content::pixel_format::rgba8)
        out.push_back({file, place, core::tr(words, {path_of(name)})});
}

} // namespace

core::error picture_fault::error() const {
    return {core::errc::invalid, file + " " + place + ": " + what};
}

std::vector<picture_fault> dial_picture_faults(const vfs::vfs& files,
                                               const screens::cockpit_layout& layout,
                                               const std::string& file) {
    std::vector<picture_fault> out;
    for (int i = 0; i < layout.dial_count; ++i)
        judge(files, std::string(layout.dials[static_cast<std::size_t>(i)].sheet_name()), file,
              "dials[" + std::to_string(i) + "]", "palette_pictures.dial", out);
    return out;
}

std::vector<picture_fault> cockpit_picture_faults(const vfs::vfs& files, const std::string& name,
                                                  const std::string& file,
                                                  const std::string& place) {
    std::vector<picture_fault> out;
    judge(files, name, file, place, "palette_pictures.scene_cockpit", out);
    return out;
}

std::vector<picture_fault> palette_picture_faults(const vfs::vfs& files,
                                                  const supply::content_source& content) {
    std::vector<picture_fault> out;
    const std::string cockpit_file = "content/cockpit.json", layout_file = "layouts/cockpit.json";
    judge(files, content.cockpit().picture, cockpit_file, "'picture'", "palette_pictures.cockpit",
          out);
    judge(files, content.cockpit().bracket_picture, cockpit_file, "'bracket_picture'",
          "palette_pictures.bracket", out);
    if (const auto layout = content.cockpit_layout()) {
        for (auto& fault : dial_picture_faults(files, *layout, layout_file))
            out.push_back(std::move(fault));
        // (A craft's frame is a picture laid over the view, which may be in full colour.)
        for (std::size_t i = 0; i < layout->crafts.size(); ++i)
            judge(files, layout->crafts[i].panel, layout_file,
                  "crafts[" + std::to_string(i) + "] 'panel'", "palette_pictures.craft_panel", out);
    }
    if (const auto& page = content.trading().page) {
        // (The page's words and boxes take their colours from either.)
        const auto &backdrop = page->page.layout.backdrop, &sheet = page->page.layout.sheet;
        const auto under = about(files, backdrop), cuts = about(files, sheet);
        if (under && cuts && !under->pal && !cuts->pal)
            out.push_back(
                {screens::trade_page_record_file, "pictures",
                 core::tr("palette_pictures.trade", {path_of(backdrop), path_of(sheet)})});
    }
    return out;
}

} // namespace starspeed::games::pack
