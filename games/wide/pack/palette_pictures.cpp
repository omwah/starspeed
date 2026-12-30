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

} // namespace

core::error picture_fault::error() const {
    return {core::errc::invalid, file + " " + place + ": " + what};
}

std::vector<named_picture> cockpit_pictures(const screens::cockpit_layout& layout,
                                            const std::string& file) {
    std::vector<named_picture> out;
    using part = named_picture::part;
    for (int i = 0; i < layout.dial_count; ++i)
        out.push_back({file, "dials[" + std::to_string(i) + "]",
                       std::string(layout.dials[static_cast<std::size_t>(i)].sheet_name()),
                       part::dial});
    for (std::size_t i = 0; i < layout.glows.size(); ++i)
        out.push_back(
            {file, "glows[" + std::to_string(i) + "]", layout.glows[i].picture, part::glow});
    for (std::size_t i = 0; i < layout.crafts.size(); ++i) {
        const std::string craft = "crafts[" + std::to_string(i) + "] ";
        out.push_back({file, craft + "'panel'", layout.crafts[i].panel, part::whole});
        out.push_back({file, craft + "'frame'", layout.crafts[i].frame, part::whole});
    }
    std::erase_if(out, [](const auto& one) { return one.name.empty(); });
    return out;
}

std::vector<picture_fault> palette_picture_faults(const vfs::vfs& files,
                                                  const supply::content_source& content) {
    std::vector<picture_fault> out;
    if (const auto& page = content.trading().page) {
        // (A grey picture says no colours, so it needs those of the other.)
        const auto &backdrop = page->page.layout.backdrop, &sheet = page->page.layout.sheet;
        const auto under = about(files, backdrop), cuts = about(files, sheet);
        const auto grey = [](const content::image& picture) {
            return picture.format == content::pixel_format::indexed8 && !picture.pal;
        };
        if (under && cuts && !under->pal && !cuts->pal && (grey(*under) || grey(*cuts)))
            out.push_back(
                {screens::trade_page_record_file, "pictures",
                 core::tr("palette_pictures.trade", {path_of(backdrop), path_of(sheet)})});
    }
    return out;
}

} // namespace starspeed::games::pack
