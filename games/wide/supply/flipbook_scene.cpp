#include "games/wide/supply/flipbook_scene.h"

#include "core/json_fault.h"
#include "core/words.h"
#include "games/common/animation/animation_system.h"
#include "games/common/supply/picture_words.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;
namespace anim = animation;

core::error bad(const std::string& where, const std::string& why) {
    return core::error{core::errc::invalid, where + ": " + why};
}

/// Whether `v` is a whole number from `low` to `high`.
bool whole(const json& v, long long low, long long high) {
    return v.is_number_integer() && v.get<long long>() >= low && v.get<long long>() <= high;
}

/// Whether `v` is a list of `n` whole numbers from `low` to `high`.
bool numbers(const json& v, std::size_t n, long long low, long long high) {
    return v.is_array() && v.size() == n &&
           std::ranges::all_of(v, [&](const json& x) { return whole(x, low, high); });
}

/// A plain file name: letters, digits, '.', '-' and '_', not beginning with '.'.
bool plain(const std::string& name) {
    return !name.empty() && name.size() <= 64 && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

/// What is wrong with a scene's key `key` having `value` (empty if nothing is).
std::string key_problem(const std::string& key, const json& value) {
    const auto must = [&](const std::string& what) {
        return core::tr("flipbook_scene.must", {key, what});
    };
    if (key == "kind" && value == "sprite")
        return core::tr("flipbook_scene.sprite_speaker_which_only_conversations");
    if (key == "kind")
        return value == "speaker"
                   ? ""
                   : must(core::tr("flipbook_scene.speaker_terrain_picture_not_flip"));
    if (key == "speaker" || key == "terrain" || key == "picture")
        return value.is_string() ? "" : must("a text");
    if (key == "species")
        return whole(value, 0, 1000) ? ""
                                     : must(core::tr("flipbook_scene.whole_number_from_0_1000"));
    if (key == "space" || key == "frame_size")
        return numbers(value, 2, 1, 16384)
                   ? ""
                   : must(core::tr("flipbook_scene.two_whole_numbers_from_1"));
    if (key == "at")
        return numbers(value, 2, -4096, 4096)
                   ? ""
                   : must(core::tr("flipbook_scene.two_whole_numbers_from_4096"));
    if (key == "frames" || key == "loop")
        return value.is_array() ? "" : must("a list");
    if (key == "ticks_a_frame")
        return whole(value, 1, flipbook_most_ticks)
                   ? ""
                   : must(core::tr("flipbook_scene.whole_number_from_1_255"));
    return core::tr("flipbook_scene.not_key_scene", {key});
}

/// Appends a 16-bit word, low byte first.
void put_word(core::byte_vector& out, int v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFF));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
}

/// A control instruction that pushes the constant `v`.
void push_constant(core::byte_vector& out, int v) {
    out.push_back(static_cast<std::uint8_t>(anim::control_op::push));
    out.push_back(0);
    put_word(out, v);
}

} // namespace

core::result<formats::pan_file> read_flipbook_scene(std::string_view text, const std::string& where,
                                                    const sheet_loader& load, bool full_colour) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            bad(where, core::tr("flipbook_scene.not_json", {core::json_fault_note(text)})));
    if (!in.is_object())
        return std::unexpected(bad(where, core::tr("flipbook_scene.must_object")));
    for (const auto& [key, value] : in.items())
        if (const auto why = key_problem(key, value); !why.empty())
            return std::unexpected(bad(where, why));
    for (const char* key : {"picture", "at", "frames", "loop", "ticks_a_frame"})
        if (!in.contains(key))
            return std::unexpected(bad(where, core::tr("flipbook_scene.needed", {key})));
    const auto picture = in.at("picture").get<std::string>();
    if (!plain(picture))
        return std::unexpected(bad(where, core::tr("flipbook_scene.picture_must_plain_file_name")));
    const auto& frames = in.at("frames");
    if (frames.empty() || frames.size() > flipbook_most_frames)
        return std::unexpected(bad(where, core::tr("flipbook_scene.frames_must_list_1_250")));
    const auto& loop = in.at("loop");
    if (loop.empty() || loop.size() > flipbook_most_loop)
        return std::unexpected(bad(where, core::tr("flipbook_scene.loop_must_list_1_256")));
    for (std::size_t i = 0; i < loop.size(); ++i)
        if (!whole(loop[i], 0, static_cast<long long>(frames.size()) - 1))
            return std::unexpected(
                bad(where, core::tr("flipbook_scene.loop_not_frame_frames", {std::to_string(i)})));

    auto sheet = load(picture);
    if (!sheet)
        return std::unexpected(
            bad(where, core::tr("flipbook_scene.picture", {sheet.error().message})));
    if (!sheet->valid() || (sheet->format != content::pixel_format::indexed8 && !full_colour))
        return std::unexpected(bad(
            where, core::tr("flipbook_scene.picture_must_palette_picture",
                            {core::tr(make_palette_words), picture, not_palette_words(*sheet)})));

    const auto bytes = static_cast<std::ptrdiff_t>(sheet->bytes_per_pixel());
    formats::pan_file pan;
    if (sheet->pal)
        pan.palette = formats::palette_range{sheet->pal_first, sheet->pal_last, *sheet->pal};
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::string here = "'frames' " + std::to_string(i);
        const auto& f = frames[i];
        if (!numbers(f, 4, 0, 16384) || f[2] < 1 || f[3] < 1)
            return std::unexpected(
                bad(where, core::tr("flipbook_scene.must_x_y_width_height", {here})));
        const int x = f[0], y = f[1], w = f[2], h = f[3];
        if (x + w > sheet->width || y + h > sheet->height)
            return std::unexpected(bad(where, here + " is not wholly inside the picture"));
        content::image cut;
        cut.width = w, cut.height = h;
        cut.format = sheet->format;
        cut.pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) *
                          static_cast<std::size_t>(bytes));
        for (int row = 0; row < h; ++row)
            std::copy_n(sheet->pixels.begin() +
                            (static_cast<std::ptrdiff_t>(y + row) * sheet->width + x) * bytes,
                        w * bytes,
                        cut.pixels.begin() + static_cast<std::ptrdiff_t>(row) * w * bytes);
        pan.cel_table[i] = 1;
        pan.sprites.push_back(std::move(cut));
        pan.sprite_four_bit.push_back(false);
    }
    pan.max_x = in.contains("space") ? in.at("space")[0].get<int>() - 1 : sheet->width - 1;
    pan.max_y = in.contains("space") ? in.at("space")[1].get<int>() - 1 : sheet->height - 1;

    // The control script spawns one actor and halts; the actor's script shows each frame of the
    // loop in turn, `ticks_a_frame` times (at the rate of 255 it runs every tick), then starts
    // over.
    const int ticks = in.at("ticks_a_frame").get<int>();
    const int spawn_rate = 255;
    core::byte_vector control;
    for (const int v : {0 /* script, patched below */, 1, -1, in.at("at")[0].get<int>(),
                        in.at("at")[1].get<int>(), spawn_rate, 1})
        push_constant(control, v);
    control.push_back(static_cast<std::uint8_t>(anim::control_op::spawn));
    control.push_back(static_cast<std::uint8_t>(anim::control_op::halt));
    const auto script_at = control.size();
    control[2] = static_cast<std::uint8_t>(script_at & 0xFF);
    control[3] = static_cast<std::uint8_t>(script_at >> 8);
    for (const auto& frame : loop) {
        control.push_back(static_cast<std::uint8_t>(anim::actor_op::loop_start));
        put_word(control, ticks);
        const auto show_at = control.size();
        control.push_back(static_cast<std::uint8_t>(anim::actor_op::show));
        control.push_back(static_cast<std::uint8_t>(frame.get<int>())); // (a cel is one byte)
        control.push_back(static_cast<std::uint8_t>(anim::actor_op::loop_end));
        put_word(control, static_cast<int>(show_at));
    }
    control.push_back(static_cast<std::uint8_t>(anim::actor_op::rewind));
    pan.control = std::move(control);
    pan.endless = true;
    return pan;
}

core::result<content::image> read_terrain_scene(std::string_view text, const std::string& where,
                                                const sheet_loader& load) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(
            bad(where, core::tr("flipbook_scene.not_json", {core::json_fault_note(text)})));
    if (!in.is_object())
        return std::unexpected(bad(where, core::tr("flipbook_scene.must_object")));
    for (const auto& [key, value] : in.items()) {
        const auto must = [&](const std::string& what) {
            return std::unexpected(bad(where, core::tr("flipbook_scene.must", {key, what})));
        };
        if (key == "kind") {
            if (value != "terrain")
                return must("\"terrain\"");
        } else if (key == "picture" || key == "system") {
            if (!value.is_string())
                return must("a text");
        } else if (key == "space" || key == "size") {
            if (!numbers(value, 2, 1, 16384))
                return must(core::tr("flipbook_scene.two_whole_numbers_from_1"));
        } else if (key == "at") {
            if (!numbers(value, 2, -4096, 4096))
                return must(core::tr("flipbook_scene.two_whole_numbers_from_4096"));
        } else if (key == "turns") {
            if (!value.is_array() || value.size() > 16)
                return must(core::tr("flipbook_scene.list_most_16_runs_colours"));
            for (const auto& run : value)
                if (!run.is_object() || run.size() != 3 || !run.contains("first") ||
                    !run.contains("count") || !run.contains("way") ||
                    !whole(run.at("first"), 0, 255) || !whole(run.at("count"), 1, 256) ||
                    !(run.at("way") == 1 || run.at("way") == -1))
                    return must(core::tr("flipbook_scene.runs_first_0_255_count"));
        } else if (key == "sprites") {
            // (Read by `read_terrain_sprites`.)
        } else {
            return std::unexpected(bad(where, core::tr("flipbook_scene.not_key_terrain", {key})));
        }
    }
    for (const char* key : {"kind", "picture"})
        if (!in.contains(key))
            return std::unexpected(bad(where, core::tr("flipbook_scene.needed", {key})));
    const auto picture = in.at("picture").get<std::string>();
    if (!plain(picture))
        return std::unexpected(bad(where, core::tr("flipbook_scene.picture_must_plain_file_name")));
    auto sheet = load(picture);
    if (!sheet)
        return std::unexpected(
            bad(where, core::tr("flipbook_scene.picture", {sheet.error().message})));
    const bool full = sheet->format == content::pixel_format::rgba8;
    if (!sheet->valid() || (!full && !sheet->pal))
        return std::unexpected(bad(where, core::tr("flipbook_scene.terrain_picture_has_no_colours",
                                                   {picture, not_palette_words(*sheet)})));
    return std::move(*sheet);
}

} // namespace starspeed::games::supply
