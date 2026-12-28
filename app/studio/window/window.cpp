#include "studio/window/window.h"

#include "engine/platform/gpu.h"
#include "formats/modern/png.h"
#include "studio/core/project.h"
#include "studio/window/app.h"
#include "studio/window/encounter_view.h"
#include "studio/window/layout_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/strings.h"

#include <SDL3/SDL.h>
#include <cstdio>
#include <fstream>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <string>
#include <system_error>

namespace starspeed::studio {

namespace {

/// The frames drawn before a picture of the window is taken: the panels settle in the first.
constexpr int frames_before_shot = 6;

bool write_shot(SDL_Renderer* renderer, const std::filesystem::path& file) {
    SDL_Surface* const read = SDL_RenderReadPixels(renderer, nullptr);
    if (!read)
        return false;
    SDL_Surface* const rgba = SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(read);
    if (!rgba)
        return false;
    content::image picture;
    picture.width = rgba->w;
    picture.height = rgba->h;
    picture.format = content::pixel_format::rgba8;
    for (int y = 0; y < rgba->h; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(rgba->pixels) +
                          static_cast<std::ptrdiff_t>(y) * rgba->pitch;
        picture.pixels.insert(picture.pixels.end(), row, row + rgba->w * 4);
    }
    SDL_DestroySurface(rgba);
    const auto png = formats::encode_png(picture);
    if (!png)
        return false;
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(png->data()),
              static_cast<std::streamsize>(png->size()));
    return static_cast<bool>(out);
}

} // namespace

int run_window(studio_session& on, const window_options& options) {
    const bool shot = !options.shot.empty();
    // (The window's picture is written where a rendered one may be, and said before it opens.)
    if (shot)
        if (const auto ok = may_draw(on.pack, options.shot); !ok) {
            std::fprintf(stderr, "starspeed-studio: %s\n", ok.error().message.c_str());
            return 1;
        }
    // (The fonts and the language files the studio brings, where the build puts them.)
    const char* const base = SDL_GetBasePath();
    const std::filesystem::path data =
        std::filesystem::path(reinterpret_cast<const char8_t*>(base ? base : "")) / "studio-data";
    std::string language_trouble;
    if (const auto ok = load_language(data / "lang", options.language); !ok) {
        language_trouble = ok.error().message;
        std::fprintf(stderr, "starspeed-studio: %s\n", language_trouble.c_str());
    }
    // (A picture of the window needs no display.)
    if (shot)
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "%s\n", tr("error.window", {SDL_GetError()}).c_str());
        return 1;
    }
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer(tr("app.name").c_str(), options.width, options.height,
                                     SDL_WINDOW_RESIZABLE | (shot ? SDL_WINDOW_HIDDEN : 0u),
                                     &window, &renderer)) {
        std::fprintf(stderr, "%s\n", tr("error.window", {SDL_GetError()}).c_str());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(renderer, shot ? 0 : 1);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    // (Where the panels were put is kept beside the undo histories.)
    static std::string layout;
    if (shot) {
        io.IniFilename = nullptr;
    } else {
        std::error_code error;
        const auto dir = default_state_dir();
        std::filesystem::create_directories(dir, error);
        const auto name = (dir / "window.ini").u8string();
        layout.assign(name.begin(), name.end());
        io.IniFilename = layout.c_str();
    }
    // (The size chosen before; a picture of the window is the same on every machine.)
    const int display =
        shot ? 100 : size_for_display(SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window)));
    std::filesystem::path keep;
    std::optional<int> chosen;
    std::string size_trouble;
    if (!shot) {
        keep = default_state_dir();
        if (const auto read = read_interface_size(keep))
            chosen = *read;
        else
            size_trouble = read.error().message;
        if (!size_trouble.empty())
            std::fprintf(stderr, "starspeed-studio: %s\n", size_trouble.c_str());
    }
    const int size = options.scale != 0 ? options.scale : chosen.value_or(display);
    const fonts loaded = set_theme(data / "fonts", size);
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    // (The game draws its pictures on a device of its own; without one, in software.)
    std::shared_ptr<render::gpu_surface> gpu;
    if (auto opened = platform::open_gpu())
        gpu = std::move(*opened);
    else
        std::fprintf(stderr, "%s\n", tr("error.no_gpu", {opened.error().message}).c_str());

    int status = 0;
    {
        app panels(on, window, renderer, gpu);
        panels.font = loaded;
        panels.start_size(size, display, keep);
        // (The first scene, else the one asked for.)
        std::string first = options.scene;
        if (first.empty()) {
            const auto list = panels.run("pack.list", {{"kind", "scenes"}}, false);
            if (list && !(*list)["scenes"].empty())
                first = (*list)["scenes"][0].value("name", std::string());
        }
        if (!first.empty())
            panels.open_scene(first);
        if (!options.lights.empty())
            panels.draw_lights(options.lights);
        panels.look_around(options.around);
        panels.seek(options.tick);
        panels.select_member(options.select);
        if (!options.talk.empty())
            panels.show_talk(options.talk, options.state);
        if (!options.room.empty())
            panels.open_room(options.room, options.select);
        if (!options.encounter.empty())
            panels.open_encounter(options.encounter, options.select);
        if (auto* const shown = panels.encounters()) {
            if (const auto from = look_called(options.view))
                shown->layout().look(*from);
            for (int i = 0; i < 2; ++i)
                if (const auto box = box_called(options.boxes[static_cast<std::size_t>(i)]))
                    shown->layout().show(i, *box);
        }
        if (!options.system.empty())
            panels.open_system(options.system);
        if (!options.ship.empty())
            panels.open_ships(options.ship);
        if (!options.part.empty())
            panels.open_parts(options.part);
        if (!options.words.empty())
            panels.open_words(options.words);
        if (!options.sound.empty())
            panels.open_sounds(options.sound);
        if (!options.item.empty())
            panels.open_items(options.item);
        if (!language_trouble.empty())
            panels.tell(language_trouble);
        if (!size_trouble.empty())
            panels.tell(size_trouble);

        if (shot)
            panels.resources().draw_at_once();
        if (!options.shown.empty())
            panels.resources().choose(options.shown);

        int frames = 0;
        while (panels.open()) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    panels.close_asked();
            }
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            panels.frame();
            ImGui::Render();
            SDL_SetRenderDrawColor(renderer, 0x15, 0x13, 0x1a, 255);
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
            if (shot && ++frames == frames_before_shot) {
                if (!write_shot(renderer, options.shot)) {
                    const auto name = options.shot.u8string();
                    std::fprintf(stderr, "%s\n",
                                 tr("error.shot", {std::string(name.begin(), name.end())}).c_str());
                    status = 1;
                }
                break;
            }
            SDL_RenderPresent(renderer);
        }
    }
    gpu.reset(); // (the device goes before SDL does)
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return status;
}

} // namespace starspeed::studio
