// `starspeed-pack check`: a pack judged by the readers the game uses, and by what the game would
// find only later.
#include "audio/cue_map.h"
#include "content/content.h"
#include "ext/mod_manifest.h"
#include "formats/modern/png_read.h"
#include "games/builtin_modules.h"
#include "games/common/dialog/dialog.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/pack/pack_content.h"
#include "games/common/pack/pack_front_end.h"
#include "games/common/pack/pack_game.h"
#include "games/common/pack/pack_module.h"
#include "games/common/pack/withheld_screens.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "pack/pack_tool.h"
#include "render/raster.h"
#include "vfs/vfs.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
using nlohmann::json;
namespace gp = games::pack;

namespace {

/// The first line of a file Git LFS stands in for a large file with.
constexpr std::string_view lfs_first_line = "version https://git-lfs.github.com/spec/v1";

/// The most any one file of a pack is read as text by the checks.
constexpr std::uintmax_t largest_text = 64u * 1024u * 1024u;

/// The text of `path`, none if it cannot be read.
std::optional<std::string> read_text(const fs::path& path) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > largest_text)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

/// Whether `word` looks like the name of one of a pack's files (it ends in an extension the pack
/// uses).
bool looks_like_file(std::string_view word) {
    for (const std::string_view ext : {".json", ".toml", ".png", ".lua"})
        if (word.size() > ext.size() && word.ends_with(ext))
            return true;
    return false;
}

/// The checks, which add what they find to `found`.
class checker {
public:
    explicit checker(fs::path dir) : dir_(std::move(dir)) {}

    std::vector<problem> run() {
        std::error_code error;
        if (!fs::is_directory(dir_, error)) {
            add(dir_.generic_string(), "(directory)", "is not a directory");
            return found_;
        }
        list_files();
        mount();
        check_manifest();
        if (manifest_) {
            check_mods();
            open_content();
            check_fonts();
            check_pictures();
            check_clusters();
            check_game_files();
            check_cues();
            check_front_end();
            check_layout_names();
            check_dialogs();
            if (found_.empty())
                check_start();
        }
        return finish();
    }

private:
    fs::path dir_;
    std::vector<problem> found_;
    std::vector<std::string> names_; ///< every file of the pack, as a path in it
    std::set<std::string> lfs_;      ///< those that are Git LFS pointers, normalised
    vfs::vfs files_;
    std::optional<gp::pack_manifest> manifest_;
    std::unique_ptr<games::supply::content_source> lazy_;  ///< reads what is asked for
    std::unique_ptr<games::supply::content_source> whole_; ///< with every record read, if they are
    std::optional<audio::cue_map> cues_;
    std::optional<content::font> body_;
    std::set<int> cluster_numbers_;

    /// Notes a problem.
    void add(std::string file, std::string place, std::string what) {
        found_.push_back({std::move(file), std::move(place), std::move(what)});
    }

    /// Notes what a reader said is wrong. A reader names its file and the place in it, often as
    /// `file place: what`; `file` is the file it read when it names none.
    void add_error(const std::string& file, const core::error& error) {
        std::string at = file, place, what = error.message;
        const auto colon = what.find(": ");
        if (colon != std::string::npos) {
            const std::string head = what.substr(0, colon);
            const auto space = head.find(' ');
            const std::string word = head.substr(0, space);
            if (looks_like_file(word) && word.find(' ') == std::string::npos) {
                at = word;
                if (space != std::string::npos)
                    place = head.substr(space + 1);
                what = what.substr(colon + 2);
            }
        }
        if (place.empty()) {
            const auto inner = what.find(": ");
            if (inner != std::string::npos) {
                place = what.substr(0, inner);
                what = what.substr(inner + 2);
            } else {
                place = "(file)";
            }
        }
        add(at, place, what);
    }

    /// Whether the pack has a file at `path`.
    bool has(const std::string& path) const { return files_.exists(path); }

    /// The pack's files directly in `folder` whose names end as `ending` does.
    std::vector<std::string> in_folder(const std::string& folder, std::string_view ending) const {
        std::vector<std::string> out;
        for (const auto& name : names_)
            if (name.starts_with(folder + "/") &&
                name.find('/', folder.size() + 1) == std::string::npos && name.ends_with(ending))
                out.push_back(name);
        return out;
    }

    /// The part of `path` between its folder and its extension.
    static std::string stem_of(const std::string& path) { return fs::path(path).stem().string(); }

    /// Lists the pack's files and finds those that are LFS pointers.
    void list_files() {
        std::error_code error;
        for (fs::recursive_directory_iterator
                 it(dir_, fs::directory_options::skip_permission_denied, error),
             end;
             !error && it != end; it.increment(error)) {
            std::error_code ignored;
            if (!it->is_regular_file(ignored))
                continue;
            const std::string name = fs::relative(it->path(), dir_, ignored).generic_string();
            names_.push_back(name);
            if (it->file_size(ignored) <= 1024) {
                const auto text = read_text(it->path());
                if (text && text->starts_with(lfs_first_line)) {
                    lfs_.insert(vfs::normalise_path(name));
                    add(name, "(file)", "LFS pointer, not the file");
                }
            }
        }
        std::ranges::sort(names_);
    }

    /// Mounts the pack's files for the readers.
    void mount() {
        auto source = vfs::directory_source::open(dir_);
        if (source)
            files_.mount("pack", std::move(*source));
    }

    /// Reads `game.toml`.
    void check_manifest() {
        const auto modules = games::pack_module_names();
        auto manifest = gp::read_manifest(files_, modules);
        if (!manifest) {
            add_error(std::string(gp::manifest_file), manifest.error());
            return;
        }
        manifest_ = std::move(*manifest);
    }

    /// The game's own script and bundled mods.
    void check_mods() {
        if (auto script = gp::own_script_mod(dir_, *manifest_); !script)
            add_error("game.toml", script.error());
        auto dirs = gp::bundled_mod_dirs(dir_, *manifest_);
        if (!dirs) {
            add_error("game.toml", dirs.error());
            return;
        }
        std::set<std::string> ids{manifest_->id};
        for (std::size_t i = 0; i < dirs->size(); ++i) {
            const std::string where = manifest_->bundled_mods[i] + "/mod.toml";
            const auto text = read_text((*dirs)[i] / "mod.toml");
            if (!text) {
                add(where, "(file)", "cannot be read");
                continue;
            }
            const auto mod = ext::parse_manifest(*text);
            if (!mod) {
                add_error(where, mod.error());
                continue;
            }
            if (!ids.insert(mod->id).second)
                add(where, "id",
                    "'" + mod->id + "' is the id of the pack or of another of its mods");
        }
    }

    /// Starts the game as the launcher does, which finds what no check above looks for (the saves
    /// go to a folder that is made for this and removed).
    void check_start() {
        std::error_code error;
        const fs::path saves =
            fs::temp_directory_path(error) /
            ("starspeed-pack-check-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        auto loaded = gp::load_pack(files_, *manifest_, saves);
        fs::remove_all(saves, error);
        if (!loaded)
            add_error("(pack)", loaded.error());
    }

    /// Opens the pack's content two ways: the whole of it as the game reads it, and one file at a
    /// time (so that a file after the first that is wrong is still looked at).
    void open_content() {
        // (How many items the game has, for the trading page's record; what is wrong with its
        // numbers or its list is told by starting the game.)
        // (When the numbers or the list cannot be read, how many items there are is not known: the
        // trading page's record is then not read, so that it is not judged by the originals' 23.)
        games::hooks::game_data data;
        const bool numbers_read = static_cast<bool>(gp::read_pack_numbers(files_, data));
        // (A list of items that could not be read gives no item to check the trading page against.)
        if (numbers_read) {
            lazy_ = gp::open_pack_content(files_, data.items);
        } else {
            lazy_ = gp::open_pack_content(files_, std::size_t{0});
        }
        auto whole = numbers_read ? gp::read_pack_content(files_, data.items, data.ship_layout)
                                  : gp::read_pack_content(files_, std::size_t{0});
        if (!whole)
            add_error("(pack)", whole.error());
        else
            whole_ = std::move(*whole);
        if (!has("fonts/body.json")) {
            add("fonts/body.json", "(file)",
                "the pack has no 'body' font, which all the game's words are drawn in");
        } else if (auto fonts = lazy_->fonts("body"); fonts) {
            // (The game takes its message font from the first of the list and its body font from
            // the second, which is the one its menus and sequences are drawn in.)
            if (fonts->size() < 2)
                add("fonts/body.json", "(file)",
                    "the 'body' font must list two fonts: the first for messages, the second for "
                    "the game's words");
            else
                body_ = std::move((*fonts)[1]);
        }
    }

    /// The content to ask what the game would make of the pack: the whole if it read, else what can
    /// be read one file at a time.
    const games::supply::content_source& content() const { return whole_ ? *whole_ : *lazy_; }

    /// Every font's file, read as the game reads it.
    void check_fonts() {
        for (const auto& path : in_folder("fonts", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            if (auto fonts = lazy_->fonts(stem_of(path)); !fonts)
                add_error(path, fonts.error());
        }
    }

    /// Every picture decodes.
    void check_pictures() {
        for (const auto& path : in_folder("pictures", ".png")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto bytes = files_.read(path);
            if (!bytes) {
                add(path, "(file)", bytes.error().message);
                continue;
            }
            if (const auto image = formats::decode_png(*bytes); !image)
                add(path, "(file)", image.error().message);
        }
    }

    /// Every cluster reads, and names the species the pack has.
    void check_clusters() {
        for (const auto& path : in_folder("clusters", ".json")) {
            const std::string stem = stem_of(path);
            const bool number =
                !stem.empty() && stem.size() < 6 &&
                std::ranges::all_of(
                    stem, [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
            if (!number) {
                add(path, "(file)", "a cluster's file is named by its number (clusters/1.json)");
                continue;
            }
            const int n = std::stoi(stem);
            cluster_numbers_.insert(n);
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster)
                continue;
            if (!*cluster) {
                add_error(path, cluster->error());
                continue;
            }
            // (A pack that gives its species' symbols has that many species.)
            const auto& symbols = content().names().symbols;
            for (std::size_t i = 0; i < (*cluster)->systems.size() && !symbols.empty(); ++i) {
                const auto& system = (*cluster)->systems[i];
                if (system.species >= symbols.size())
                    add(path, "system " + std::to_string(i) + " ('" + system.name + "')",
                        "species " + std::to_string(system.species) + " is not one of the pack's " +
                            std::to_string(symbols.size()) +
                            " (content/world_names.json lists them in 'symbols')");
            }
        }
        if (cluster_numbers_.empty())
            add("clusters/1.json", "(file)",
                "the pack has no cluster, and a game needs one to start");
    }

    /// The game's own data files (`species.json`, `clusters.json`, `encounters.json`, `prices.json`,
    /// `talk_prices.json`, `game.json`) of a pack on the pack module, read as the launcher reads
    /// them, and the game's modules loaded over them (which finds a name the data gives that
    /// nothing in the program answers to). A pack on a module of the program has the data that
    /// module ships; its copies of these files are not read, so they are not judged.
    void check_game_files() {
        if (gp::module_of(*manifest_) != std::string(games::pack::pack_module_id))
            return;
        const auto given = [&](std::string_view file) { return has(std::string(file)); };
        const bool any = given("species.json") || given("clusters.json") ||
                         given("encounters.json") || given("prices.json") ||
                         given("talk_prices.json") || given("game.json");
        if (!any)
            return;
        const auto host = games::host::game_host::open_pack(files_, gp::module_of(*manifest_));
        auto& data = host->data_to_set();
        // (The same steps, in the same order, as the launcher takes before its modules load.)
        std::vector<std::string> warnings;
        const auto step = [&](const core::result<void>& done) {
            if (!done)
                add_error("(pack)", done.error());
            return static_cast<bool>(done);
        };
        if (!step(gp::apply_pack_options(data, *manifest_)) ||
            !step(gp::read_pack_cues(files_, data, warnings)) ||
            !step(gp::read_pack_numbers(files_, data)) ||
            !step(gp::read_pack_species_fields(files_, data)) ||
            !step(gp::read_pack_systems(files_, data)) ||
            !step(gp::read_pack_game_data(files_, data, *manifest_)) ||
            !step(host->load_modules(games::builtin_modules())))
            return;
        // Every species a cluster's system names is one the game has (0 is no one, 1 the player's people).
        const auto& known = host->data();
        if (known.species_list.empty())
            return;
        for (const int n : cluster_numbers_) {
            if (lfs_.contains(vfs::normalise_path("clusters/" + std::to_string(n) + ".json")))
                continue;
            const auto cluster = lazy_->cluster(n);
            if (!cluster || !*cluster)
                continue;
            for (std::size_t i = 0; i < (*cluster)->systems.size(); ++i) {
                const auto& system = (*cluster)->systems[i];
                const int number = static_cast<int>(system.species);
                if (number > 1 && !known.traits(number))
                    add("clusters/" + std::to_string(n) + ".json",
                        "system " + std::to_string(i) + " ('" + system.name + "')",
                        "species " + std::to_string(number) +
                            " is not one of the species of species.json (0 is no one, 1 is the player's people)");
            }
        }
    }

    /// A recording, MIDI file or SoundFont a cue names is a file of the pack.
    void need_sound_file(const std::string& cue, const std::string& file) {
        if (!has(file))
            add("cues.json", "cue '" + cue + "'", "there is no file '" + file + "'");
    }

    /// `cues.json`: it reads, and the files it names are there.
    void check_cues() {
        const std::string path(gp::cues_file);
        if (!has(path) || lfs_.contains(path))
            return;
        const auto text = read_text(dir_ / path);
        if (!text) {
            add(path, "(file)", "cannot be read");
            return;
        }
        auto cues = audio::cue_map::parse(*text);
        if (!cues) {
            add_error(path, cues.error());
            return;
        }
        for (const auto& name : cues->names()) {
            const auto* const cue = cues->find(name);
            for (const auto& source : cue->sources) {
                if (const auto* r = std::get_if<audio::recording_source>(&source))
                    need_sound_file(name, r->file);
                else if (const auto* m = std::get_if<audio::midi_source>(&source))
                    need_sound_file(name, m->file);
            }
        }
        if (!cues->soundfont().empty() && !has(cues->soundfont()))
            add(path, "soundfont", "there is no file '" + cues->soundfont() + "'");
        cues_ = std::move(*cues);
    }

    /// The width of `text` in the body font, in units.
    int width_of(const std::string& text) const { return render::raster::text_width(*body_, text); }

    /// Notes words that stand out of their page: `x` is where they are put against, as `place`
    /// says.
    void check_in_space(const std::string& file, const std::string& where, const std::string& words,
                        int x, games::sequence::align place, int space) {
        if (!body_ || words.empty())
            return;
        const int w = width_of(words);
        const int left = place == games::sequence::align::left     ? x
                         : place == games::sequence::align::centre ? x - w / 2
                                                                   : x - w;
        if (left < 0 || left + w > space)
            add(file, where,
                "the words '" + words + "' are " + std::to_string(w) +
                    " units wide in the 'body' font and stand out of the page (" +
                    std::to_string(space) + " units across)");
    }

    /// A picture the menus or a sequence show is there.
    void need_picture(const std::string& file, const std::string& where, const std::string& name) {
        if (!has("pictures/" + name + ".png"))
            add(file, where, "there is no picture '" + name + "' (pictures/" + name + ".png)");
    }

    /// The menus, the sequences, and what they name.
    void check_front_end() {
        const std::string menus_path(gp::menus_file);
        if (has(menus_path) && !lfs_.contains(menus_path)) {
            if (const auto text = read_text(dir_ / menus_path)) {
                if (auto menus = games::sequence::read_menus(*text, menus_path); !menus) {
                    add_error(menus_path, menus.error());
                } else {
                    check_menus(menus_path, *menus);
                }
            }
            read_front_files();
        }
        for (const auto& path : in_folder("sequences", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            auto sequence = games::sequence::read_sequence(*text, path);
            if (!sequence) {
                add_error(path, sequence.error());
                continue;
            }
            check_sequence(path, *sequence);
        }
    }

    /// What reading the front end as the game starts it finds (names of pages, sequences and
    /// screens).
    void read_front_files() {
        std::vector<std::string> screens;
        for (const auto name : gp::screens_with_rules())
            if (gp::opens_from_a_menu(name) && gp::content_makes(content(), name))
                screens.emplace_back(name);
        const auto pictures = [this](std::string_view name) { return content().picture(name); };
        auto front = gp::read_front_files(files_, pictures, screens,
                                          gp::content_draws_window_pages(content()));
        if (!front)
            add_error("menus.json", front.error());
    }

    /// The pictures, clusters and words of the menus.
    void check_menus(const std::string& file, const games::sequence::menus& menus) {
        for (const auto& [name, page] : menus.pages) {
            const std::string at = "page '" + name + "'";
            if (!page.background.empty())
                need_picture(file, at, page.background);
            for (std::size_t i = 0; i < page.words.size(); ++i)
                check_in_space(file, at + ", words " + std::to_string(i + 1), page.words[i].words,
                               page.words[i].x, page.words[i].place, page.space.width);
            for (std::size_t i = 0; i < page.choices.size(); ++i) {
                const auto& choice = page.choices[i];
                const std::string line = at + ", choice " + std::to_string(i + 1);
                if (choice.what == games::sequence::menu_choice::action::new_game &&
                    !cluster_numbers_.contains(choice.cluster))
                    add(file, line,
                        "starts a game in cluster " + std::to_string(choice.cluster) +
                            ", and there is no clusters/" + std::to_string(choice.cluster) +
                            ".json");
                if (body_ && width_of(choice.label) > page.width)
                    add(file, line,
                        "the label '" + choice.label + "' is " +
                            std::to_string(width_of(choice.label)) +
                            " units wide in the 'body' font, and the line is " +
                            std::to_string(page.width));
            }
        }
    }

    /// The pictures, sounds and words of a sequence.
    void check_sequence(const std::string& file, const games::sequence::sequence& sequence) {
        using kind = games::sequence::step::kind;
        for (std::size_t i = 0; i < sequence.steps.size(); ++i) {
            const auto& step = sequence.steps[i];
            const std::string at = "step " + std::to_string(i + 1);
            if (step.what == kind::picture)
                need_picture(file, at, step.name);
            else if (step.what == kind::text)
                check_in_space(file, at, step.name, step.x, step.place, sequence.space.width);
            else if (step.what == kind::sound && (!cues_ || !cues_->find(step.name)))
                add(file, at,
                    "the sound '" + step.name + "' is not a cue of " +
                        (cues_ ? "cues.json" : "the pack (it has no usable cues.json)"));
        }
    }

    /// Notes a layout's name of a picture that is not there.
    void layout_picture(const std::string& file, const std::string& place, const json& in,
                        const char* key) {
        if (in.is_object() && in.contains(key) && in.at(key).is_string())
            need_picture(file, place + " '" + key + "'", in.at(key).get<std::string>());
    }

    /// Notes a layout's name of a font that is not there.
    void layout_font(const std::string& file, const std::string& place, const std::string& name) {
        if (!has("fonts/" + name + ".json"))
            add(file, place, "there is no font '" + name + "' (fonts/" + name + ".json)");
    }

    /// The pictures and fonts the layouts name are the pack's.
    void check_layout_names() {
        const auto read = [&](const std::string& path) -> std::optional<json> {
            if (!has(path) || lfs_.contains(path))
                return std::nullopt;
            const auto text = read_text(dir_ / path);
            if (!text)
                return std::nullopt;
            auto in = json::parse(*text, nullptr, false);
            if (in.is_discarded() || !in.is_object())
                return std::nullopt; // (the game's own reader has told of it)
            return in;
        };
        if (const auto in = read("layouts/engine_room.json")) {
            if (in->contains("pictures"))
                for (const char* key : {"backdrop", "sheet_a", "sheet_b", "fans"})
                    layout_picture("layouts/engine_room.json", "pictures", in->at("pictures"), key);
            if (in->contains("font") && in->at("font").is_object() &&
                in->at("font").contains("name") && in->at("font").at("name").is_string())
                layout_font("layouts/engine_room.json", "font",
                            in->at("font").at("name").get<std::string>());
        }
        if (const auto in = read("layouts/trade.json")) {
            if (in->contains("pictures"))
                for (const char* key : {"sheet", "backdrop"})
                    layout_picture("layouts/trade.json", "pictures", in->at("pictures"), key);
            if (in->contains("fonts") && in->at("fonts").is_object())
                for (const char* key : {"labels", "buttons"}) {
                    const auto& fonts = in->at("fonts");
                    if (fonts.contains(key) && fonts.at(key).is_object() &&
                        fonts.at(key).contains("name") && fonts.at(key).at("name").is_string())
                        layout_font("layouts/trade.json", std::string("fonts '") + key + "'",
                                    fonts.at(key).at("name").get<std::string>());
                }
        }
        if (const auto in = read("layouts/window_pages.json")) {
            if (in->contains("backdrop") && in->at("backdrop").is_string()) {
                const auto name = in->at("backdrop").get<std::string>();
                if (name != "cockpit" && !name.empty())
                    need_picture("layouts/window_pages.json", "'backdrop'", name);
            }
        }
        if (const auto in = read("layouts/ending.json"))
            if (in->contains("fonts") && in->at("fonts").is_string())
                layout_font("layouts/ending.json", "'fonts'", in->at("fonts").get<std::string>());
    }

    /// The conversations in `dialog/`: each reads, every part of it can be reached, and every
    /// choice leads somewhere.
    void check_dialogs() {
        for (const auto& path : in_folder("dialog", ".json")) {
            if (lfs_.contains(vfs::normalise_path(path)))
                continue;
            const auto text = read_text(dir_ / path);
            if (!text)
                continue;
            const auto in = json::parse(*text, nullptr, false);
            if (!in.is_discarded() && in.is_array()) {
                check_conversation_index(path, in);
                continue;
            }
            if (in.is_discarded() || !in.is_object()) {
                add(path, "(file)", "is not a JSON object");
                continue;
            }
            if (in.contains("states"))
                check_conversation(path, in);
            else
                check_graph(path, in);
        }
    }

    /// The index of the conversations a game's `[program] conversations` names: a list of entries,
    /// each an object whose `graph` is a conversation of this folder.
    void check_conversation_index(const std::string& path, const json& in) {
        for (std::size_t i = 0; i < in.size(); ++i) {
            const std::string place = "entry " + std::to_string(i);
            if (!in[i].is_object()) {
                add(path, place, "is not an object");
                continue;
            }
            const auto graph = in[i].find("graph");
            if (graph == in[i].end() || !graph->is_string()) {
                add(path, place, "'graph' must be the name of a conversation of this folder");
                continue;
            }
            if (!std::filesystem::exists(dir_ / "dialog" / (graph->get<std::string>() + ".json")))
                add(path, place,
                    "'graph' names dialog/" + graph->get<std::string>() +
                        ".json, which is not there");
        }
    }

    /// A conversation graph (`start`, `nodes`).
    void check_graph(const std::string& path, const json& in) {
        const auto parsed = games::dialog::parse_graph(in);
        if (!parsed) {
            add_error(path, parsed.error());
            return;
        }
        std::set<std::string> reached;
        std::vector<std::string> pending{parsed->start};
        while (!pending.empty()) {
            const auto id = pending.back();
            pending.pop_back();
            if (!reached.insert(id).second)
                continue;
            const auto* const node = parsed->find(id);
            if (!node)
                continue;
            if (!node->next.empty())
                pending.push_back(node->next);
            for (const auto& choice : node->choices)
                if (!choice.target.empty())
                    pending.push_back(choice.target);
        }
        for (const auto& [id, node] : parsed->nodes) {
            if (!reached.contains(id))
                add(path, "node '" + id + "'",
                    "cannot be reached from the start node '" + parsed->start + "'");
            for (std::size_t i = 0; i < node.choices.size(); ++i)
                if (node.choices[i].target.empty())
                    add(path, "node '" + id + "', choice " + std::to_string(i + 1),
                        "has no target (a choice leads to a node; a node with no choices ends the "
                        "talk)");
        }
    }

    /// A conversation of states (`start` rules, `states`).
    void check_conversation(const std::string& path, const json& in) {
        const auto parsed = games::dialog::parse_conversation(in);
        if (!parsed) {
            add_error(path, parsed.error());
            return;
        }
        const auto& conversation = *parsed;
        const auto is_state = [&](const std::string& target) {
            return !target.empty() && target.front() != '$';
        };
        std::set<std::string> reached;
        std::vector<std::string> pending;
        for (const auto& rule : conversation.start)
            pending.push_back(rule.state);
        while (!pending.empty()) {
            const auto id = pending.back();
            pending.pop_back();
            if (!reached.insert(id).second)
                continue;
            const auto* const state = conversation.find(id);
            if (!state)
                continue;
            const auto go = [&](const std::string& target) {
                if (is_state(target))
                    pending.push_back(target);
            };
            for (const auto& branch : state->branches)
                go(branch.target);
            for (const auto& choice : state->choices)
                go(choice.target);
            for (const auto& line : state->list)
                go(line.choice.target);
            go(state->continue_to);
        }
        for (const auto& [id, state] : conversation.states) {
            if (!reached.contains(id))
                add(path, "state '" + id + "'", "cannot be reached from the start rules");
            const auto check = [&](const std::string& target, const std::string& at) {
                if (is_state(target) && !conversation.find(target))
                    add(path, "state '" + id + "'",
                        at + " leads to '" + target + "', which is not a state");
            };
            for (std::size_t i = 0; i < state.choices.size(); ++i)
                check(state.choices[i].target, "choice " + std::to_string(i + 1));
        }
    }

    /// The problems, once each, in the order they were found; those of a file that is an LFS
    /// pointer are only that.
    std::vector<problem> finish() {
        std::vector<problem> out;
        for (const auto& p : found_) {
            if (lfs_.contains(vfs::normalise_path(p.file)) && p.what != "LFS pointer, not the file")
                continue;
            if (std::ranges::find(out, p) == out.end())
                out.push_back(p);
        }
        return out;
    }
};

} // namespace

std::vector<problem> check_pack(const fs::path& dir) {
    return checker(dir).run();
}

} // namespace starspeed::tools::pack
