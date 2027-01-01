#include "studio/window/talk_stage.h"

#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/front_end.h"
#include "games/common/screens/screens.h"
#include "games/common/world/components.h"
#include "studio/core/strings.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>

namespace starspeed::studio {

namespace {

/// The ticks a talk is given to come up, and to take a key.
constexpr std::int64_t settle = 40, after_key = 4;

} // namespace

core::result<talk_shown> show_talk(stage& on, const project& pack,
                                   const talk::picture_request& what) {
    const auto talk = talk::load(pack, what.at.name);
    if (!talk)
        return std::unexpected(talk.error());
    // (The state the talk would open at, or the one asked for, as the game's walker finds it.)
    const auto played = talk::play(*talk, {what.state, what.values, {}});
    if (!played)
        return std::unexpected(played.error());
    const auto& first = played->at("steps").at(0);
    if (!first.contains("state"))
        return core::fail(core::errc::invalid, tr("talk.error.ends_at_once", {what.at.name}));
    const std::string state = first.at("state").get<std::string>();

    const auto entry = talk->at;
    const auto values = what.values;
    if (auto ok = on.show([entry, values, state](games::common::campaign& engine)
                              -> core::result<std::unique_ptr<games::ui::screen>> {
            static_cast<void>(engine.start_new_game(entry.cluster));
            for (const auto player :
                 engine.world().view<games::player_tag, games::variables>()) {
                auto& held = engine.world().get<games::variables>(player);
                for (const auto& [name, value] : values.items())
                    if (value.is_number_integer())
                        held.values[name] = value.get<std::int64_t>();
                    else if (value.is_string())
                        held.texts[name] = value.get<std::string>();
            }
            games::hooks::screen_args args;
            if (entry.of.empty())
                args.numbers["species"] = entry.species;
            else
                args.texts["name"] = entry.of;
            args.texts["state"] = state;
            auto made = engine.make_named("talk", args);
            if (!made)
                return core::fail(core::errc::invalid, tr("talk.error.not_shown", {entry.name}));
            // (A state that goes on by itself is drawn, and stays.)
            if (auto* const talk = dynamic_cast<games::screens::conversation_screen*>(made.get()))
                talk->hold_still();
            return made;
        });
        !ok)
        return std::unexpected(ok.error());

    std::int64_t tick = settle;
    if (auto ok = on.seek(tick); !ok)
        return std::unexpected(ok.error());
    talk_shown out;
    auto* const screen = dynamic_cast<games::screens::conversation_screen*>(on.screen());
    if (!screen)
        return core::fail(core::errc::invalid, tr("talk.error.not_shown", {what.at.name}));
    out.captions = screen->caption_pages();
    const int wanted =
        what.caption < 0 ? out.captions - 1 : std::min(what.caption, out.captions - 1);
    for (int i = 0; i < wanted; ++i) {
        on.tap("key:return");
        tick += after_key;
        if (auto ok = on.seek(tick); !ok)
            return std::unexpected(ok.error());
    }
    out.caption = screen->caption_page();
    return out;
}

core::result<std::string> try_talk(stage& on, const std::string& name, const std::string& given) {
    // (The stage keeps what makes its screen: nothing here is referred to.)
    const auto state = std::make_shared<std::string>();
    const auto shown = on.show([name, given, state](games::common::campaign& engine)
                                   -> core::result<std::unique_ptr<games::ui::screen>> {
        std::string why;
        auto made = engine.try_talk(name, given, why);
        if (!made)
            return core::fail(core::errc::invalid, why);
        if (const auto* const talk =
                dynamic_cast<const games::screens::conversation_screen*>(made.get()))
            if (const auto* const at = talk->runner().current())
                *state = at->id;
        return made;
    });
    if (!shown)
        return std::unexpected(shown.error());
    return *state;
}

core::result<void> draw_talk(const project& pack, const talk::picture_request& what,
                             const std::filesystem::path& out) {
    auto made = stage::open(pack, nullptr);
    if (!made)
        return std::unexpected(made.error());
    if (const auto shown = show_talk(**made, pack, what); !shown)
        return std::unexpected(shown.error());
    const auto* const picture = (*made)->picture();
    if (!picture)
        return core::fail(core::errc::invalid, tr("talk.error.not_shown", {what.at.name}));
    const auto png = formats::encode_png(*picture);
    if (!png)
        return std::unexpected(png.error());
    std::ofstream file(out, std::ios::binary);
    file.write(reinterpret_cast<const char*>(png->data()),
               static_cast<std::streamsize>(png->size()));
    if (!file) {
        const auto name = out.u8string();
        return core::fail(core::errc::io,
                          tr("error.shot", {std::string(name.begin(), name.end())}));
    }
    return {};
}

} // namespace starspeed::studio
