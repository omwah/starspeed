#include "games/wide/screens/blow_art.h"

#include "core/words.h"
#include "games/common/combat/fight_effects.h"

#include <cstddef>
#include <exception>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace starspeed::games::screens {

namespace {

using json = nlohmann::json;

blow_art::frame cut_out(const content::image& sheet, const json& box, const std::string& name) {
    if (!box.is_array() || box.size() != 4)
        throw std::runtime_error(core::tr("blow_art.cut_must_x_y_width", {name}));
    const int x = box[0].get<int>(), y = box[1].get<int>(), w = box[2].get<int>(),
              h = box[3].get<int>();
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > sheet.width || y + h > sheet.height)
        throw std::runtime_error(core::tr("blow_art.cut_lies_outside_picture", {name}));
    auto out = std::make_shared<content::image>();
    out->width = w, out->height = h;
    out->pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int row = 0; row < h; ++row)
        for (int col = 0; col < w; ++col)
            out->pixels[static_cast<std::size_t>(row * w + col)] =
                sheet.pixels[static_cast<std::size_t>((y + row) * sheet.width + x + col)];
    return out;
}

std::pair<int, int> pair_of(const json& v, const std::string& what) {
    if (!v.is_array() || v.size() != 2)
        throw std::runtime_error(core::tr("blow_art.must_x_y", {what}));
    return {v[0].get<int>(), v[1].get<int>()};
}

} // namespace

std::string blow_art::read(std::string_view cuts_json, const content::image& sheet, blow_art& out) {
    try {
        if (sheet.format != content::pixel_format::indexed8 || !sheet.valid())
            return core::tr("blow_art.picture_not_palette_picture");
        const auto doc = json::parse(cuts_json);
        const auto& cuts = doc.at("cuts");
        blow_art made;
        const auto cut = [&](const json& name) {
            const auto key = name.get<std::string>();
            if (!cuts.contains(key))
                throw std::runtime_error(core::tr("blow_art.strip_mark_names_cut_not", {key}));
            return cut_out(sheet, cuts.at(key), key);
        };
        if (doc.contains("strips"))
            for (const auto& [name, entry] : doc.at("strips").items()) {
                strip s;
                for (const auto& key : entry.at("frames"))
                    s.frames.push_back(cut(key));
                if (s.frames.empty())
                    throw std::runtime_error(core::tr("blow_art.strip_has_no_frames", {name}));
                std::tie(s.centre_x, s.centre_y) = pair_of(entry.at("centre"), name + " centre");
                s.loops = entry.value("loops", false);
                made.strips.emplace(name, std::move(s));
            }
        if (doc.contains("marks")) {
            const auto& m = doc.at("marks");
            for (const auto& key : m.at("scorch"))
                made.scorch.push_back(cut(key));
            for (const auto& key : m.at("crack"))
                made.crack.push_back(cut(key));
            std::tie(made.mark_centre_x, made.mark_centre_y) =
                pair_of(m.at("centre"), core::tr("blow_art.marks_centre"));
        }
        out = std::move(made);
        return {};
    } catch (const std::exception& e) {
        return e.what();
    }
}

std::vector<std::string> blow_art::lacks(const combat::fight_effects& effects) const {
    std::vector<std::string> out;
    const auto need = [&](const combat::hit_look& look) {
        if (!look.picture.empty() && !strips.contains(look.picture))
            out.push_back("strip " + look.picture);
    };
    for (const auto* table : {&effects.dealt, &effects.taken})
        for (const auto& by_weapon : *table)
            for (const auto& look : by_weapon)
                need(look);
    if (!effects.viewport.picture.empty() && (scorch.empty() || crack.empty()))
        out.push_back(core::tr("blow_art.marks"));
    const auto need_strip = [&](const std::string& name) {
        if (!name.empty() && !strips.contains(name))
            out.push_back("strip " + name);
    };
    for (const auto& burst : effects.destroyed) {
        for (const auto& piece : burst.pieces)
            need_strip(piece);
        need_strip(burst.embers);
    }
    return out;
}

} // namespace starspeed::games::screens
