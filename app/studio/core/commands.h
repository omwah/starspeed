#pragma once
// The studio's commands: every look at a pack and every change to one, by name, with its
// arguments as JSON and its answer as JSON. The command line and a window both go through here,
// so that neither can do what the other cannot.

#include "core/error.h"
#include "studio/core/project.h"
#include "studio/core/talk.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

namespace starspeed::tools::pack {
class encounter_checker;
} // namespace starspeed::tools::pack

namespace starspeed::studio {

class trials;
class video_jobs;
struct resource;
struct resource_look;
struct star_map_shot;
struct encounter_look;

/// What the commands work on.
struct studio_session {
    project pack;
    std::filesystem::path game; ///< the `starspeed` program that draws the previews
    std::string author;         ///< whose changes these are, as the history tells them
    /// Draws a talk into a .png file; empty in a program built without the means to.
    std::function<core::result<void>(const project&, const talk::picture_request&,
                                     const std::filesystem::path&)>
        draw_talk = {};
    /// Draws a resource (resources.h) into a .png file; empty likewise.
    std::function<core::result<void>(const project&, const resource&, const resource_look&,
                                     const std::filesystem::path&)>
        draw_resource = {};
    /// Draws the star map as the game shows it (star_map.h) into a .png file; empty likewise.
    std::function<core::result<void>(const project&, const star_map_shot&,
                                     const std::filesystem::path&)>
        draw_star_map = {};
    /// Draws the model `bodies:harbour_sun` as a small round picture with nothing about it, and
    /// gives the bytes of its .png file; empty likewise.
    std::function<core::result<std::string>(const project&, const std::string&)> draw_sun = {};
    /// Draws an encounter as the window shows it (encounter_look.h) into a .png file, and with no
    /// file only tells where each ship and body is in the composed view; empty likewise.
    std::function<core::result<nlohmann::ordered_json>(const project&, const encounter_look&,
                                                       const std::filesystem::path&)>
        look_at_encounter = {};
    /// The pack checker's rules for encounters, made the first time they are asked for.
    std::shared_ptr<tools::pack::encounter_checker> encounters = {};
    /// Whether the studio goes on after a command (an agent's, a session's, a window's), so that a
    /// video may be started and left to be made, and a fight left to be played.
    bool stays = false;
    /// The videos started (none until one is).
    std::shared_ptr<video_jobs> videos = {};
    /// The fight being tried in the game (none until one is).
    std::shared_ptr<studio::trials> trials = {};
};

/// Whether `out` may be written as a picture: a .png file that is not one of the pack's, and is
/// not there or is a PNG already.
core::result<void> may_draw(const project& pack, const std::filesystem::path& out);

/// The commands, each with what it does, its arguments and whether it changes the pack.
nlohmann::ordered_json command_list();

/// Runs the command `name` with `args` (an object). A change is held in `on.pack` until `save`.
/// An argument the command has not, one missing and one of the wrong kind are refused.
core::result<nlohmann::ordered_json> run_command(studio_session& on, const std::string& name,
                                                 const nlohmann::ordered_json& args);

} // namespace starspeed::studio
