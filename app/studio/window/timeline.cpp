#include "studio/window/timeline.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string_view>

namespace starspeed::studio {

namespace {

std::optional<std::int64_t> number(std::string_view text) {
    std::int64_t out = 0;
    const auto done = std::from_chars(text.data(), text.data() + text.size(), out);
    if (done.ec != std::errc() || done.ptr == text.data())
        return std::nullopt;
    return out;
}

std::string_view word(std::string_view& rest) {
    const auto space = rest.find(' ');
    const auto out = rest.substr(0, space);
    rest = space == std::string_view::npos ? std::string_view() : rest.substr(space + 1);
    return out;
}

/// The ticks a call says it takes, as "... in 70 ticks" or "... over 70 ticks".
std::optional<std::int64_t> duration(std::string_view call) {
    for (const std::string_view before : {" in ", " over ", " for "}) {
        const auto at = call.rfind(before);
        if (at == std::string_view::npos)
            continue;
        std::string_view rest = call.substr(at + before.size());
        const auto ticks = number(word(rest));
        if (ticks && rest.starts_with("ticks"))
            return ticks;
    }
    return std::nullopt;
}

timeline_track& track(scene_timeline& out, track_kind kind, std::string_view name) {
    for (auto& one : out.tracks)
        if (one.kind == kind && one.name == name)
            return one;
    out.tracks.push_back({kind, std::string(name), {}});
    return out.tracks.back();
}

} // namespace

scene_timeline read_timeline(const std::vector<std::string>& lines) {
    scene_timeline out;
    // (Camera shots and words last until something else is called: ended below.)
    std::vector<std::pair<std::string, std::size_t>> open_words;
    for (const auto& line : lines) {
        std::string_view rest = line;
        const auto name = rest.find(": ");
        if (!rest.starts_with("scene3d ") || name == std::string_view::npos)
            continue;
        rest.remove_prefix(name + 2);
        for (const std::string_view ending : {"ended at tick ", "still playing after "}) {
            if (rest.starts_with(ending)) {
                const auto at = number(rest.substr(ending.size()));
                if (at) {
                    out.length = std::max(out.length, *at);
                    out.ends = ending.starts_with("ended");
                }
            }
        }
        if (!rest.starts_with("tick "))
            continue;
        const auto colon = rest.find(": ");
        const auto tick = number(rest.substr(5));
        if (colon == std::string_view::npos || !tick)
            continue;
        const std::string_view call = rest.substr(colon + 2);
        std::string_view args = call;
        const std::string_view verb = word(args);
        out.length = std::max(out.length, *tick);
        timeline_item item{*tick, *tick + duration(call).value_or(0), std::string(call),
                           std::string(call)};
        if (verb == "view") {
            item.label = std::string(args);
            track(out, track_kind::camera, "Camera").items.push_back(std::move(item));
        } else if (verb.starts_with("body:")) {
            const std::string_view id = word(args);
            item.label = std::string(verb.substr(5));
            track(out, track_kind::body, id).items.push_back(std::move(item));
        } else if (verb == "spawn") {
            item.label = "spawn";
            track(out, track_kind::body, word(args)).items.push_back(std::move(item));
        } else if (verb == "sound" || verb == "stop_sound" || verb == "music") {
            item.label = verb == "sound" ? std::string(word(args)) : std::string(call);
            track(out, track_kind::sound, "Sound").items.push_back(std::move(item));
        } else if (verb == "fade") {
            item.label = "fade " + std::string(word(args));
            track(out, track_kind::screen, "Screen").items.push_back(std::move(item));
        } else if (verb == "say" || verb == "choice") {
            const std::string box(word(args));
            item.label = std::string(args.empty() ? call : args);
            auto& words = track(out, track_kind::words, "Words");
            open_words.emplace_back(box, words.items.size());
            words.items.push_back(std::move(item));
        } else if (verb == "unsay") {
            const std::string box(word(args));
            for (auto& [held, index] : open_words) {
                if (held != box)
                    continue;
                auto& words = track(out, track_kind::words, "Words");
                words.items[index].end = *tick;
                held.clear();
            }
        } else if (verb == "flash" || verb == "blast" || verb == "shake" || verb == "drive" ||
                   verb == "beam" || verb == "hit" || verb == "shoot") {
            item.label = std::string(verb);
            track(out, track_kind::effect, "Effects").items.push_back(std::move(item));
        }
    }
    for (auto& one : out.tracks) {
        if (one.kind == track_kind::camera)
            for (std::size_t i = 0; i < one.items.size(); ++i)
                one.items[i].end = i + 1 < one.items.size() ? one.items[i + 1].tick : out.length;
        if (one.kind == track_kind::words) {
            for (const auto& [box, index] : open_words)
                if (!box.empty())
                    one.items[index].end = out.length;
        }
    }
    // (The same order for every scene: the camera first, then the bodies, then the rest.)
    std::ranges::stable_sort(out.tracks, {}, [](const timeline_track& t) { return t.kind; });
    return out;
}

} // namespace starspeed::studio
