#include "studio/window/resource_picture.h"

#include "audio/cue_map.h"
#include "audio/midi_render.h"
#include "core/sha256.h"
#include "formats/modern/audio_read.h"
#include "formats/modern/midi_read.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/host/game_host.h"
#include "games/common/ui/screen.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/supply/flight_moves_json.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/movements.h"
#include "studio/core/particles.h"
#include "studio/core/sounds.h"
#include "studio/core/strings.h"
#include "studio/core/talk.h"
#include "studio/core/timeline_script.h"
#include "studio/window/layout_scene.h"
#include "studio/window/particle_picture.h"
#include "studio/window/stage.h"
#include "studio/window/talk_stage.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <numbers>
#include <random>
#include <set>
#include <system_error>
#include <utility>

namespace starspeed::studio {

namespace {

namespace s3d = games::scene3d;
using json = nlohmann::ordered_json;

/// The ticks a room and an encounter are given to come up.
constexpr std::int64_t room_ticks = 20, encounter_ticks = 140;
/// The moment of a scene shown where none is asked for, and how far on it is looked for a picture
/// that is not dark.
constexpr std::int64_t scene_tick = 140, scene_step = 70;
constexpr int scene_steps = 6;
/// How far from the middle of the world a viewpoint may be, in units.
constexpr double farthest = 4'000'000;
/// An answer no choice has, so that a scene takes its defaults and waits for no key.
constexpr int no_answer = 4096;

std::filesystem::path path_in(const project& pack, const std::string& file) {
    return pack.dir() / std::filesystem::path(std::u8string(file.begin(), file.end()));
}

core::result<std::vector<std::uint8_t>> bytes_of(const project& pack, const std::string& file) {
    std::ifstream in(path_in(pack, file), std::ios::binary);
    if (!in)
        return core::fail(core::errc::io, tr("assets.error.not_read", {file}));
    return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in),
                                     std::istreambuf_iterator<char>()};
}

core::result<content::image> png_of(const project& pack, const std::string& file) {
    const auto bytes = bytes_of(pack, file);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto read = formats::decode_png(*bytes);
    if (!read)
        return core::fail(core::errc::invalid,
                          tr("assets.error.no_picture", {file, read.error().message}));
    return in_full_colour(std::move(*read));
}

/// Whether a picture shows next to nothing, as a scene that fades in does at its start.
bool dark(const content::image& picture) {
    std::size_t lit = 0, seen = 0;
    for (std::size_t i = 0; i + 3 < picture.pixels.size(); i += 4 * 61, ++seen)
        lit += picture.pixels[i] + picture.pixels[i + 1] + picture.pixels[i + 2] > 72 ? 1 : 0;
    return lit * 50 < seen;
}

/// What a model is shown by, shared with the scene being played.
struct shown_model {
    std::string set, entry, trouble;
    std::string clip; ///< the clip it plays (empty: none)
    std::vector<std::pair<std::string, int>> shapes; ///< of its face, in per cent
    std::string says;                                ///< what its mouth says, over and over
    /// The movement in flight it makes over and over (none: none), and its number in the file.
    std::optional<games::supply::flight_move> move;
    int index = -1;
    double radius = 0;
    std::optional<model_face> face; ///< looked at where it makes one, or its mouth speaks
};

/// The studio's own scene of one model in empty space.
class showing final : public s3d::scene_script {
public:
    explicit showing(std::shared_ptr<shown_model> on) : on_(std::move(on)) {
        options_.skip = s3d::scene_options::skip_by::none;
    }
    const std::string& name() const override { return name_; }
    const s3d::scene_options& options() const override { return options_; }
    state resume(s3d::director& d) override {
        if (!begun_) {
            begun_ = true;
            s3d::body_record body;
            body.id = "studio.shown";
            body.set = on_->set;
            body.entry = on_->entry;
            if (const auto made = d.bodies().add(body, d.setup().models, d.tick()); made) {
                on_->radius = d.bodies().radius(*made);
                s3d::clip_order order;
                order.clip = on_->clip;
                order.loop = true;
                if (const auto played = d.animate(*made, order); !played)
                    on_->trouble = played.error().message;
                for (const auto& [shape, level] : on_->shapes)
                    if (const auto taken = d.shape(*made, shape, level); !taken)
                        on_->trouble = taken.error().message;
                slot_ = *made, begun_at_ = d.tick();
            } else {
                on_->trouble = made.error().message;
            }
            s3d::camera_record camera;
            camera.id = "studio";
            camera.view.at = {0, -4000, 0};
            camera.view.avoid_hulls = false;
            if (const auto made = d.add_camera(camera))
                d.view(*made);
            else
                on_->trouble = made.error().message;
        }
        if (on_->move && on_->trouble.empty())
            make_move(d);
        if (d.tick() >= says_again_)
            says_again_ = d.tick() + speak(d);
        // (A movement is seen to at each tick, and the words as they are over.)
        d.wait_ticks(on_->move ? 1 : says_again_ - d.tick());
        return state::waiting;
    }
    void skipped(s3d::director&) override {}
    void ended(s3d::director&) override {}
    void drop() override {}

private:
    /// Has the model say its words, and returns how many ticks there are till it says them again.
    std::int64_t speak(s3d::director& d) {
        const auto moves = on_->says.empty() || slot_ < 0 ? nullptr : d.moves_of(slot_);
        if (!moves || !*moves || !(*moves)->mouth.any())
            return 1;
        namespace speech = games::animation;
        speech::spoken_line line;
        line.sounds =
            std::make_shared<const std::vector<speech::mouth_sound>>(speech::sounds_of(on_->says));
        line.begun = d.tick();
        line.ticks_per_second = d.bodies().ticks_per_second();
        d.bodies().speak(slot_, {line, (*moves)->mouth, 0});
        return speech::ticks_to_say(speech::letters_in(on_->says), line.a_second,
                                    line.ticks_per_second) +
               line.ticks_per_second / 2;
    }

    /// Makes the movement: there, a rest, back, a rest, and again.
    void make_move(s3d::director& d) {
        const auto& move = *on_->move;
        constexpr std::int64_t rest = 35;
        const std::int64_t gone = d.tick() - begun_at_;
        if (!move.part.empty() && move.spins()) {
            if (gone == 0)
                d.bodies().spin_part(slot_, move.part, move.spin, d.tick());
            return;
        }
        if (move.part.empty()) {
            const auto length = d.bodies().clip_of(slot_).ticks(70).value_or(0);
            if (gone == 0 || (!move.loop && gone % (length + rest) == 0)) {
                s3d::clip_order order;
                order.clip = move.clip, order.loop = move.loop, order.speed = move.speed;
                if (const auto played = d.animate(slot_, order); !played)
                    on_->trouble = played.error().message;
            }
            return;
        }
        const std::int64_t way = move.ticks + rest, at = gone % (2 * way);
        if (at != 0 && at != way)
            return;
        const bool there = at == 0;
        std::array<s3d::angle, 3> to{};
        s3d::vec64 slide{};
        if (there) {
            for (std::size_t k = 0; k < 3; ++k)
                to[k] = s3d::angle_of_degrees(move.turn[k]);
            slide = {move.slide[0], move.slide[1], move.slide[2]};
        }
        d.bodies().turn_part(slot_, move.part, to, move.ticks, move.ease, d.tick());
        d.bodies().slide_part(slot_, move.part, slide, move.ticks, move.ease, d.tick());
    }

    std::int64_t begun_at_ = 0, says_again_ = 0;
    std::shared_ptr<shown_model> on_;
    int slot_ = -1;
    std::string name_ = "studio_model";
    s3d::scene_options options_;
    bool begun_ = false;
};

/// The way from the middle of a thing to where it is seen from, 1 long.
stage_point way_to(const resource_look& look) {
    const double round = look.yaw * std::numbers::pi / 180, up = look.down * std::numbers::pi / 180;
    return {-std::sin(round) * std::cos(up), -std::cos(round) * std::cos(up), std::sin(up)};
}

/// How many radii off a ball fills a picture 16 wide and 9 tall seen at `fov` degrees across.
double radii_away(double fov) {
    const double half = std::atan(std::tan(fov * std::numbers::pi / 360) * 9 / 16);
    return 1.04 / std::sin(half);
}

/// The lowest number of the pack's clusters.
int first_cluster(const project& pack) {
    int out = 0;
    for (const auto& path : pack.files())
        if (path.starts_with("clusters/") && path.ends_with(".json"))
            if (const int number = std::atoi(path.c_str() + 9);
                number > 0 && (out == 0 || number < out))
                out = number;
    return std::max(out, 1);
}

/// The scenes of the studio's own that show one movement each: name of the movement -> scene.
struct movement_scenes {
    std::map<std::string, std::string> scenes;
    std::map<std::string, std::string> files;
};

/// The models of the pack's set `ships` and their radii.
std::map<std::string, std::int64_t> radii_of_ships(const project& pack) {
    std::map<std::string, std::int64_t> out;
    const auto text = pack.read("models/ships.json");
    const auto doc = text && *text ? json_at(**text, "meshes") : core::result<json>(json());
    if (doc && doc->is_array())
        for (const auto& mesh : *doc)
            if (mesh.is_object() && mesh.contains("name") && mesh["name"].is_string())
                out["ships:" + mesh["name"].get<std::string>()] =
                    mesh.contains("radius") && mesh["radius"].is_number()
                        ? std::clamp<std::int64_t>(mesh["radius"].get<std::int64_t>(), 0, 100000)
                        : 0;
    return out;
}

movement_scenes scenes_of_movements(const project& pack) {
    movement_scenes out;
    const auto list = movement_list(pack);
    if (!list)
        return out;
    // (The ship moved is the first one a scene of the pack has, else the largest of the ships' own
    // set that is no world.)
    std::string model;
    std::int64_t radius = 0;
    const auto sizes = radii_of_ships(pack);
    for (const auto& scene : scenes_with_sets(pack))
        for (const auto& [id, name] : bodies_of_scene(pack, scene))
            if (model.empty() && sizes.contains(name)) {
                model = name;
                radius = sizes.at(name);
            }
    if (model.empty())
        for (const auto& [name, size] : sizes)
            if (model.empty() || (size > radius && size <= 600)) {
                model = name;
                radius = size;
            }
    if (model.empty())
        return out;
    const json other{{"id", "other"}, {"model", model}, {"at", json::array({900, 1800, 0})}};
    const json ship{{"id", "ship"}, {"model", model}, {"at", json::array({0, 0, 0})}};
    int number = 0;
    for (const auto& movement : *list) {
        const std::string name = movement.value("name", std::string());
        const bool camera = movement.value("moves", std::string()) == "camera";
        const std::string scene = "studio_shows_" + std::to_string(++number);
        json bodies = json::array({ship});
        if (!camera && std::ranges::any_of(movement["params"], [](const json& p) {
                return p.value("type", std::string()) == "body";
            }))
            bodies.push_back(other);
        const json set{
            {"format", 1},
            {"sky", {{"stars", true}, {"dust", true}}},
            {"bodies", bodies},
            {"cameras",
             {{"side",
               {{"at", json::array({-900 - 2 * radius, -800 - 2 * radius, 500 + radius})},
                {"look", "ship"},
                {"fov", 60}}}}}};
        json clip{{"id", 2},
                  {"at", 0},
                  {"beats", 8},
                  {"kind", camera ? "camera_move" : "move"},
                  {"movement", name},
                  {"version", movement["version"]},
                  {"params", first_values(movement, set, camera ? "" : "ship")}};
        if (!camera)
            clip["body"] = "ship";
        const json timeline{
            {"tempo", 120},
            {"beats", 8},
            {"clips",
             json::array({{{"id", 1}, {"at", 0}, {"kind", "camera"}, {"camera", "side"}}, clip})},
            {"patterns", json::object()}};
        out.files["scenes/3d/" + scene + ".json"] = set.dump();
        out.files["scripts/studio/" + scene + ".lua"] = timeline_script(scene, timeline);
        out.scenes[name] = scene; // (the newest version comes last)
    }
    return out;
}

/// Whether a picture can do without the file: what is heard, and what only tools read.
bool left_behind(const std::string& path) {
    for (const std::string_view ending : {".wav", ".ogg", ".flac", ".mp3", ".mid", ".sf2"})
        if (path.ends_with(ending))
            return true;
    return path.starts_with("tools/") || path.starts_with("tests/");
}

/// A copy of the pack as it is with its changes held, and files besides, in a temporary folder that
/// goes with it. (The game runs the scripts a pack has on the disk: scenes of the studio's own need
/// a copy, as they are not for the pack itself.)
class pack_copy {
public:
    pack_copy() = default;
    ~pack_copy() {
        std::error_code ignored;
        if (!dir_.empty())
            std::filesystem::remove_all(dir_, ignored);
    }
    pack_copy(const pack_copy&) = delete;
    pack_copy& operator=(const pack_copy&) = delete;

    const std::filesystem::path& dir() const { return dir_; }

    /// Makes the copy what `pack` and `more` are now, writing only what is another than it was;
    /// gives whether anything was.
    core::result<bool> bring(const project& pack, const std::map<std::string, std::string>& more) {
        std::error_code error;
        std::random_device random;
        for (int tries = 0; tries < 64 && dir_.empty(); ++tries) {
            const auto at = std::filesystem::temp_directory_path(error) /
                            ("starspeed-studio-movements-" + std::to_string(random()));
            if (!error && std::filesystem::create_directory(at, error))
                dir_ = at;
        }
        if (dir_.empty())
            return core::fail(core::errc::io, tr("error.no_temporary_folder"));
        bool any = false;
        std::set<std::string> now;
        for (const auto& path : pack.files()) {
            if (left_behind(path) || more.contains(path))
                continue;
            if (path.ends_with(".json") || path.ends_with(".lua")) {
                const auto text = pack.read(path);
                if (!text)
                    return std::unexpected(text.error());
                if (!*text)
                    continue;
                now.insert(path);
                if (const auto ok = put(path, **text, any); !ok)
                    return std::unexpected(ok.error());
                continue;
            }
            now.insert(path);
            const auto from = path_in(pack, path);
            const auto size = std::filesystem::file_size(from, error);
            const auto time = error ? std::filesystem::file_time_type()
                                    : std::filesystem::last_write_time(from, error);
            if (error)
                return failed(error);
            const auto stamp =
                std::to_string(size) + " " + std::to_string(time.time_since_epoch().count());
            if (const auto was = held_.find(path); was != held_.end() && was->second == stamp)
                continue;
            any = true;
            const auto file = made_room(path, error);
            if (!error)
                std::filesystem::copy_file(from, file, error);
            if (error)
                return failed(error);
            held_[path] = stamp;
        }
        for (const auto& [path, text] : more) {
            now.insert(path);
            if (const auto ok = put(path, text, any); !ok)
                return std::unexpected(ok.error());
        }
        for (auto it = held_.begin(); it != held_.end();) {
            if (now.contains(it->first)) {
                ++it;
                continue;
            }
            any = true;
            std::filesystem::remove(at(it->first), error);
            if (error)
                return failed(error);
            it = held_.erase(it);
        }
        return any;
    }

private:
    std::filesystem::path at(const std::string& path) const {
        return dir_ / "pack" / std::filesystem::path(std::u8string(path.begin(), path.end()));
    }
    static std::unexpected<core::error> failed(const std::error_code& error) {
        return core::fail(core::errc::io, tr("assets.error.no_copy", {error.message()}));
    }
    /// Where the file `path` goes, with its folder there and what was in its place away.
    std::filesystem::path made_room(const std::string& path, std::error_code& error) {
        held_.erase(path);
        auto file = at(path);
        std::filesystem::create_directories(file.parent_path(), error);
        if (!error)
            std::filesystem::remove(file, error);
        return file;
    }
    core::result<void> put(const std::string& path, const std::string& text, bool& any) {
        const auto stamp = core::sha256_hex(
            core::byte_view(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
        if (const auto was = held_.find(path); was != held_.end() && was->second == stamp)
            return {};
        any = true;
        std::error_code error;
        const auto file = made_room(path, error);
        if (error)
            return failed(error);
        std::ofstream out(file, std::ios::binary);
        out << text;
        out.close();
        if (!out)
            return failed(std::make_error_code(std::errc::io_error));
        held_[path] = stamp;
        return {};
    }

    std::filesystem::path dir_;
    std::map<std::string, std::string> held_; ///< what each file of it was made from
};

} // namespace

struct resource_viewer::state {
    const project& pack;
    std::shared_ptr<render::gpu_surface> gpu;
    // (A scene is played with what the game's scripts ask for heeded, a screen shown alone is not:
    // each has a stage of its own.)
    std::unique_ptr<stage> scenes, movements, screens;
    movement_scenes shown;
    std::string playing, model;
    std::shared_ptr<shown_model> with;
    std::unique_ptr<layout_scene> system;
    std::string system_name;
    pack_copy copied;         ///< the pack with `shown`'s scenes, which `movements` plays
    bool copy_is_new = false; ///< it is of the pack as it is
    bool ended = false;

    state(const project& of, std::shared_ptr<render::gpu_surface> with_gpu)
        : pack(of), gpu(std::move(with_gpu)) {}
    ~state() { movements.reset(); } // (before the copy it plays is taken away)

    /// The stage the movements are shown on. (An error is found again the next time: nothing half
    /// made is kept.)
    core::result<stage*> movement_stage() {
        if (movements && copy_is_new)
            return movements.get();
        shown = scenes_of_movements(pack);
        const auto other = copied.bring(pack, shown.files);
        if (!other || *other)
            movements.reset();
        if (!other)
            return std::unexpected(other.error());
        if (!movements) {
            playing.clear();
            const auto copy = project::open(copied.dir() / "pack", copied.dir() / "state");
            if (!copy)
                return std::unexpected(copy.error());
            auto made = stage::open(*copy, gpu);
            if (!made)
                return std::unexpected(made.error());
            movements = std::move(*made);
        }
        copy_is_new = true;
        return movements.get();
    }

    core::result<stage*> opened(std::unique_ptr<stage>& which) {
        if (!which) {
            auto made = stage::open(pack, gpu);
            if (!made)
                return std::unexpected(made.error());
            which = std::move(*made);
        }
        return which.get();
    }

    core::result<content::image> drawn(stage& on, int size) {
        const auto* const picture = on.picture();
        if (!picture)
            return core::fail(core::errc::invalid, tr("assets.error.nothing_drawn"));
        return smaller(*picture, size);
    }

    core::result<content::image> of_model(const resource& what, const resource_look& look);
    core::result<content::image> of_system(const resource& what, const resource_look& look);
    core::result<content::image> of_scene(const resource& what, const resource_look& look);
    core::result<content::image> of_screen(const resource& what, const resource_look& look);
};

core::result<content::image> resource_viewer::state::of_model(const resource& what,
                                                              const resource_look& look) {
    const auto on = opened(screens);
    if (!on)
        return std::unexpected(on.error());
    if (model != what.name || with->clip != look.clip || with->index != look.move ||
        with->shapes != look.shapes || with->says != look.says) {
        model.clear();
        with = std::make_shared<shown_model>();
        with->clip = look.clip;
        with->shapes = look.shapes;
        with->says = look.says;
        if (!look.shapes.empty() || !look.says.empty())
            with->face = face_of_model(pack, what.name);
        with->index = look.move;
        if (look.move >= 0) {
            const auto moves = flight_of_model(pack, what.name);
            std::vector<games::supply::flight_move> read;
            if (const auto ok =
                    games::supply::read_flight_moves(nlohmann::json(moves), read, what.name);
                !ok)
                return std::unexpected(ok.error());
            if (static_cast<std::size_t>(look.move) < read.size())
                with->move = read[static_cast<std::size_t>(look.move)];
        }
        const auto colon = what.name.find(':');
        with->set = what.name.substr(0, colon);
        with->entry = colon == std::string::npos ? "0" : what.name.substr(colon + 1);
        (*on)->look_from(std::nullopt);
        const auto shown = (*on)->show([with = with](games::common::campaign& game)
                                           -> core::result<std::unique_ptr<games::ui::screen>> {
            std::string why;
            auto screen = game.make_scene3d(std::make_shared<showing>(with), why);
            if (!screen)
                return core::fail(core::errc::invalid,
                                  tr("assets.error.not_shown", {with->entry, why}));
            return screen;
        });
        if (!shown)
            return std::unexpected(shown.error());
        if (const auto ran = (*on)->seek(1); !ran)
            return std::unexpected(ran.error());
        if (!with->trouble.empty())
            return core::fail(core::errc::invalid,
                              tr("assets.error.not_shown", {what.name, with->trouble}));
        model = what.name;
    }
    if (!look.clip.empty() || !look.says.empty() || look.move >= 0)
        if (const auto ran = (*on)->seek(1 + std::max<std::int64_t>(look.tick, 0)); !ran)
            return std::unexpected(ran.error());
    constexpr int fov = 40;
    // (A face is looked at with room about it: the clip it plays may move the head.)
    const auto at = with->face ? with->face->middle : std::array<double, 3>{};
    const double radius =
        with->face ? std::max(with->face->radius * 1.5, 1.0) : std::max(with->radius, 10.0) * .85;
    const double off =
        std::min(radius * radii_away(fov) * std::clamp(look.away, 0.2, 10.0), farthest);
    const auto way = way_to(look);
    (*on)->look_from(stage_viewpoint{
        {at[0] + way[0] * off, at[1] + way[1] * off, at[2] + way[2] * off}, at, fov});
    return drawn(**on, look.size);
}

core::result<content::image> resource_viewer::state::of_system(const resource& what,
                                                               const resource_look& look) {
    if (!system || system_name != what.name) {
        system.reset();
        auto made = layout_scene::open(pack, what.name, {}, gpu);
        if (!made)
            return std::unexpected(made.error());
        system = std::move(*made);
        system_name = what.name;
    }
    layout_shot shot;
    shot.ships.push_back({});
    shot.ships.front().shown = false;
    // (Drawn once for where its bodies are, then from beside the world.)
    if (system->bodies().empty())
        static_cast<void>(system->picture(shot));
    const layout_body* world = nullptr;
    for (const auto& body : system->bodies())
        if (body.radius > 0 && (!world || body.radius > world->radius) && body.id != "sys.sun")
            world = &body;
    const auto way = way_to(look);
    if (world) {
        const double off = std::min(
            world->radius * radii_away(50) * 1.25 * std::clamp(look.away, 0.2, 10.0), farthest);
        for (std::size_t k = 0; k < 3; ++k) {
            shot.aim[k] = static_cast<int>(world->at[k]);
            shot.eye[k] =
                static_cast<int>(std::clamp(world->at[k] + way[k] * off, -farthest, farthest));
        }
    } else {
        shot.aim = {static_cast<int>(-way[0] * 10000), static_cast<int>(-way[1] * 10000),
                    static_cast<int>(-way[2] * 10000)};
    }
    const auto* const picture = system->picture(shot);
    if (!picture)
        return core::fail(core::errc::invalid,
                          tr("assets.error.not_shown", {what.name, system->trouble()}));
    return smaller(*picture, look.size);
}

core::result<content::image> resource_viewer::state::of_scene(const resource& what,
                                                              const resource_look& look) {
    const bool movement = what.kind == "movement";
    const auto on = movement ? movement_stage() : opened(scenes);
    if (!on)
        return std::unexpected(on.error());
    std::string name = what.name, args;
    if (movement) {
        const auto found = shown.scenes.find(name);
        if (found == shown.scenes.end())
            return core::fail(core::errc::invalid, tr("assets.error.no_ship"));
        name = found->second;
    } else if (const auto set = pack.read("scenes/3d/" + name + ".json"); set && *set) {
        // (One set where its trigger was is played for the first system.)
        if (const auto at = json_at(**set, "system/at"); at && *at == "trigger")
            args = R"({"system": 0})";
    }
    if (playing != what.id() || (*on)->at() < 0) {
        playing.clear();
        if (const auto ok = (*on)->play(name, args, {no_answer}); !ok)
            return std::unexpected(ok.error());
        playing = what.id();
    }
    std::int64_t tick = look.tick >= 0 ? look.tick : scene_tick;
    core::result<content::image> out = core::fail(core::errc::invalid, std::string());
    for (int step = 0; step < scene_steps; ++step, tick += scene_step) {
        if (const auto ok = (*on)->seek(tick); !ok)
            return std::unexpected(ok.error());
        auto now = drawn(**on, look.size);
        ended = (*on)->ended();
        if (now || !out)
            out = std::move(now);
        if (look.tick >= 0 || ended || (out && !dark(*out)))
            break;
    }
    return out;
}

core::result<content::image> resource_viewer::state::of_screen(const resource& what,
                                                               const resource_look& look) {
    const auto on = opened(screens);
    if (!on)
        return std::unexpected(on.error());
    model.clear();
    (*on)->look_from(std::nullopt);
    if (what.kind == "conversation") {
        const auto talks = talk::list(pack);
        if (!talks)
            return std::unexpected(talks.error());
        const auto found = std::ranges::find(*talks, what.name, &talk::entry::name);
        if (found == talks->end())
            return core::fail(core::errc::not_found, tr("assets.error.nothing_drawn"));
        if (const auto ok = show_talk(**on, pack, {*found, {}, json::object(), 0}); !ok)
            return std::unexpected(ok.error());
        return drawn(**on, look.size);
    }
    const bool room = what.kind == "room";
    auto* const host = &(*on)->host();
    const auto shown = (*on)->show(
        [room, host, name = what.name, cluster = first_cluster(pack)](
            games::common::campaign& game) -> core::result<std::unique_ptr<games::ui::screen>> {
            if (room)
                static_cast<void>(game.start_new_game(cluster));
            std::string why;
            auto made = room ? game.make_room(name, std::string(), why, {std::string(), 0, nullptr})
                             : game.try_encounter(name, why);
            if (host->requests())
                host->requests()->drop_openings();
            if (!made)
                return core::fail(core::errc::invalid, tr("assets.error.not_shown", {name, why}));
            return made;
        });
    if (!shown)
        return std::unexpected(shown.error());
    if (const auto ran = (*on)->seek(room ? room_ticks : encounter_ticks); !ran)
        return std::unexpected(ran.error());
    return drawn(**on, look.size);
}

resource_viewer::resource_viewer(const project& pack, std::shared_ptr<render::gpu_surface> gpu)
    : state_(std::make_unique<state>(pack, std::move(gpu))) {}
resource_viewer::~resource_viewer() = default;

void resource_viewer::renew() {
    state& s = *state_;
    s.scenes.reset();
    s.screens.reset();
    s.system.reset();
    s.system_name.clear();
    s.with.reset();
    s.model.clear();
    s.playing.clear();
    s.copy_is_new = false;
}

bool resource_viewer::ended() const {
    return state_->ended;
}

core::result<content::image> resource_viewer::picture(const resource& what,
                                                      const resource_look& look) {
    state& s = *state_;
    if (what.kind == "model")
        return s.of_model(what, look);
    if (what.kind == "system")
        return s.of_system(what, look);
    if (what.kind == "scene" || what.kind == "movement")
        return s.of_scene(what, look);
    if (what.kind == "room" || what.kind == "conversation" || what.kind == "encounter")
        return s.of_screen(what, look);
    if (what.kind == "particle") {
        const auto kinds = particles_of(s.pack);
        if (!kinds)
            return std::unexpected(kinds.error());
        const auto found = kinds->find(what.name);
        if (found == kinds->end())
            return core::fail(core::errc::not_found, tr("assets.error.nothing_drawn"));
        return particle_show(found->second)
            .picture(look.tick, look.size, std::max(look.size * 9 / 16, 1));
    }
    if (what.kind == "picture") {
        const auto read = png_of(s.pack, what.name);
        return read ? core::result<content::image>(smaller(*read, look.size)) : read;
    }
    if (what.kind == "sprite") {
        const auto text = s.pack.read(what.files.front());
        const auto doc = text && *text ? parse_json(**text) : core::result<json>(json());
        if (!doc || what.files.size() < 2)
            return core::fail(core::errc::invalid,
                              tr("assets.error.not_read", {what.files.front()}));
        const auto sheet = png_of(s.pack, what.files[1]);
        const auto cut = json_at(**text, "frames/0/cut");
        if (!sheet || !cut || !cut->is_array() || cut->size() != 4)
            return sheet ? core::result<content::image>(smaller(*sheet, look.size)) : sheet;
        const auto at = [&](std::size_t k, int most) {
            return (*cut)[k].is_number() ? std::clamp((*cut)[k].get<int>(), 0, most) : 0;
        };
        const int left = at(0, sheet->width), top = at(1, sheet->height);
        content::image frame{at(2, sheet->width - left),
                             at(3, sheet->height - top),
                             content::pixel_format::rgba8,
                             {},
                             {}};
        for (int y = 0; y < frame.height; ++y) {
            const auto from = sheet->pixels.begin() +
                              (static_cast<std::ptrdiff_t>(top + y) * sheet->width + left) * 4;
            frame.pixels.insert(frame.pixels.end(), from, from + frame.width * 4);
        }
        return smaller(frame, look.size);
    }
    if (what.kind == "sound" || what.kind == "music") {
        const auto clip = resource_sound(s.pack, what);
        if (!clip)
            return std::unexpected(clip.error());
        content::image out{
            look.size, std::max(look.size / 4, 8), content::pixel_format::rgba8, {}, {}};
        out.pixels.assign(static_cast<std::size_t>(out.width) * out.height * 4, 0);
        const auto parts = loudness(*clip, static_cast<std::size_t>(out.width));
        for (int x = 0; x < out.width; ++x) {
            const int half =
                std::max(1, static_cast<int>(parts[static_cast<std::size_t>(x)] * out.height / 2));
            for (int y = out.height / 2 - half; y < std::min(out.height / 2 + half, out.height);
                 ++y)
                for (int k = 0; k < 4; ++k) {
                    constexpr std::uint8_t ink[] = {0x7B, 0xC9, 0x8F, 0xFF};
                    out.pixels[(static_cast<std::size_t>(y) * out.width + x) * 4 + k] = ink[k];
                }
        }
        return out;
    }
    return core::fail(core::errc::invalid, tr("assets.error.nothing_drawn"));
}

content::image in_full_colour(content::image read) {
    if (read.format == content::pixel_format::rgba8)
        return read;
    // (Entry 0 of a palette is the game's clear colour; a picture with none is of greys.)
    content::image out{read.width, read.height, content::pixel_format::rgba8, {}, {}};
    out.pixels.reserve(read.pixels.size() * 4);
    for (const auto entry : read.pixels) {
        const auto colour = read.pal ? read.pal->colors[entry] : content::rgb{entry, entry, entry};
        out.pixels.insert(out.pixels.end(),
                          {colour.r, colour.g, colour.b,
                           static_cast<std::uint8_t>(read.pal && entry == 0 ? 0 : 255)});
    }
    return out;
}

content::image smaller(const content::image& from, int size, bool square) {
    if (from.format != content::pixel_format::rgba8 || from.width <= 0 || from.height <= 0)
        return from;
    const int side = std::min(from.width, from.height);
    const int wide = square ? side : from.width, tall = square ? side : from.height;
    const int left = (from.width - wide) / 2, top = (from.height - tall) / 2;
    const double scale = std::min(1.0, static_cast<double>(size) / std::max(wide, tall));
    content::image out{std::max(1, static_cast<int>(std::lround(wide * scale))),
                       std::max(1, static_cast<int>(std::lround(tall * scale))),
                       content::pixel_format::rgba8,
                       {},
                       {}};
    out.pixels.resize(static_cast<std::size_t>(out.width) * out.height * 4);
    for (int y = 0; y < out.height; ++y) {
        const int y0 = y * tall / out.height, y1 = std::max(y0 + 1, (y + 1) * tall / out.height);
        for (int x = 0; x < out.width; ++x) {
            const int x0 = x * wide / out.width, x1 = std::max(x0 + 1, (x + 1) * wide / out.width);
            std::uint64_t sum[4]{};
            for (int v = y0; v < y1; ++v)
                for (int u = x0; u < x1; ++u) {
                    const auto* const p =
                        &from.pixels[(static_cast<std::size_t>(top + v) * from.width + left + u) *
                                     4];
                    for (int k = 0; k < 3; ++k)
                        sum[k] += static_cast<std::uint64_t>(p[k]) * p[3];
                    sum[3] += p[3];
                }
            const auto count = static_cast<std::uint64_t>(y1 - y0) * (x1 - x0);
            auto* const to = &out.pixels[(static_cast<std::size_t>(y) * out.width + x) * 4];
            for (int k = 0; k < 3; ++k)
                to[k] = static_cast<std::uint8_t>(sum[3] ? sum[k] / sum[3] : 0);
            to[3] = static_cast<std::uint8_t>(sum[3] / count);
        }
    }
    return out;
}

namespace {

core::result<audio::cue_map> cues_of(const project& pack) {
    const auto text = pack.read("cues.json");
    if (!text)
        return std::unexpected(text.error());
    auto map = audio::cue_map::parse(*text ? **text : std::string("{\"cues\": {}}"));
    if (!map)
        return core::fail(core::errc::invalid,
                          tr("assets.error.no_sound", {"cues.json", map.error().message}));
    return map;
}

core::result<audio::sample_clip> recorded(const project& pack, const std::string& file) {
    const auto bytes = bytes_of(pack, file);
    if (!bytes)
        return std::unexpected(bytes.error());
    auto clip = formats::decode_audio(*bytes);
    if (!clip)
        return core::fail(core::errc::invalid,
                          tr("assets.error.no_sound", {file, clip.error().message}));
    return audio::sample_clip{clip->rate, clip->channels, std::move(clip->samples)};
}

/// A MIDI file as the instruments of the file `bank` play it.
core::result<audio::sample_clip> played(const project& pack, const std::string& file,
                                        const std::string& bank_file) {
    const auto song_bytes = bytes_of(pack, file);
    const auto bank = bytes_of(pack, bank_file);
    if (!song_bytes || !bank)
        return std::unexpected((song_bytes ? bank : song_bytes).error());
    const auto song = formats::decode_midi(*song_bytes);
    if (!song)
        return std::unexpected(song.error());
    return audio::render_midi(*song, *bank, audio::midi_render_rate);
}

} // namespace

core::result<audio::sample_clip> sound_of_file(const project& pack, const std::string& file) {
    if (!is_midi(file))
        return recorded(pack, file);
    const auto map = cues_of(pack);
    if (!map)
        return std::unexpected(map.error());
    if (map->soundfont().empty())
        return core::fail(core::errc::unsupported, tr("assets.error.needs_device", {file}));
    return played(pack, file, map->soundfont());
}

core::result<audio::sample_clip> resource_sound(const project& pack, const resource& what) {
    if (!what.files.empty() && what.files.front() == what.name)
        return recorded(pack, what.name);
    const auto map = cues_of(pack);
    if (!map)
        return std::unexpected(map.error());
    const auto* const cue = map->find(what.name);
    std::string why;
    for (const auto& source : cue ? cue->sources : std::vector<audio::cue_source>{}) {
        core::result<audio::sample_clip> clip = core::fail(core::errc::unsupported, std::string());
        if (const auto* const recording = std::get_if<audio::recording_source>(&source)) {
            clip = recorded(pack, recording->file);
        } else if (const auto* const midi = std::get_if<audio::midi_source>(&source);
                   midi && !map->soundfont().empty()) {
            clip = played(pack, midi->file, map->soundfont());
        }
        if (!clip) {
            if (why.empty())
                why = clip.error().message;
            continue;
        }
        for (auto& sample : clip->samples)
            sample = static_cast<std::int16_t>(std::lround(sample * cue->volume));
        return clip;
    }
    return why.empty()
               ? core::fail(core::errc::unsupported, tr("assets.error.needs_device", {what.name}))
               : core::fail(core::errc::invalid, why);
}

std::vector<float> loudness(const audio::sample_clip& clip, std::size_t count) {
    std::vector<float> out(count);
    const auto frames = clip.frames();
    const auto channels = static_cast<std::size_t>(std::max(clip.channels, 1));
    for (std::size_t i = 0; i < count && frames > 0; ++i) {
        const auto from = i * frames / count, to = std::max(from + 1, (i + 1) * frames / count);
        int most = 0;
        for (std::size_t s = from * channels; s < std::min(to * channels, clip.samples.size()); ++s)
            most = std::max(most, std::abs(static_cast<int>(clip.samples[s])));
        out[i] = static_cast<float>(most) / 32768;
    }
    return out;
}

core::result<content::image> picture_in(const project& pack, const std::string& file) {
    return png_of(pack, file);
}

core::result<void> write_picture(const content::image& picture, const std::filesystem::path& out) {
    const auto png = formats::encode_png(picture);
    if (!png)
        return std::unexpected(png.error());
    std::ofstream file(out, std::ios::binary);
    file.write(reinterpret_cast<const char*>(png->data()),
               static_cast<std::streamsize>(png->size()));
    file.close();
    if (!file) {
        const auto name = out.u8string();
        return core::fail(core::errc::io,
                          tr("error.shot", {std::string(name.begin(), name.end())}));
    }
    return {};
}

core::result<void> draw_resource(const project& pack, const resource& what,
                                 const resource_look& look, const std::filesystem::path& out) {
    resource_viewer viewer(pack, nullptr);
    const auto picture = viewer.picture(what, look);
    if (!picture)
        return std::unexpected(picture.error());
    return write_picture(*picture, out);
}

void keep_newest(const std::filesystem::path& folder, std::size_t most) {
    namespace fs = std::filesystem;
    std::vector<std::pair<fs::file_time_type, fs::path>> all;
    std::error_code error;
    for (auto it = fs::directory_iterator(folder, error); !error && it != fs::directory_iterator();
         it.increment(error)) {
        std::error_code unread;
        const auto time = it->last_write_time(unread);
        if (!unread && it->path().extension() == ".png")
            all.emplace_back(time, it->path());
    }
    if (all.size() <= most)
        return;
    std::ranges::sort(all);
    for (std::size_t i = 0; i < all.size() - most; ++i)
        fs::remove(all[i].second, error);
}

} // namespace starspeed::studio
