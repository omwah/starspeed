#include "games/wide/supply/sprite_json.h"

#include "core/json_fault.h"
#include "games/common/supply/picture_words.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

namespace {

using nlohmann::json;
namespace anim = animation;
namespace limits = animation::sprite_limits;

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

/// A plain name: letters, digits, '.', '-' and '_', not beginning with '.', at most `most` long.
bool plain(const std::string& name, std::size_t most) {
    return !name.empty() && name.size() <= most && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ||
                      c == '_';
           });
}

/// Whether `v` is a name of a tag, an event, a point or a layer.
bool name_like(const json& v) {
    return v.is_string() && plain(v.get<std::string>(), limits::name);
}

const std::string name_words = "a name of letters, digits, '.', '-' and '_' (at most 32)";

/// The keys of `in` not among `keys`: the first, or empty.
std::string stray_key(const json& in, std::initializer_list<const char*> keys) {
    for (const auto& [key, value] : in.items())
        if (std::ranges::find_if(keys, [&](const char* k) { return key == k; }) == keys.end())
            return key;
    return {};
}

core::result<anim::sprite_direction> direction_of(const json& v) {
    if (v == "forward")
        return anim::sprite_direction::forward;
    if (v == "reverse")
        return anim::sprite_direction::reverse;
    if (v == "pingpong")
        return anim::sprite_direction::pingpong;
    if (v == "pingpong_reverse")
        return anim::sprite_direction::pingpong_reverse;
    return core::fail(core::errc::invalid, "");
}

/// Cuts the pictures of `frames` (`only` not -1: of that one alone) from the sheet, and from its
/// dye mask where it has one. (Done only once every frame is known good, so that a sprite refused
/// for its size holds nothing.)
void cut_frames(std::vector<anim::sprite_frame>& frames, const content::image& sheet,
                const content::image* mask, int only) {
    for (auto& frame : frames) {
        if (only >= 0 && &frame != &frames[static_cast<std::size_t>(only)])
            continue;
        if (sheet.format == content::pixel_format::rgba8) {
            anim::take_full_colour(frame, sheet, mask);
            continue;
        }
        frame.picture.width = frame.w, frame.picture.height = frame.h;
        frame.picture.pixels.resize(static_cast<std::size_t>(frame.w) *
                                    static_cast<std::size_t>(frame.h));
        for (int row = 0; row < frame.h; ++row)
            std::copy_n(sheet.pixels.begin() +
                            (static_cast<std::ptrdiff_t>(frame.y + row) * sheet.width + frame.x),
                        frame.w,
                        frame.picture.pixels.begin() + static_cast<std::ptrdiff_t>(row) * frame.w);
    }
}

/// Cuts the frames of a sheet in full colour, and of its dye mask, from its rows as they are
/// unpacked: no more rows are held than the tallest frame has.
class frame_cutter final : public anim::frame_source {
public:
    /// (`only` not -1: that frame alone.)
    frame_cutter(const std::vector<anim::sprite_frame>& frames, opened_sheet sheet,
                 std::optional<opened_sheet> mask, int only, std::string told)
        : told_(std::move(told)) {
        planes_[0].opened = std::move(sheet);
        if (mask)
            planes_[1].opened = std::move(*mask);
        masked_ = mask.has_value();
        std::map<std::array<int, 4>, std::size_t> places; // (last row first, for the order)
        for (std::size_t i = 0; i < frames.size(); ++i) {
            const auto& f = frames[i];
            if (only >= 0 && static_cast<std::size_t>(only) != i)
                continue;
            tallest_ = std::max(tallest_, f.h);
            const auto [at, fresh] = places.try_emplace({f.y + f.h, f.x, f.w, f.h}, cuts_.size());
            if (fresh)
                cuts_.push_back({f, {}});
            cuts_[at->second].frames.push_back(static_cast<int>(i));
        }
        for (const auto& [place, cut] : places)
            order_.push_back(cut);
    }

    bool step(const taker& take) override {
        if (next_ == order_.size())
            return false;
        auto& cut = cuts_[order_[next_]];
        for (; rows_ < cut.about.y + cut.about.h; ++rows_)
            if (!read_row(planes_[0]) || (masked_ && !read_row(planes_[1])))
                return false; // (told of: the frames left have no pictures)
        anim::take_full_colour(cut.about, row_of(planes_[0]),
                               masked_ ? row_of(planes_[1]) : anim::row_of_pixels());
        take(cut.frames, cut.about);
        cut.about = {};
        return ++next_ < order_.size();
    }

private:
    struct plane {
        opened_sheet opened;
        std::unique_ptr<picture_rows> from;
        std::optional<content::image> all; ///< where it is not read by rows
        std::vector<std::uint8_t> lately;  ///< the last `tallest_` rows, each at its number's rest
        std::size_t line = 0;
    };
    struct one_cut {
        anim::sprite_frame about;
        std::vector<int> frames;
    };

    bool read_row(plane& p) {
        if (rows_ == 0) {
            p.line = static_cast<std::size_t>(p.opened.about.width) *
                     static_cast<std::size_t>(p.opened.about.bytes_per_pixel());
            if (p.opened.rows)
                p.from = p.opened.rows();
            if (p.from)
                p.lately.resize(p.line * static_cast<std::size_t>(tallest_));
        }
        if (p.from) {
            if (const auto* const row = p.from->next()) {
                std::copy_n(row, p.line, p.lately.data() + place_of(rows_, p.line));
                return true;
            }
            p.from = nullptr;
        }
        if (p.all)
            return true;
        auto all = p.opened.unpack();
        if (all && all->width == p.opened.about.width && all->format == p.opened.about.format &&
            all->height >= p.opened.about.height && all->valid()) {
            p.all = std::move(*all);
            return true;
        }
        std::fprintf(
            stderr, "warning: %s cannot be used: %s. The frames cut from it are not drawn.\n",
            told_.c_str(), all ? "it is not the picture it was" : all.error().message.c_str());
        return false;
    }
    std::size_t place_of(int row, std::size_t line) const {
        return static_cast<std::size_t>(row % tallest_) * line;
    }
    anim::row_of_pixels row_of(const plane& p) const {
        if (p.all)
            return
                [&p](int y) { return p.all->pixels.data() + static_cast<std::size_t>(y) * p.line; };
        return [this, &p](int y) { return p.lately.data() + place_of(y, p.line); };
    }

    std::string told_;
    std::array<plane, 2> planes_;
    bool masked_ = false;
    int tallest_ = 1, rows_ = 0;
    std::vector<one_cut> cuts_;
    std::vector<std::size_t> order_;
    std::size_t next_ = 0;
};

/// Reads the places of a sprite's frames in its sheet, whose size `sheet` tells (`cut_frames` gives
/// them their pictures).
core::result<std::vector<anim::sprite_frame>> read_frames(const json& frames,
                                                          const content::image& sheet,
                                                          const std::string& where,
                                                          const std::string& picture, int only) {
    if (!frames.is_array() || frames.empty() ||
        frames.size() > static_cast<std::size_t>(limits::frames))
        return std::unexpected(bad(where, "'frames' must be a list of 1 to 4096 frames"));
    std::vector<anim::sprite_frame> out;
    out.reserve(frames.size());
    long long pixels = 0; // (all the frames' cuts, told)
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::string here = "'frames' " + std::to_string(i);
        const auto& f = frames[i];
        if (!f.is_object())
            return std::unexpected(bad(where, here + " must be an object: {\"cut\": [x, y, width, "
                                                     "height], \"origin\": [x, y], \"ticks\": n}"));
        if (const auto key = stray_key(f, {"cut", "origin", "ticks"}); !key.empty())
            return std::unexpected(
                bad(where, here + ": '" + key + "' is not a key of a frame (cut, origin, ticks)"));
        if (!f.contains("cut") || !numbers(f.at("cut"), 4, 0, limits::side) || f.at("cut")[2] < 1 ||
            f.at("cut")[3] < 1)
            return std::unexpected(
                bad(where, here + " 'cut' must be [x, y, width, height]: whole numbers from 0 to "
                                  "4096, the size above 0"));
        if (!f.contains("ticks"))
            return std::unexpected(bad(where, here + " has no 'ticks': say how many ticks of the "
                                                     "game's clock (70 a second) it is shown for"));
        if (!whole(f.at("ticks"), 1, limits::ticks))
            return std::unexpected(
                bad(where, here + " 'ticks' must be a whole number from 1 to 7000"));
        anim::sprite_frame frame;
        frame.x = f.at("cut")[0], frame.y = f.at("cut")[1];
        frame.w = f.at("cut")[2], frame.h = f.at("cut")[3];
        frame.ticks = f.at("ticks");
        if (f.contains("origin")) {
            if (!numbers(f.at("origin"), 2, -limits::place, limits::place))
                return std::unexpected(
                    bad(where, here + " 'origin' must be two whole numbers from -4096 to 4096"));
            frame.origin_x = f.at("origin")[0], frame.origin_y = f.at("origin")[1];
        }
        if (only >= 0 && static_cast<int>(i) != only) {
            out.push_back(std::move(frame));
            continue;
        }
        if (frame.x + frame.w > sheet.width || frame.y + frame.h > sheet.height)
            return std::unexpected(bad(where, here + " is not wholly inside the sheet " + picture +
                                                  " (" + std::to_string(sheet.width) + " by " +
                                                  std::to_string(sheet.height) + ")"));
        pixels += static_cast<long long>(frame.w) * frame.h;
        if (pixels > limits::pixels)
            return std::unexpected(bad(
                where, here + ": the frames' cuts come to more than 67108864 pixels (64 MPx) all "
                              "told, from 'frames' 0 to this one: cut smaller frames, or fewer"));
        out.push_back(std::move(frame));
    }
    return out;
}

/// Reads the tags (with the tags `mirror_as` makes) and their events.
core::result<std::vector<anim::sprite_tag>> read_tags(const json& in, int frame_count,
                                                      const std::string& where) {
    const auto& tags = in.at("tags");
    if (!tags.is_object() || tags.empty())
        return std::unexpected(
            bad(where, "'tags' must be an object of at least one tag: {\"idle\": {\"from\": 0, "
                       "\"to\": 3}}"));
    const std::string last = std::to_string(frame_count - 1);
    std::vector<anim::sprite_tag> out;
    std::set<std::string> names;
    for (const auto& [name, t] : tags.items())
        names.insert(name);
    for (const auto& [name, t] : tags.items()) {
        const std::string here = "'tags' " + name;
        if (!plain(name, limits::name))
            return std::unexpected(bad(where, here + ": a tag's name must be " + name_words));
        if (!t.is_object())
            return std::unexpected(
                bad(where, here + " must be an object: {\"from\": 0, \"to\": 3}"));
        if (const auto key =
                stray_key(t, {"from", "to", "direction", "repeat", "next", "mirror_as"});
            !key.empty())
            return std::unexpected(bad(where, here + ": '" + key +
                                                  "' is not a key of a tag (from, to, direction, "
                                                  "repeat, next, mirror_as)"));
        for (const char* key : {"from", "to"})
            if (!t.contains(key) || !whole(t.at(key), 0, frame_count - 1))
                return std::unexpected(bad(
                    where, here + " '" + key + "' must be a frame of the sprite, 0 to " + last));
        anim::sprite_tag tag;
        tag.name = name;
        tag.from = t.at("from"), tag.to = t.at("to");
        if (tag.from > tag.to)
            return std::unexpected(bad(where, here + " 'from' must not be after 'to' (a tag "
                                                     "played backward says \"direction\": "
                                                     "\"reverse\")"));
        if (t.contains("direction")) {
            const auto d = direction_of(t.at("direction"));
            if (!d)
                return std::unexpected(
                    bad(where, here + " 'direction' must be \"forward\", \"reverse\", "
                                      "\"pingpong\" or \"pingpong_reverse\""));
            tag.direction = *d;
        }
        if (t.contains("repeat")) {
            if (!whole(t.at("repeat"), 0, limits::repeat))
                return std::unexpected(bad(
                    where, here + " 'repeat' must be a whole number from 0 (for ever) to 65535"));
            tag.repeat = t.at("repeat");
        }
        if (t.contains("next")) {
            if (!name_like(t.at("next")))
                return std::unexpected(bad(where, here + " 'next' must be " + name_words));
            tag.next = t.at("next"); // (checked once every tag, mirrors with them, is known)
        }
        out.push_back(tag);
        if (t.contains("mirror_as")) {
            if (!name_like(t.at("mirror_as")))
                return std::unexpected(bad(where, here + " 'mirror_as' must be " + name_words));
            auto mirror = tag;
            mirror.name = t.at("mirror_as");
            mirror.mirrored = true;
            if (!names.insert(mirror.name).second)
                return std::unexpected(bad(where, here + " 'mirror_as' names '" + mirror.name +
                                                      "', which is a tag already"));
            out.push_back(std::move(mirror));
        }
    }
    if (out.size() > static_cast<std::size_t>(limits::tags))
        return std::unexpected(
            bad(where, "'tags' are more than 256 (the tags 'mirror_as' makes counted)"));
    // (A tag's `next` may name a tag of 'tags' or one a 'mirror_as' makes.)
    for (const auto& tag : out)
        if (!tag.mirrored && !tag.next.empty() && !names.contains(tag.next))
            return std::unexpected(bad(where, "'tags' " + tag.name +
                                                  " 'next' must name a tag of 'tags' or one a "
                                                  "'mirror_as' makes"));
    std::ranges::sort(out, {}, &anim::sprite_tag::name);

    if (in.contains("events")) {
        const auto& events = in.at("events");
        if (!events.is_object())
            return std::unexpected(
                bad(where, "'events' must be an object of tags, each of frames and the names fired "
                           "as they come up: {\"talk\": {\"5\": \"blink\"}}"));
        for (const auto& [name, frames] : events.items()) {
            const std::string here = "'events' " + name;
            if (!tags.contains(name))
                return std::unexpected(bad(where, here + ": there is no tag '" + name +
                                                      "' in 'tags' (a tag 'mirror_as' makes "
                                                      "takes its tag's events)"));
            if (!frames.is_object() || frames.size() > static_cast<std::size_t>(limits::events))
                return std::unexpected(bad(where, here + " must be an object of at most 256 "
                                                         "frames and names: {\"5\": \"blink\"}"));
            const auto& t = tags.at(name);
            const int from = t.at("from"), to = t.at("to");
            std::vector<anim::sprite_event> fired;
            for (const auto& [frame, event] : frames.items()) {
                int at = -1;
                if (!frame.empty() && frame.size() <= 4 && std::ranges::all_of(frame, [](char c) {
                        return std::isdigit(static_cast<unsigned char>(c));
                    }))
                    at = std::stoi(frame);
                if (at < from || at > to)
                    return std::unexpected(
                        bad(where, here + " '" + frame + "' is not a frame of the tag (" +
                                       std::to_string(from) + " to " + std::to_string(to) + ")"));
                if (!name_like(event))
                    return std::unexpected(bad(
                        where, here + " '" + frame + "': an event's name must be " + name_words));
                fired.push_back({at, event.get<std::string>()});
            }
            std::ranges::sort(fired, {}, &anim::sprite_event::frame);
            for (auto& tag : out)
                if (tag.name == name ||
                    (tag.mirrored && t.contains("mirror_as") && t.at("mirror_as") == tag.name))
                    tag.events = fired;
        }
    }
    return out;
}

/// Reads the points: each one object, or a list of them, of `at` with `from` and `to`.
core::result<std::vector<anim::sprite_point>> read_points(const json& points, int frame_count,
                                                          const std::string& where) {
    if (!points.is_object() || points.size() > static_cast<std::size_t>(limits::points))
        return std::unexpected(bad(where, "'points' must be an object of at most 32 points: "
                                          "{\"mouth\": {\"at\": [30, 40]}}"));
    std::vector<anim::sprite_point> out;
    for (const auto& [name, given] : points.items()) {
        const std::string here = "'points' " + name;
        if (!plain(name, limits::name))
            return std::unexpected(bad(where, here + ": a point's name must be " + name_words));
        const json runs = given.is_array() ? given : json::array({given});
        if (runs.empty())
            return std::unexpected(bad(where, here + " must say where the point is"));
        anim::sprite_point point;
        point.name = name;
        for (std::size_t i = 0; i < runs.size(); ++i) {
            const std::string at = given.is_array() ? here + " " + std::to_string(i) : here;
            const auto& r = runs[i];
            if (!r.is_object())
                return std::unexpected(bad(
                    where, at + " must be an object: {\"at\": [x, y], \"from\": 0, \"to\": 3}"));
            if (const auto key = stray_key(r, {"at", "from", "to"}); !key.empty())
                return std::unexpected(
                    bad(where, at + ": '" + key + "' is not a key of a point (at, from, to)"));
            if (!r.contains("at") || !numbers(r.at("at"), 2, -limits::place, limits::place))
                return std::unexpected(bad(where, at + " 'at' must be two whole numbers from "
                                                       "-4096 to 4096 (from the frame's top "
                                                       "left corner)"));
            anim::sprite_point_run run{0, frame_count - 1, r.at("at")[0], r.at("at")[1]};
            for (const char* key : {"from", "to"})
                if (r.contains(key) && !whole(r.at(key), 0, frame_count - 1))
                    return std::unexpected(bad(where, at + " '" + key +
                                                          "' must be a frame of the sprite, 0 to " +
                                                          std::to_string(frame_count - 1)));
            if (r.contains("from"))
                run.from = r.at("from");
            if (r.contains("to"))
                run.to = r.at("to");
            if (run.from > run.to)
                return std::unexpected(bad(where, at + " 'from' must not be after 'to'"));
            point.runs.push_back(run);
        }
        std::ranges::sort(point.runs, {}, &anim::sprite_point_run::from);
        for (std::size_t i = 1; i < point.runs.size(); ++i)
            if (point.runs[i].from <= point.runs[i - 1].to)
                return std::unexpected(bad(where, here + ": frame " +
                                                      std::to_string(point.runs[i].from) +
                                                      " is given twice"));
        out.push_back(std::move(point));
    }
    return out;
}

/// Reads the layers, each with the sprite it names.
core::result<std::vector<anim::sprite_layer>> read_layers(const json& layers,
                                                          const anim::sprite_sheet& sprite,
                                                          const std::string& where,
                                                          const sprite_loader& load) {
    if (!layers.is_object() || layers.size() > static_cast<std::size_t>(limits::layers))
        return std::unexpected(bad(where, "'layers' must be an object of at most 8 layers: "
                                          "{\"mouth\": {\"sprite\": \"<name>\", \"at_point\": "
                                          "\"mouth\"}}"));
    std::vector<anim::sprite_layer> out;
    for (const auto& [name, l] : layers.items()) {
        const std::string here = "'layers' " + name;
        if (!plain(name, limits::name))
            return std::unexpected(bad(where, here + ": a layer's name must be " + name_words));
        if (!l.is_object())
            return std::unexpected(bad(where, here + " must be an object"));
        if (const auto key = stray_key(l, {"sprite", "at_point", "tags"}); !key.empty())
            return std::unexpected(bad(
                where, here + ": '" + key + "' is not a key of a layer (sprite, at_point, tags)"));
        if (!l.contains("sprite") || !l.at("sprite").is_string() ||
            !plain(l.at("sprite").get<std::string>(), 64))
            return std::unexpected(bad(where, here + " 'sprite' must name a sprite of sprites/ "
                                                     "(its file's name without .json)"));
        if (!l.contains("at_point") || !l.at("at_point").is_string() ||
            !std::ranges::any_of(sprite.points, [&](const anim::sprite_point& p) {
                return p.name == l.at("at_point").get<std::string>();
            }))
            return std::unexpected(bad(where, here + " 'at_point' must name a point of 'points'"));
        anim::sprite_layer layer;
        layer.name = name;
        layer.sprite = l.at("sprite");
        layer.at_point = l.at("at_point");
        if (!load)
            return std::unexpected(
                bad(where, here + ": a layer's sprite may not have layers of its own"));
        auto sheet = load(layer.sprite);
        if (!sheet)
            return std::unexpected(bad(where, here + " 'sprite': " + sheet.error().message));
        if (!*sheet)
            return std::unexpected(bad(where, here + " 'sprite' cannot be read"));
        if (!(*sheet)->layers.empty())
            return std::unexpected(bad(where, here + " 'sprite' names " + layer.sprite +
                                                  ", which has layers of its own: a layer's "
                                                  "sprite may not"));
        layer.sheet = *sheet;
        if (l.contains("tags")) {
            const auto& tags = l.at("tags");
            if (!tags.is_object())
                return std::unexpected(bad(where, here + " 'tags' must be an object of this "
                                                         "sprite's tags and the layer's tag each "
                                                         "plays: {\"talk\": \"move\"}"));
            for (const auto& [own, theirs] : tags.items()) {
                if (sprite.tag_index(own) < 0)
                    return std::unexpected(bad(where, here + " 'tags' " + own +
                                                          ": there is no tag '" + own +
                                                          "' in this sprite"));
                if (!theirs.is_string() || layer.sheet->tag_index(theirs.get<std::string>()) < 0)
                    return std::unexpected(bad(where, here + " 'tags' " + own +
                                                          " must name a tag of the sprite " +
                                                          layer.sprite));
                layer.tags[own] = theirs.get<std::string>();
            }
        }
        out.push_back(std::move(layer));
    }
    return out;
}

/// The first frame of the tag `tag` of the sprite `in`, and how far down its sheet that frame ends;
/// {-1, 0} where the sprite does not say so plainly (then it is read whole).
std::pair<int, int> frame_of(const json& in, std::string_view tag) {
    const std::pair<int, int> all{-1, 0};
    const auto &tags = in.at("tags"), &frames = in.at("frames");
    if (!tags.is_object() || !frames.is_array())
        return all;
    const auto found = tags.find(tag);
    if (found == tags.end() || !found->is_object() || !found->contains("from") ||
        !whole(found->at("from"), 0, static_cast<int>(frames.size()) - 1))
        return all;
    const int from = found->at("from");
    const auto& f = frames[static_cast<std::size_t>(from)];
    if (!f.is_object() || !f.contains("cut") || !numbers(f.at("cut"), 4, 0, limits::side))
        return all;
    return {from, f.at("cut")[1].get<int>() + f.at("cut")[3].get<int>()};
}

/// The sprite, with the pictures of all its frames, or (`tag` not empty) of that tag's first alone.
core::result<anim::sprite_sheet> read_frames_of(std::string_view text, const std::string& where,
                                                std::string_view tag, const sheet_opener& open,
                                                const sprite_loader& layers) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(bad(where, "is not JSON" + core::json_fault_note(text)));
    if (!in.is_object())
        return std::unexpected(bad(where, "must be an object"));
    if (const auto key = stray_key(in, {"format", "sheet", "dye_mask", "frames", "tags", "events",
                                        "points", "layers", "hit"});
        !key.empty())
        return std::unexpected(bad(where, "'" + key +
                                              "' is not a key of a sprite (format, sheet, "
                                              "dye_mask, frames, tags, events, points, layers, "
                                              "hit)"));
    for (const char* key : {"format", "sheet", "frames", "tags"})
        if (!in.contains(key))
            return std::unexpected(bad(where, std::string("'") + key + "' is needed"));
    if (in.at("format") != 1)
        return std::unexpected(bad(where, "'format' must be 1"));
    if (!in.at("sheet").is_string() || !plain(in.at("sheet").get<std::string>(), 64))
        return std::unexpected(bad(where, "'sheet' must be the plain name of a picture beside the "
                                          "sprite (in sprites/), for example \"ila.png\""));
    anim::sprite_sheet out;
    if (in.contains("hit")) {
        if (in.at("hit") == "box")
            out.hit = anim::sprite_hit::box;
        else if (in.at("hit") == "pixels")
            out.hit = anim::sprite_hit::pixels;
        else
            return std::unexpected(bad(where, "'hit' must be \"box\" or \"pixels\""));
    }
    const auto picture = in.at("sheet").get<std::string>();
    const auto [only, rows] = tag.empty() ? std::pair{-1, 0} : frame_of(in, tag);
    auto opened = open(picture, rows);
    // (Only a sheet in full colour is unpacked later: the others are quickly had.)
    if (opened && opened->unpack && opened->about.format != content::pixel_format::rgba8) {
        if (auto made = opened->unpack())
            *opened = {std::move(*made), {}};
        else
            opened = std::unexpected(made.error());
    }
    if (!opened)
        return std::unexpected(bad(where, "'sheet': " + opened.error().message));
    auto* const sheet = &opened->about;
    const auto unpack = opened->unpack;
    // (A palette picture, whose entries they are even where it brings no colours of its own, or one
    // in full colour.)
    const bool full = sheet->format == content::pixel_format::rgba8;
    if ((!unpack && !sheet->valid()) || (!full && sheet->format != content::pixel_format::indexed8))
        return std::unexpected(bad(where, "'sheet' must be a palette picture (" +
                                              std::string(make_palette_words) +
                                              ") or one in full colour (a PNG of red, green, blue "
                                              "and alpha), and '" +
                                              picture + "' is " + not_palette_words(*sheet)));
    if (sheet->width > limits::side || sheet->height > limits::side)
        return std::unexpected(bad(where, "'sheet' " + picture + " is larger than 4096 by 4096"));
    out.palette = sheet->pal;
    out.pal_first = sheet->pal_first, out.pal_last = sheet->pal_last;

    std::optional<content::image> mask;
    std::optional<opened_sheet> late_mask;
    if (in.contains("dye_mask")) {
        const auto& named = in.at("dye_mask");
        if (!named.is_string() || !plain(named.get<std::string>(), 64))
            return std::unexpected(bad(where, "'dye_mask' must be the plain name of a palette "
                                              "picture beside the sprite (in sprites/), for "
                                              "example \"ila_dyes.png\""));
        if (!full)
            return std::unexpected(bad(where, "'dye_mask' goes with a sheet in full colour, and '" +
                                                  picture +
                                                  "' is a palette picture, which is dyed by its "
                                                  "own entries: leave 'dye_mask' out"));
        const auto name = named.get<std::string>();
        auto found = open(name, rows);
        if (!found)
            return std::unexpected(bad(where, "'dye_mask': " + found.error().message));
        auto* const read = &found->about;
        if (read->format != content::pixel_format::indexed8 || (!found->unpack && !read->valid()) ||
            !read->pal)
            return std::unexpected(bad(where, "'dye_mask' must be a palette picture (" +
                                                  std::string(make_palette_words) + "), and '" +
                                                  name + "' is " + not_palette_words(*read)));
        if (read->width != sheet->width || read->height != sheet->height)
            return std::unexpected(bad(
                where, "'dye_mask' must be of the sheet's size, as each of its pixels tells of "
                       "the sheet's pixel in the same place: '" +
                           name + "' is " + std::to_string(read->width) + " by " +
                           std::to_string(read->height) + ", and '" + picture + "' is " +
                           std::to_string(sheet->width) + " by " + std::to_string(sheet->height)));
        out.palette = read->pal;
        out.pal_first = read->pal_first, out.pal_last = read->pal_last;
        if (unpack) {
            if (!found->unpack)
                found->unpack = [all = *read] { return all; };
            late_mask = std::move(*found);
        } else {
            mask = std::move(*read);
        }
    }

    auto frames = read_frames(in.at("frames"), *sheet, where, picture, only);
    if (!frames)
        return std::unexpected(frames.error());
    if (unpack) {
        for (auto& frame : *frames)
            frame.picture.format = content::pixel_format::rgba8;
        out.late = std::make_shared<const anim::late_frames>(
            *frames, [frames = *frames, sheet = *opened, mask = std::move(late_mask), only = only,
                      told = where + ": the picture of its sheet " + picture] {
                return std::make_unique<frame_cutter>(frames, sheet, mask, only, told);
            });
    } else {
        cut_frames(*frames, *sheet, mask ? &*mask : nullptr, only);
    }
    out.frames = std::move(*frames);
    const int count = static_cast<int>(out.frames.size());
    auto tags = read_tags(in, count, where);
    if (!tags)
        return std::unexpected(tags.error());
    out.tags = std::move(*tags);
    if (in.contains("points")) {
        auto points = read_points(in.at("points"), count, where);
        if (!points)
            return std::unexpected(points.error());
        out.points = std::move(*points);
    }
    if (in.contains("layers")) {
        auto read = read_layers(in.at("layers"), out, where, layers);
        if (!read)
            return std::unexpected(read.error());
        out.layers = std::move(*read);
    }
    return out;
}

} // namespace

core::result<anim::sprite_sheet> read_sprite(std::string_view text, const std::string& where,
                                             const sheet_loader& load,
                                             const sprite_loader& layers) {
    return read_frames_of(
        text, where, {},
        [&load](const std::string& file, int) -> core::result<opened_sheet> {
            auto image = load(file);
            if (!image)
                return std::unexpected(image.error());
            return opened_sheet{std::move(*image), {}};
        },
        layers);
}

core::result<anim::sprite_sheet>
read_sprite_standing(std::string_view text, const std::string& where, std::string_view tag,
                     const sheet_top_loader& load, const sprite_loader& layers) {
    return read_frames_of(
        text, where, tag,
        [&load](const std::string& file, int rows) -> core::result<opened_sheet> {
            auto image = load(file, rows);
            if (!image)
                return std::unexpected(image.error());
            return opened_sheet{std::move(*image), {}};
        },
        layers);
}

core::result<anim::sprite_sheet> read_sprite_late(std::string_view text, const std::string& where,
                                                  std::string_view tag, const sheet_opener& open,
                                                  const sprite_loader& layers) {
    return read_frames_of(text, where, tag, open, layers);
}

core::result<anim::sprite_speaker>
read_sprite_speaker(std::string_view text, const std::string& where, const sprite_loader& load) {
    const auto in = json::parse(text, nullptr, false);
    if (in.is_discarded())
        return std::unexpected(bad(where, "is not JSON" + core::json_fault_note(text)));
    if (!in.is_object())
        return std::unexpected(bad(where, "must be an object"));
    anim::sprite_speaker out;
    for (const auto& [key, value] : in.items()) {
        const auto must = [&](const std::string& what) {
            return std::unexpected(bad(where, "'" + key + "' must be " + what));
        };
        if (key == "kind") {
            if (value != "sprite")
                return must("\"sprite\"");
        } else if (key == "speaker" || key == "terrain") {
            if (!value.is_string())
                return must("a text");
        } else if (key == "species") {
            if (!whole(value, 0, 1000))
                return must("a whole number from 0 to 1000");
        } else if (key == "space") {
            if (!numbers(value, 2, 1, 16384))
                return must("two whole numbers from 1 to 16384");
            out.space_w = value[0], out.space_h = value[1];
        } else if (key == "sprite") {
            if (!value.is_string() || !plain(value.get<std::string>(), 64))
                return must("the name of a sprite of sprites/ (its file's name without .json)");
            out.sprite = value;
        } else if (key == "at") {
            if (!numbers(value, 2, -4096, 4096))
                return must("two whole numbers from -4096 to 4096");
            out.at_x = value[0], out.at_y = value[1];
        } else if (key == "idle" || key == "talk") {
            if (!name_like(value))
                return must("the name of a tag of the sprite");
            (key == "idle" ? out.idle : out.talk) = value;
        } else if (key == "talk_ticks") {
            if (!value.is_object())
                return must("an object: {\"least\": 70, \"per_letter\": 4, \"most\": 1400}");
            for (const auto& [part, n] : value.items()) {
                if (part != "least" && part != "per_letter" && part != "most")
                    return must("an object of 'least', 'per_letter' and 'most' ('" + part +
                                "' is not one)");
                if (!whole(n, 0, 70000))
                    return must("an object whose 'least', 'per_letter' and 'most' are whole "
                                "numbers of ticks from 0 to 70000");
                (part == "least"        ? out.least
                 : part == "per_letter" ? out.per_letter
                                        : out.most) = n;
            }
            if (out.most < out.least)
                return must(value.contains("most")
                                ? "an object whose 'most' is not below its 'least'"
                                : "an object whose 'least' is not above 'most', which is 1400 "
                                  "where it is not given");
        } else {
            return std::unexpected(bad(where, "'" + key +
                                                  "' is not a key of a sprite speaker (kind, "
                                                  "sprite, at, idle, talk, talk_ticks, speaker, "
                                                  "species, terrain, space)"));
        }
    }
    for (const char* key : {"kind", "sprite", "at"})
        if (!in.contains(key))
            return std::unexpected(bad(where, std::string("'") + key + "' is needed"));
    auto sheet = load(out.sprite);
    if (!sheet)
        return std::unexpected(bad(where, "'sprite': " + sheet.error().message));
    if (!*sheet)
        return std::unexpected(bad(where, "'sprite' cannot be read"));
    for (const auto* tag : {&out.idle, &out.talk})
        if ((*sheet)->tag_index(*tag) < 0)
            return std::unexpected(
                bad(where, std::string("'") + (tag == &out.idle ? "idle" : "talk") +
                               "': the sprite " + out.sprite + " has no tag '" + *tag + "'"));
    out.sheet = *sheet;
    return out;
}

bool is_sprite_scene(std::string_view text) {
    const auto in = json::parse(text, nullptr, false);
    return in.is_object() && in.contains("kind") && in.at("kind") == "sprite";
}

} // namespace starspeed::games::supply
