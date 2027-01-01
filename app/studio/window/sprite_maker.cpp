// The Inspector's form that draws a sprite from a model's clips (`sprite.make`), with the sprite
// played as it is to be: what of `resource_panel` has to do with it.
#include "games/wide/present/model_sprite.h"
#include "studio/core/sprite_make.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <imgui_stdlib.h>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// `name` as a tag may be, in small letters: `Walk Cycle` is `walk_cycle`.
std::string as_tag(const std::string& name) {
    std::string out;
    for (const char c : name)
        out += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a')
               : (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ? c
                                                                                          : '_';
    if (out.empty() || out.front() == '.')
        out.insert(0, "_");
    return out.substr(0, 28); // (and a way after it)
}

/// A line of text with its label, and what it stands for while it is empty.
void line(const char* key, std::string& text, const std::string& empty = {}) {
    label(tr(key));
    ImGui::InputTextWithHint((std::string("##") + key).c_str(), empty.c_str(), &text);
}

/// The frame's picture as large as its cut: the sprite keeps only the part that is painted.
content::image whole_frame(const games::animation::sprite_frame& frame) {
    content::image out;
    out.width = frame.w, out.height = frame.h;
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(static_cast<std::size_t>(frame.w) * static_cast<std::size_t>(frame.h) * 4, 0);
    const auto& part = frame.picture;
    if (part.format != content::pixel_format::rgba8)
        return out;
    for (int y = 0; y < part.height && frame.part_y + y < frame.h; ++y)
        std::copy_n(part.pixels.begin() + static_cast<std::ptrdiff_t>(y) * part.width * 4,
                    static_cast<std::ptrdiff_t>(std::min(part.width, frame.w - frame.part_x)) * 4,
                    out.pixels.begin() +
                        (static_cast<std::ptrdiff_t>(frame.part_y + y) * frame.w + frame.part_x) *
                            4);
    return out;
}

} // namespace

/// What the form asks for, as `sprite.make` takes it. `only_shown`: the clip and the way that are
/// played in the form, and no others.
json resource_panel::sprite_asked(bool only_shown) const {
    const auto& form = sprite_form_;
    json args{{"clips", json::array()}};
    for (std::size_t i = 0; i < form.clips.size(); ++i) {
        const auto& one = form.clips[i];
        if (only_shown ? i != form.shown : !one.drawn)
            continue;
        json clip = json::object();
        if (!one.clip.empty())
            clip["clip"] = one.clip;
        clip["tag"] = one.tag;
        if (one.once)
            clip["once"] = true;
        args["clips"].push_back(clip);
    }
    json ways = json::array();
    if (form.ways == 4)
        ways = {"s", "e", "n", "w"};
    else if (form.ways == 8)
        ways = {"s", "se", "e", "ne", "n", "nw", "w", "sw"};
    if (form.ways == 1)
        args["turn"] = form.values["turn"];
    else if (only_shown)
        args["ways"] = json::array({ways[std::min(form.way, ways.size() - 1)]});
    else
        args["ways"] = ways;
    for (const auto& [key, value] : form.values.items())
        if (key != "turn")
            args[key] = value;
    args["feet"] = form.feet;
    if (!form.marks)
        args["marks"] = false;
    return args;
}

/// The sprite as it would be, one clip and one way of it, played.
void resource_panel::sprite_as_asked(const resource& one, double passed) {
    auto& form = sprite_form_;
    const json asked = sprite_asked(true);
    if (form.drawn_from != asked) {
        form.drawn_from = asked;
        form.trouble.clear();
        form.sheet = {};
        // (What the standard library throws is an error like another.)
        try {
            auto drawn = sprite_drawn(on_.pack, one.name, asked);
            if (drawn)
                form.sheet = std::move(drawn->sheet);
            else
                form.trouble = drawn.error().message;
        } catch (const std::exception& thrown) {
            form.trouble = tr("assets.error.failed", {thrown.what()});
        }
    }
    if (!form.trouble.empty())
        return dim(form.trouble);
    const auto& frames = form.sheet.frames;
    if (frames.empty())
        return;
    double whole = 0;
    for (const auto& frame : frames)
        whole += frame.ticks;
    form.ticks = std::fmod(form.ticks + passed * 70, whole);
    std::size_t at = 0;
    for (double left = form.ticks; at + 1 < frames.size() && left >= frames[at].ticks; ++at)
        left -= frames[at].ticks;
    const auto& cut = frames[at];
    // (As many whole pixels to one of the sprite's as there is room for, so that they are seen.)
    const float room = std::min(ImGui::GetContentRegionAvail().x, px(320));
    const float most =
        std::min(room / static_cast<float>(cut.w), px(240) / static_cast<float>(cut.h));
    const float scale = most >= 1 ? std::floor(most) : most;
    upload(form.picture, whole_frame(cut));
    if (form.picture.held)
        ImGui::Image(reinterpret_cast<ImTextureID>(form.picture.held),
                     ImVec2(static_cast<float>(cut.w) * scale, static_cast<float>(cut.h) * scale));
    dim(tr("sprite_maker.frame", {std::to_string(at + 1), std::to_string(frames.size()),
                                  std::to_string(cut.w), std::to_string(cut.h)}));
    std::string fired;
    for (const auto& tag : form.sheet.tags)
        for (const auto& event : tag.events)
            if (event.frame == static_cast<int>(at))
                fired = event.name;
    // (A line that is always there where one may come, so that what is below it does not jump.)
    if (std::ranges::any_of(form.sheet.tags, [](const auto& tag) { return !tag.events.empty(); }))
        dim(fired.empty() ? std::string(" ") : tr("sprite_maker.event", {fired}));
}

void resource_panel::sprite_maker(const resource& one, double passed) {
    auto& form = sprite_form_;
    if (form.of != one.id()) {
        const auto picture = form.picture;
        form = {};
        form.picture = picture;
        form.of = one.id();
        form.values = {
            {"turn", 0},          {"down", 0},      {"height", 96},         {"fps", 12},
            {"light_round", -45}, {"light_up", 35}, {"light_strength", 65}, {"ambient", 35}};
        for (const auto& clip : moves_.value("clips", json::array())) {
            const auto name = clip.value("clip", std::string());
            form.clips.push_back(
                {name, as_tag(name), form.clips.empty(), false, clip.contains("marks")});
        }
        form.clips.push_back({{}, "still", form.clips.empty(), false, false});
    }
    if (!ImGui::CollapsingHeader(tr("sprite_maker.title").c_str()))
        return;
    ImGui::PushID("sprite_maker");
    dim(tr("sprite_maker.what"));
    sprite_as_asked(one, passed);

    heading(tr("sprite_maker.clips"));
    for (std::size_t i = 0; i < form.clips.size(); ++i) {
        auto& clip = form.clips[i];
        ImGui::PushID(static_cast<int>(i));
        const auto words = clip.clip.empty() ? tr("sprite_maker.still") : clip.clip;
        if (ImGui::Checkbox(words.c_str(), &clip.drawn) && clip.drawn)
            form.shown = i, form.ticks = 0;
        if (clip.drawn) {
            line("sprite_maker.tag", clip.tag);
            if (!clip.clip.empty())
                ImGui::Checkbox(tr("sprite_maker.once").c_str(), &clip.once);
            if (form.shown != i) {
                if (!clip.clip.empty())
                    ImGui::SameLine();
                if (ImGui::SmallButton(tr("sprite_maker.show").c_str()))
                    form.shown = i, form.ticks = 0;
            }
        }
        ImGui::PopID();
    }
    if (!form.clips[form.shown].drawn)
        if (const auto other =
                std::ranges::find_if(form.clips, [](const auto& c) { return c.drawn; });
            other != form.clips.end())
            form.shown = static_cast<std::size_t>(other - form.clips.begin());
    if (std::ranges::any_of(form.clips, [](const auto& c) { return c.drawn && c.marked; }))
        ImGui::Checkbox(tr("sprite_maker.marks").c_str(), &form.marks);

    heading(tr("sprite_maker.view"));
    json ways = form.ways;
    if (choice(tr("sprite_maker.ways"), ways,
               {{1, tr("sprite_maker.one_way")},
                {4, tr("sprite_maker.four_ways")},
                {8, tr("sprite_maker.eight_ways")}})) {
        form.ways = ways.get<int>();
        form.way = 0;
    }
    const auto number = [&](const char* name, const char* key, int low, int high) {
        slider(tr(key).c_str(), form.values[name], low, high);
    };
    if (form.ways == 1) {
        number("turn", "sprite_maker.turn", -180, 180);
    } else {
        json way = form.way;
        std::vector<std::pair<json, std::string>> all;
        const std::vector<const char*> names =
            form.ways == 4 ? std::vector<const char*>{"s", "e", "n", "w"}
                           : std::vector<const char*>{"s", "se", "e", "ne", "n", "nw", "w", "sw"};
        for (std::size_t i = 0; i < names.size(); ++i)
            all.emplace_back(i, names[i]);
        if (choice(tr("sprite_maker.way_shown"), way, all))
            form.way = way.get<std::size_t>();
    }
    number("down", "sprite_maker.down", -90, 90);
    number("height", "sprite_maker.height", 8, 512);
    number("fps", "sprite_maker.fps", 1, 70);
    ImGui::Checkbox(tr("sprite_maker.feet").c_str(), &form.feet);

    heading(tr("sprite_maker.light"));
    number("light_round", "sprite_maker.light_round", -180, 180);
    number("light_up", "sprite_maker.light_up", -90, 90);
    number("light_strength", "sprite_maker.light_strength", 0, 200);
    number("ambient", "sprite_maker.ambient", 0, 200);

    heading(tr("sprite_maker.file"));
    line("sprite_maker.name", form.name, tr("sprite_maker.name_if_empty"));
    line("sprite_maker.licence", form.licence, tr("sprite_maker.licence_if_empty"));
    line("sprite_maker.source", form.source);
    ImGui::Checkbox(tr("sprite_maker.replace").c_str(), &form.replace);
    if (ImGui::Button(tr("sprite_maker.make").c_str())) {
        json args = sprite_asked(false);
        args["name"] = one.id();
        for (const auto& [key, text] :
             {std::pair{"sprite", &form.name}, std::pair{"licence", &form.licence},
              std::pair{"source", &form.source}})
            if (!text->empty())
                args[key] = *text;
        if (form.replace)
            args["replace"] = true;
        form.says.clear();
        if (const auto made = app_.run("sprite.make", args)) {
            for (const auto& words : made->value("says", json::array()))
                form.says.push_back(words.get<std::string>());
            form.made = "sprite:" + made->value("sprite", std::string());
            app_.particles_changed();
        }
    }
    for (const auto& words : form.says)
        dim(words);
    if (!form.made.empty() && find(form.made) && ImGui::Button(tr("sprite_maker.see").c_str()))
        ask_for(form.made);
    ImGui::PopID();
}

} // namespace starspeed::studio
