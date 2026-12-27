#pragma once
// The kinds of particles in the window: each moving in a small picture as the game draws it, the
// field an emitter's kind is chosen by, and the sliders that change a kind.

#include "studio/core/commands.h"
#include "studio/core/particles.h"
#include "studio/window/particle_picture.h"

#include <SDL3/SDL.h>
#include <cstdint>
#include <imgui.h>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace starspeed::studio {

class app;

class particle_view {
public:
    particle_view(app& owner, studio_session& on, SDL_Renderer* renderer);
    ~particle_view();
    particle_view(const particle_view&) = delete;
    particle_view& operator=(const particle_view&) = delete;

    /// The pack may be another: its kinds are read again when next asked for.
    void read() { read_ = false; }
    const games::supply::particle_effects& kinds();
    /// Whether an emitter can give one of them off.
    bool any_steady();
    /// The colour a kind's particles leave with.
    ImU32 ink(const std::string& name);

    /// Draws the kind `name`, moving, as large as `size` (nothing where there is no such kind).
    void moving(const std::string& name, ImVec2 size);
    /// A field that chooses the kind an emitter gives off, among those it can, each shown moving;
    /// true where `effect` is then another. One let go on it from the Browser is taken too.
    bool choice(const char* label, std::string& effect);
    /// The sliders of the kind `name`, with the picture of it as they stand. What they change is
    /// changed for all that give it off. @return the name of a copy just made of it, if one was.
    std::optional<std::string> editor(const std::string& name);
    /// A button that makes a pack's first kind, where it has none an emitter can give off.
    void first_kind();
    /// Makes a kind by a command (`like`: a copy of it). @return its name (none: it was refused).
    std::optional<std::string> make(const std::string& name, const std::string& like);

private:
    using json = nlohmann::ordered_json;
    /// A kind as it is drawn, at one size.
    struct drawn {
        games::supply::particle_effect of;
        std::unique_ptr<particle_show> show;
        SDL_Texture* held = nullptr;
        std::int64_t at = -1;
    };
    void draw(const std::string& key, const games::supply::particle_effect& kind, ImVec2 size);
    void change(const std::string& name, const json& values);

    app& app_;
    studio_session& on_;
    SDL_Renderer* renderer_;
    bool read_ = false;
    games::supply::particle_effects kinds_;
    std::map<std::string, drawn> drawn_;
    std::string live_of_; ///< the kind whose sliders were last held, and what they stood at
    json live_;
};

} // namespace starspeed::studio
