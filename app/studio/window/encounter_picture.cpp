#include "studio/window/encounter_picture.h"

#include "core/words.h"
#include "studio/core/strings.h"
#include "studio/window/layout_draw.h"
#include "studio/window/resource_picture.h"
#include "studio/window/theme.h"

#include <SDL3/SDL.h>
#include <cmath>
#include <imgui.h>
#include <imgui_impl_sdlrenderer3.h>
#include <iterator>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

unsigned species_colour(const json& options, const std::string& name) {
    constexpr ImU32 inks[] = {colour::craft, colour::effect, colour::sound, colour::words,
                              colour::camera};
    std::size_t at = 0;
    for (const auto& one : options.value("species", json::array())) {
        if (one["kinds"].empty())
            continue;
        if (one["species"] == name)
            return inks[at % std::size(inks)];
        ++at;
    }
    return colour::bad;
}

long long ship_size(const json& options, const json& ship) {
    for (const auto& one : options.value("species", json::array()))
        if (one["species"] == ship.value("species", std::string()))
            for (const auto& kind : one["kinds"])
                if (kind["kind"] == ship.value("kind", std::string()))
                    return kind["size"].get<long long>();
    return 0;
}

bool ship_wrong(const json& shown, int who) {
    const std::string place = core::tr("place_encounter_json.ships_entry", {std::to_string(who)});
    for (const auto& one : shown.value("problems", json::array()))
        if (one["place"] == place && !one["warning"].get<bool>())
            return true;
    return false;
}

std::vector<layout_item> encounter_items(const json& shown, const json& options) {
    const json& doc = shown["encounter"];
    const json none = json::object();
    const std::size_t ships = doc.contains("ships") ? doc["ships"].size() : 0;
    std::vector<layout_item> out;
    for (std::size_t i = 0; i <= ships; ++i) {
        const json& stand = i > 0                    ? doc["ships"][i - 1]
                            : doc.contains("player") ? doc["player"]
                                                     : none;
        layout_item one;
        if (stand.contains("place"))
            for (std::size_t k = 0; k < 3; ++k)
                one.place[k] = stand["place"][k].get<int>();
        one.heading = stand.value("heading", 0) & (drawn::turn - 1);
        one.pitch = stand.value("pitch", 0) & (drawn::turn - 1);
        if (i == 0) {
            one.label = tr("encounter.your_ship");
            one.ink = colour::ship;
            one.size = static_cast<int>(options.value("player_size", 300LL));
        } else {
            one.species = stand.value("species", std::string());
            one.kind = stand.value("kind", std::string());
            one.label = std::to_string(i) + "  " + one.species + " " + one.kind;
            one.ink = species_colour(options, one.species);
            one.size = static_cast<int>(ship_size(options, stand));
        }
        one.wrong = ship_wrong(shown, static_cast<int>(i));
        out.push_back(std::move(one));
    }
    return out;
}

std::string encounter_system(const json& doc) {
    const json where = doc.value("at", json());
    return where.is_string() ? where.get<std::string>()
           : where.is_array() && !where.empty() && where[0].is_string()
               ? where[0].get<std::string>()
               : std::string();
}

games::supply::body_places moved_bodies(const json& list) {
    games::supply::body_places out;
    if (list.is_object())
        for (const auto& one : list["bodies"])
            if (one["from"] != "scenery")
                out[one["id"].get<std::string>()] = {one["place"][0].get<int>(),
                                                     one["place"][1].get<int>(),
                                                     one["place"][2].get<int>()};
    return out;
}

namespace {

/// The sun and worlds as an answer of `body.list` has them.
class listed final : public layout_bodies {
public:
    explicit listed(json list) : list_(std::move(list)) {}
    std::vector<layout_body> get(const std::vector<layout_body>& game) const override {
        if (!list_.is_object())
            return game;
        std::vector<layout_body> out;
        for (const auto& one : list_["bodies"])
            out.push_back({one["id"].get<std::string>(),
                           {one["place"][0].get<double>(), one["place"][1].get<double>(),
                            one["place"][2].get<double>()},
                           one["radius"].get<double>()});
        return out;
    }

private:
    json list_;
};

double rounded(double v, double to) {
    return std::round(v * to) / to;
}

/// Where each ship and body is in the composed view.
json told(const layout_view& view, const std::vector<layout_item>& items) {
    const auto& s = view.sight();
    const auto where = [&](json one, const layout::vec3& at, double radius) {
        const auto seen = layout::see(s, at, radius);
        one["in_picture"] = seen.in;
        one["behind"] = seen.behind || std::abs(seen.round) > 90;
        if (!seen.behind) {
            one["at"] = {rounded(seen.x / s.width, 1000), rounded(seen.y / s.height, 1000)};
            one["width"] = rounded(2 * seen.radius / s.width, 1000);
        }
        one["distance"] = std::llround(seen.distance);
        one["degrees_right"] = rounded(seen.round, 10);
        one["degrees_up"] = rounded(seen.above, 10);
        return one;
    };
    json ships = json::array(), bodies = json::array();
    int in = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i == 0 && view.looking() == layout_view::from::cockpit)
            continue; // (it is looked out of)
        json one{{"ship", i}};
        if (i > 0)
            one.update({{"species", items[i].species}, {"kind", items[i].kind}});
        ships.push_back(
            where(std::move(one), drawn::at_of(items[i]), items[i].size * drawn::drawn_size));
        in += i > 0 && ships.back()["in_picture"] == true ? 1 : 0;
    }
    for (const auto& one : view.worlds())
        bodies.push_back(where({{"id", one.id}}, drawn::at_of(one), one.radius));
    const auto units = [](const layout::vec3& v) {
        return json{std::llround(v.x), std::llround(v.y), std::llround(v.z)};
    };
    return {{"eye", units(s.eye)},
            {"looks",
             {rounded(s.forward.x, 1000), rounded(s.forward.y, 1000), rounded(s.forward.z, 1000)}},
            {"window",
             {{"left", rounded(s.left / s.width, 1000)},
              {"top", rounded(s.top / s.height, 1000)},
              {"width", rounded(s.wide / s.width, 1000)},
              {"height", rounded(s.high / s.height, 1000)}}},
            {"ships_in_picture", in},
            {"ships", ships},
            {"bodies", bodies}};
}

/// A window's worth of ImGui drawn in memory, beside any the program has.
class drawing_board {
public:
    drawing_board(int width, int height)
        : before_(ImGui::GetCurrentContext()),
          surface_(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32)),
          renderer_(surface_ ? SDL_CreateSoftwareRenderer(surface_) : nullptr),
          own_(ImGui::CreateContext()) {
        ImGui::SetCurrentContext(own_);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        io.DeltaTime = 1.0f / 60;
        const char* const base = SDL_GetBasePath();
        set_theme(std::filesystem::path(reinterpret_cast<const char8_t*>(base ? base : "")) /
                      "studio-data" / "fonts",
                  100);
        if (renderer_)
            ImGui_ImplSDLRenderer3_Init(renderer_);
    }
    ~drawing_board() {
        if (renderer_)
            ImGui_ImplSDLRenderer3_Shutdown();
        ImGui::DestroyContext(own_);
        ImGui::SetCurrentContext(before_);
        SDL_DestroyRenderer(renderer_);
        SDL_DestroySurface(surface_);
    }
    drawing_board(const drawing_board&) = delete;
    drawing_board& operator=(const drawing_board&) = delete;

    SDL_Renderer* renderer() const { return renderer_; }
    template <typename draw> void frame(draw what) {
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##board", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleVar();
        what();
        ImGui::End();
        ImGui::Render();
        SDL_RenderClear(renderer_);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
        SDL_RenderPresent(renderer_);
    }
    content::image picture() const {
        content::image out;
        out.width = surface_->w;
        out.height = surface_->h;
        out.format = content::pixel_format::rgba8;
        for (int y = 0; y < surface_->h; ++y) {
            const auto* const row = static_cast<const std::uint8_t*>(surface_->pixels) +
                                    static_cast<std::ptrdiff_t>(y) * surface_->pitch;
            out.pixels.insert(out.pixels.end(), row, row + surface_->w * 4);
        }
        return out;
    }

private:
    ImGuiContext* before_;
    SDL_Surface* surface_;
    SDL_Renderer* renderer_;
    ImGuiContext* own_;
};

} // namespace

core::result<json> look_at_encounter(const project& pack, const encounter_look& look,
                                     const std::filesystem::path& out) {
    const auto items = encounter_items(look.shown, look.options);
    const auto system = encounter_system(look.shown["encounter"]);
    const auto box = box_called(look.view);
    std::optional<drawing_board> board;
    if (box) {
        board.emplace(960, 600);
        if (!board->renderer())
            return core::fail(core::errc::unsupported, tr("error.window", {SDL_GetError()}));
    }
    layout_view view(pack, board ? board->renderer() : nullptr, nullptr);
    view.set_bodies(std::make_unique<listed>(look.bodies));
    view.place_bodies(moved_bodies(look.bodies));
    if (const auto from = look_called(look.from))
        view.look(*from);
    if (look.eye) {
        const auto aim =
            look.aim.value_or(std::array<double, 3>{static_cast<double>(items.front().place[0]),
                                                    static_cast<double>(items.front().place[1]),
                                                    static_cast<double>(items.front().place[2])});
        view.look_freely({(*look.eye)[0], (*look.eye)[1], (*look.eye)[2]},
                         {aim[0], aim[1], aim[2]});
    }
    int chosen = look.chosen;
    const auto begin = [&] { view.begin(items, system, true, chosen); };
    begin();
    if (!view.scene())
        return core::fail(core::errc::invalid, view.trouble());
    if (out.empty())
        return told(view, items);
    const auto name = out.u8string();
    const json done{{"picture", std::string(name.begin(), name.end())}};
    if (!box) {
        const auto* const picture = view.composed_picture();
        if (!picture)
            return core::fail(core::errc::invalid, view.scene()->trouble());
        if (const auto ok = write_picture(*picture, out); !ok)
            return std::unexpected(ok.error());
        return done;
    }
    view.show(layout_view::top_box, *box);
    // (Twice: the views find their size in the first.)
    for (int i = 0; i < 2; ++i)
        board->frame([&] {
            begin();
            view.draw_box(layout_view::top_box, ImGui::GetContentRegionAvail());
            view.end();
        });
    if (const auto ok = write_picture(board->picture(), out); !ok)
        return std::unexpected(ok.error());
    return done;
}

} // namespace starspeed::studio
