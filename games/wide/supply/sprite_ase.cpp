#include "games/wide/supply/sprite_ase.h"

#include "core/words.h"
#include "wide/formats/aseprite_read.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

namespace anim = animation;
namespace limits = animation::sprite_limits;
using nlohmann::json;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// A plain name: letters, digits, '.', '-' and '_', not beginning with '.', at most 32 long.
bool plain(const std::string& name) {
    return !name.empty() && name.size() <= static_cast<std::size_t>(limits::name) &&
           name.front() != '.' && std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

constexpr const char* name_words = "sprite_ase.name_words";

/// A slice as runs of frames: where its point is on each (its pivot, or its middle), from each
/// key to the next; a key of no size leaves the frames to the next key without the point.
core::result<std::vector<anim::sprite_point_run>> runs_of(const formats::aseprite_slice& slice,
                                                          int frames, const std::string& where) {
    auto keys = slice.keys;
    std::ranges::stable_sort(keys, {}, &formats::aseprite_slice_key::frame);
    std::vector<anim::sprite_point_run> runs;
    for (std::size_t i = 0; i < keys.size(); ++i) {
        const auto& k = keys[i];
        const std::string here = core::tr("sprite_ase.slice", {slice.name});
        if (k.frame < 0 || k.frame >= frames)
            return std::unexpected(bad(where, core::tr("sprite_ase.has_key_on_frame_which",
                                                       {here, std::to_string(k.frame)})));
        if (i > 0 && keys[i - 1].frame == k.frame)
            return std::unexpected(bad(where, core::tr("sprite_ase.has_two_keys_on_frame",
                                                       {here, std::to_string(k.frame)})));
        if (k.w == 0 && k.h == 0)
            continue;
        const long long x = static_cast<long long>(k.x) +
                            (k.has_pivot ? k.pivot_x : static_cast<long long>(k.w) / 2);
        const long long y = static_cast<long long>(k.y) +
                            (k.has_pivot ? k.pivot_y : static_cast<long long>(k.h) / 2);
        if (x < -limits::place || x > limits::place || y < -limits::place || y > limits::place)
            return std::unexpected(bad(where, core::tr("sprite_ase.on_frame_more_than_4096",
                                                       {here, std::to_string(k.frame)})));
        const int to = i + 1 < keys.size() ? keys[i + 1].frame - 1 : frames - 1;
        runs.push_back({k.frame, to, static_cast<int>(x), static_cast<int>(y)});
    }
    return runs;
}

const char* direction_words(anim::sprite_direction d) {
    switch (d) {
    case anim::sprite_direction::reverse:
        return "reverse";
    case anim::sprite_direction::pingpong:
        return "pingpong";
    case anim::sprite_direction::pingpong_reverse:
        return "pingpong_reverse";
    case anim::sprite_direction::forward:
        break;
    }
    return "forward";
}

/// `v` on one line, with a space after each colon and comma, its keys in the order given.
std::string one_line(const nlohmann::ordered_json& v) {
    if (v.is_object()) {
        std::string out = "{";
        for (const auto& [key, value] : v.items())
            out += (out.size() > 1 ? ", " : "") + json(key).dump() + ": " + one_line(value);
        return out + "}";
    }
    if (v.is_array()) {
        std::string out = "[";
        for (const auto& value : v)
            out += (out.size() > 1 ? ", " : "") + one_line(value);
        return out + "]";
    }
    return v.dump(-1, ' ', false);
}

std::string pair_text(int x, int y) {
    return "[" + std::to_string(x) + ", " + std::to_string(y) + "]";
}

} // namespace

std::vector<int> ticks_of_milliseconds(const std::vector<int>& ms) {
    std::vector<int> out;
    long long sum = 0, given = 0;
    for (const int m : ms) {
        sum += std::max(m, 0);
        const long long end = (sum * 70 + 500) / 1000;
        const long long ticks = std::max<long long>(1, end - given);
        out.push_back(static_cast<int>(ticks));
        given += ticks;
    }
    return out;
}

std::optional<frame_grid> grid_of(int frames, int width, int height) {
    if (frames < 1 || width < 1 || height < 1 || width > limits::side)
        return std::nullopt;
    frame_grid g;
    g.columns = std::min(frames, limits::side / width);
    g.rows = (frames + g.columns - 1) / g.columns;
    if (static_cast<long long>(g.rows) * height > limits::side)
        return std::nullopt;
    return g;
}

core::result<anim::sprite_sheet> read_aseprite_sprite(std::span<const std::uint8_t> bytes,
                                                      const std::string& where,
                                                      const game_palette* palette) {
    formats::aseprite_limits caps;
    caps.side = limits::side;
    caps.frames = limits::frames;
    caps.pixels = static_cast<std::uint64_t>(limits::pixels);
    auto file = formats::decode_aseprite(bytes, caps);
    if (!file)
        return std::unexpected(bad(where, file.error().message));
    if (!file->full_colour && file->transparent != 0)
        return std::unexpected(
            bad(where, core::tr("sprite_ase.transparent_colour_entry_games_clear",
                                {std::to_string(file->transparent)})));
    anim::sprite_sheet out;
    if (file->full_colour) {
        // (Its own colours, each pixel's: it has no palette.)
    } else if (palette) {
        content::palette own = palette->colours;
        for (int e = 1; e < file->colours; ++e)
            own.colors[static_cast<std::size_t>(e)] = file->pal.colors[static_cast<std::size_t>(e)];
        if (const auto runs = differing_entries(own, *palette); !runs.empty())
            return std::unexpected(
                bad(where, core::tr("sprite_ase.palette_differs_from_games_entries",
                                    {palette->from, runs_text(runs)})));
        out.palette = own;
    } else {
        out.palette = file->pal;
    }
    out.pal_first = 0, out.pal_last = 255;

    const int count = static_cast<int>(file->frames.size());
    const auto grid = grid_of(count, file->width, file->height);
    if (!grid)
        return std::unexpected(
            bad(where, core::tr("sprite_ase.frames_do_not_fit_sheet",
                                {std::to_string(count), std::to_string(file->width),
                                 std::to_string(file->height)})));
    const auto ticks = ticks_of_milliseconds(file->durations);
    for (int k = 0; k < count; ++k) {
        if (ticks[static_cast<std::size_t>(k)] > limits::ticks)
            return std::unexpected(
                bad(where, core::tr("sprite_ase.frame_shown_more_than_7000", {std::to_string(k)})));
        anim::sprite_frame f;
        f.x = (k % grid->columns) * file->width;
        f.y = (k / grid->columns) * file->height;
        f.w = file->width, f.h = file->height;
        f.ticks = ticks[static_cast<std::size_t>(k)];
        auto& drawn = file->frames[static_cast<std::size_t>(k)];
        if (file->full_colour) {
            anim::sprite_frame whole; // (the frame alone is its sheet here)
            whole.w = f.w, whole.h = f.h;
            anim::take_full_colour(whole, drawn, nullptr);
            f.picture = std::move(whole.picture);
            f.part_x = whole.part_x, f.part_y = whole.part_y;
            drawn = {};
        } else {
            f.picture = std::move(drawn);
            f.picture.pal.reset();
        }
        out.frames.push_back(std::move(f));
    }

    std::set<std::string> names;
    for (const auto& t : file->tags) {
        const std::string here = core::tr("sprite_ase.tag", {t.name});
        if (!plain(t.name))
            return std::unexpected(
                bad(where, core::tr("sprite_ase.tags_name_must", {here, core::tr(name_words)})));
        if (!names.insert(t.name).second)
            return std::unexpected(bad(where, core::tr("sprite_ase.two_tags_called", {t.name})));
        if (t.from < 0 || t.to >= count || t.from > t.to)
            return std::unexpected(
                bad(where, core::tr("sprite_ase.runs_from_frame_which_file",
                                    {here, std::to_string(t.from), std::to_string(t.to)})));
        if (t.direction < 0 || t.direction > 3)
            return std::unexpected(bad(where, core::tr("sprite_ase.goes_way_not_read",
                                                       {here, std::to_string(t.direction)})));
        anim::sprite_tag tag;
        tag.name = t.name;
        tag.from = t.from, tag.to = t.to;
        tag.direction = static_cast<anim::sprite_direction>(t.direction);
        tag.repeat = std::clamp(t.repeat, 0, limits::repeat);
        out.tags.push_back(std::move(tag));
    }
    if (out.tags.empty())
        return std::unexpected(bad(where, core::tr("sprite_ase.has_no_tags_tag_frames")));
    std::ranges::sort(out.tags, {}, &anim::sprite_tag::name);

    std::set<std::string> slices;
    for (const auto& s : file->slices) {
        if (!plain(s.name))
            return std::unexpected(bad(where, core::tr("sprite_ase.slice_slices_name_must",
                                                       {s.name, core::tr(name_words)})));
        if (!slices.insert(s.name).second)
            return std::unexpected(bad(where, core::tr("sprite_ase.two_slices_called", {s.name})));
        auto runs = runs_of(s, count, where);
        if (!runs)
            return std::unexpected(runs.error());
        if (s.name == origin_slice) {
            for (const auto& r : *runs)
                for (int k = r.from; k <= r.to; ++k) {
                    auto& f = out.frames[static_cast<std::size_t>(k)];
                    f.origin_x = r.x, f.origin_y = r.y;
                }
            continue;
        }
        if (runs->empty())
            continue;
        if (out.points.size() >= static_cast<std::size_t>(limits::points))
            return std::unexpected(bad(where, core::tr("sprite_ase.has_more_than_32_slices")));
        out.points.push_back({s.name, std::move(*runs)});
    }
    std::ranges::sort(out.points, {}, &anim::sprite_point::name);
    return out;
}

content::image sheet_of(const anim::sprite_sheet& sprite) {
    content::image sheet;
    for (const auto& f : sprite.frames) {
        sheet.width = std::max(sheet.width, f.x + f.w);
        sheet.height = std::max(sheet.height, f.y + f.h);
    }
    const bool full = !sprite.frames.empty() &&
                      sprite.frames.front().picture.format == content::pixel_format::rgba8;
    const auto pixel = full ? 4 : 1;
    sheet.pixels.assign(static_cast<std::size_t>(sheet.width) *
                            static_cast<std::size_t>(sheet.height) *
                            static_cast<std::size_t>(pixel),
                        0);
    if (full) {
        sheet.format = content::pixel_format::rgba8;
        for (const auto& f : sprite.frames) {
            const auto& part = f.picture;
            const auto row = static_cast<std::ptrdiff_t>(part.width) * pixel;
            for (int y = 0; y < part.height; ++y)
                std::copy_n(part.pixels.begin() + y * row, row,
                            sheet.pixels.begin() +
                                (static_cast<std::ptrdiff_t>(f.y + f.part_y + y) * sheet.width +
                                 f.x + f.part_x) *
                                    pixel);
        }
        return sheet;
    }
    for (const auto& f : sprite.frames)
        for (int y = 0; y < f.h; ++y)
            std::copy_n(f.picture.pixels.begin() + static_cast<std::ptrdiff_t>(y) * f.w, f.w,
                        sheet.pixels.begin() + static_cast<std::ptrdiff_t>(f.y + y) * sheet.width +
                            f.x);
    sheet.pal = sprite.palette ? *sprite.palette : content::palette{};
    sheet.pal_first = 0, sheet.pal_last = 255;
    return sheet;
}

std::string sprite_json_text(const anim::sprite_sheet& sprite, const std::string& sheet,
                             std::string_view kept, bool points_kept) {
    const auto old = nlohmann::ordered_json::parse(kept, nullptr, false);
    const bool keep = !old.is_discarded() && old.is_object();
    std::string out = "{\n  \"format\": 1,\n  \"sheet\": " + json(sheet).dump() + ",\n";
    // (The mask is a picture of the maker's own beside the sheet, which the import does not write.)
    if (keep && old.contains("dye_mask") && old.at("dye_mask").is_string())
        out += "  \"dye_mask\": " + old.at("dye_mask").dump() + ",\n";
    out += "  \"frames\": [\n";
    for (std::size_t k = 0; k < sprite.frames.size(); ++k) {
        const auto& f = sprite.frames[k];
        out += "    {\"cut\": [" + std::to_string(f.x) + ", " + std::to_string(f.y) + ", " +
               std::to_string(f.w) + ", " + std::to_string(f.h) +
               "], \"origin\": " + pair_text(f.origin_x, f.origin_y) +
               ", \"ticks\": " + std::to_string(f.ticks) + "}" +
               (k + 1 < sprite.frames.size() ? ",\n" : "\n");
    }
    out += "  ],\n  \"tags\": {\n";
    for (std::size_t i = 0; i < sprite.tags.size(); ++i) {
        const auto& t = sprite.tags[i];
        out += "    " + json(t.name).dump() + ": {\"from\": " + std::to_string(t.from) +
               ", \"to\": " + std::to_string(t.to);
        if (t.direction != anim::sprite_direction::forward)
            out += std::string(", \"direction\": \"") + direction_words(t.direction) + "\"";
        if (t.repeat != 0)
            out += ", \"repeat\": " + std::to_string(t.repeat);
        // (What an Aseprite file cannot say of a tag is kept from the JSON there before.)
        if (keep && old.contains("tags") && old.at("tags").is_object() &&
            old.at("tags").contains(t.name) && old.at("tags").at(t.name).is_object())
            for (const char* key : {"next", "mirror_as"})
                if (old.at("tags").at(t.name).contains(key))
                    out += std::string(", \"") + key +
                           "\": " + one_line(old.at("tags").at(t.name).at(key));
        out += std::string("}") + (i + 1 < sprite.tags.size() ? ",\n" : "\n");
    }
    out += "  }";
    // (A tag that brings events of its own has those, and no others.)
    std::vector<std::pair<std::string, std::string>> events;
    for (const auto& t : sprite.tags) {
        std::string own;
        for (const auto& e : t.events)
            own += (own.empty() ? "" : ", ") + json(std::to_string(e.frame)).dump() + ": " +
                   json(e.name).dump();
        if (!own.empty())
            events.emplace_back(t.name, "{" + own + "}");
    }
    if (keep && old.contains("events") && old.at("events").is_object())
        for (const auto& [tag, frames] : old.at("events").items())
            if (std::ranges::find(events, tag, &std::pair<std::string, std::string>::first) ==
                events.end())
                events.emplace_back(tag, one_line(frames));
    if (!events.empty() || (keep && old.contains("events") && old.at("events").is_object())) {
        out += ",\n  \"events\": {\n";
        std::size_t i = 0;
        for (const auto& [tag, frames] : events)
            out += "    " + json(tag).dump() + ": " + frames + (++i < events.size() ? ",\n" : "\n");
        out += "  }";
    }
    std::vector<std::pair<std::string, std::string>> points;
    for (const auto& p : sprite.points) {
        std::string at;
        const int last = static_cast<int>(sprite.frames.size()) - 1;
        if (p.runs.size() == 1 && p.runs[0].from == 0 && p.runs[0].to == last) {
            at = "{\"at\": " + pair_text(p.runs[0].x, p.runs[0].y) + "}";
        } else {
            at = "[\n";
            for (std::size_t r = 0; r < p.runs.size(); ++r)
                at += "      {\"from\": " + std::to_string(p.runs[r].from) +
                      ", \"to\": " + std::to_string(p.runs[r].to) +
                      ", \"at\": " + pair_text(p.runs[r].x, p.runs[r].y) + "}" +
                      (r + 1 < p.runs.size() ? ",\n" : "\n");
            at += "    ]";
        }
        points.emplace_back(p.name, std::move(at));
    }
    if (points_kept && keep && old.contains("points") && old.at("points").is_object())
        for (const auto& [name, at] : old.at("points").items())
            if (std::ranges::find(points, name, &std::pair<std::string, std::string>::first) ==
                points.end())
                points.emplace_back(name, one_line(at));
    if (!points.empty()) {
        out += ",\n  \"points\": {\n";
        std::size_t i = 0;
        for (const auto& [name, at] : points)
            out += "    " + json(name).dump() + ": " + at + (++i < points.size() ? ",\n" : "\n");
        out += "  }";
    }
    if (keep && old.contains("layers") && old.at("layers").is_object()) {
        out += ",\n  \"layers\": {\n";
        const auto& layers = old.at("layers");
        std::size_t i = 0;
        for (const auto& [name, layer] : layers.items())
            out += "    " + json(name).dump() + ": " + one_line(layer) +
                   (++i < layers.size() ? ",\n" : "\n");
        out += "  }";
    }
    if (keep && old.contains("hit"))
        out += ",\n  \"hit\": " + one_line(old.at("hit"));
    return out + "\n}\n";
}

std::string sprite_difference(const anim::sprite_sheet& json_sprite,
                              const anim::sprite_sheet& ase) {
    const auto n = [](std::size_t v) { return std::to_string(v); };
    if (json_sprite.frames.size() != ase.frames.size())
        return core::tr("sprite_ase.has_frames_ase",
                        {n(json_sprite.frames.size()), n(ase.frames.size())});
    for (std::size_t k = 0; k < ase.frames.size(); ++k) {
        const auto& a = json_sprite.frames[k];
        const auto& b = ase.frames[k];
        const std::string frame = "frame " + n(k);
        if (a.w != b.w || a.h != b.h)
            return core::tr("sprite_ase.ase", {frame, std::to_string(a.w), std::to_string(a.h),
                                               std::to_string(b.w), std::to_string(b.h)});
        if (a.ticks != b.ticks)
            return core::tr("sprite_ase.shown_ticks_ase",
                            {frame, std::to_string(a.ticks), std::to_string(b.ticks)});
        if (a.origin_x != b.origin_x || a.origin_y != b.origin_y)
            return core::tr("sprite_ase.s_origin_ase", {frame, pair_text(a.origin_x, a.origin_y),
                                                        pair_text(b.origin_x, b.origin_y)});
        if (a.picture.format != b.picture.format)
            return core::tr("sprite_ase.ase_not",
                            {frame, (a.picture.format == content::pixel_format::rgba8
                                         ? core::tr("sprite_ase.full_colour")
                                         : core::tr("sprite_ase.palette_colours"))});
        if (a.picture.pixels != b.picture.pixels || a.part_x != b.part_x || a.part_y != b.part_y)
            return core::tr("sprite_ase.s_pixels_not_ases", {frame});
    }
    // (The JSON may add to the .ase's tags what an Aseprite file cannot say: a 'next', and the
    // tags a 'mirror_as' makes.)
    for (const auto& b : ase.tags) {
        const int at = json_sprite.tag_index(b.name);
        if (at < 0)
            return core::tr("sprite_ase.has_no_tag_which_ase", {b.name});
        const auto& a = json_sprite.tags[static_cast<std::size_t>(at)];
        if (a.from != b.from || a.to != b.to || a.direction != b.direction || a.repeat != b.repeat)
            return core::tr("sprite_ase.tag_not_ases_frames_direction", {a.name});
    }
    for (const auto& a : json_sprite.tags)
        if (!a.mirrored && ase.tag_index(a.name) < 0)
            return core::tr("sprite_ase.has_tag_which_ase_has", {a.name});
    if (json_sprite.points.size() != ase.points.size())
        return core::tr("sprite_ase.has_points_ase_slices",
                        {n(json_sprite.points.size()), n(ase.points.size())});
    for (std::size_t i = 0; i < ase.points.size(); ++i) {
        const auto& a = json_sprite.points[i];
        const auto& b = ase.points[i];
        if (a.name != b.name)
            return core::tr("sprite_ase.has_point_where_ase_has", {a.name, b.name});
        const auto same = [](const anim::sprite_point_run& x, const anim::sprite_point_run& y) {
            return x.from == y.from && x.to == y.to && x.x == y.x && x.y == y.y;
        };
        if (!std::ranges::equal(a.runs, b.runs, same))
            return core::tr("sprite_ase.point_not_where_ases_slice", {a.name});
    }
    return {};
}

} // namespace starspeed::games::supply
