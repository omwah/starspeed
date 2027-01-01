#include "pack/sprite_render.h"

#include "core/sha256.h"
#include "core/words.h"
#include "pack/written_together.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <system_error>
#include <toml++/toml.hpp>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
namespace present = games::present;

namespace {

std::unexpected<core::error> refuse(std::string why) {
    return core::fail(core::errc::invalid, std::move(why));
}

/// The shortest text that reads back as the same number.
std::string number(double v) {
    std::array<char, 64> text{};
    const auto end = std::to_chars(text.data(), text.data() + text.size(), v);
    return {text.data(), end.ptr};
}

/// `word` as a shell takes it for one.
std::string one_word(const std::string& word) {
    if (!word.empty() && std::ranges::all_of(word, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                   std::string_view("._-/=,:+").find(c) != std::string_view::npos;
        }))
        return word;
    std::string out = "'";
    for (const char c : word)
        out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

/// What the ledger says of its files: made by what, and of which licence, by their paths.
struct ledger_facts {
    struct file {
        std::string generator, licence;
    };
    std::map<std::string, file> files;
    std::set<std::string> allowed;
    bool has_list = false; ///< `allowed` is given
};

core::result<ledger_facts> facts_of(const ledger_text& ledger) {
    ledger_facts out;
    try {
        const auto table = toml::parse(ledger.second);
        if (const auto* const files = table["file"].as_array())
            for (const auto& item : *files)
                if (const auto* const one = item.as_table())
                    if (const auto path = (*one)["path"].value<std::string>())
                        out.files[*path] = {(*one)["generator"].value_or(std::string()),
                                            (*one)["licence"].value_or(std::string())};
        if (const auto* const allowed = table["ledger"]["allowed"].as_array()) {
            out.has_list = true;
            for (const auto& item : *allowed)
                if (const auto one = item.value<std::string>())
                    out.allowed.insert(*one);
        }
    } catch (const toml::parse_error& e) {
        return refuse(core::tr("sprite_render.ledger_unreadable",
                               {ledger.first, std::string(e.description())}));
    }
    return out;
}

/// An entry of a ledger's text: from where (`[[file]]`, or the comments right above it) to where,
/// and the file it is of.
struct entry_place {
    std::size_t from = 0, to = 0;
    std::string path, generator;
};

std::vector<entry_place> entries_of(std::string_view text) {
    std::vector<entry_place> out;
    bool in = false;
    std::size_t comments = std::string_view::npos; // (where the comments above this line begin)
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find('\n', at), text.size() - 1) + 1;
        const auto line = text.substr(at, end - at);
        const auto first = line.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos) {
            comments = std::string_view::npos;
        } else if (line[first] == '#') {
            if (comments == std::string_view::npos)
                comments = at;
        } else if (line[first] == '[') {
            in = line.substr(first).starts_with("[[file]]");
            if (in)
                out.push_back({comments == std::string_view::npos ? at : comments, end, {}, {}});
            comments = std::string_view::npos;
        } else if (in) {
            out.back().to = end;
            comments = std::string_view::npos;
            const auto value = [&](std::string_view key, std::string& into) {
                const auto words = line.substr(first);
                if (!words.starts_with(key) ||
                    words.find_first_not_of(" \t", key.size()) != words.find('='))
                    return;
                try {
                    into = toml::parse(words)[key].value_or(std::string());
                } catch (const toml::parse_error&) {
                    // (A value over several lines: no path and no name of a tool is one.)
                }
            };
            value("path", out.back().path);
            value("generator", out.back().generator);
        }
        at = end;
    }
    return out;
}

std::string entry_text(const std::string& path, std::string_view bytes,
                       const sprite_origin& origin) {
    std::string out;
    if (!origin.source.empty()) {
        out = "# " + origin.source + "\n";
        std::ranges::replace_if(
            out.begin() + 2, out.end() - 1,
            [](char c) { return static_cast<unsigned char>(c) < 32; }, ' ');
    }
    std::string inputs = toml_string(origin.model);
    for (const auto& one : origin.beside)
        inputs += ", " + toml_string(one);
    const core::byte_view view(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
    return out + "[[file]]\npath = " + toml_string(path) + "\ngenerator = \"" +
           std::string(sprite_renderer) + "\"\ncommand = " + toml_string(origin.command) +
           "\ninputs = [" + inputs + "]\nsha256 = \"" + core::sha256_hex(view) +
           "\"\nlicence = " + toml_string(origin.licence) + "\n";
}

std::string_view text_of(const std::vector<std::uint8_t>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

/// The pack a file lies in: the nearest folder above it with a `game.toml`.
std::optional<fs::path> pack_around(const fs::path& file) {
    std::error_code error;
    const auto whole = fs::absolute(file, error).lexically_normal();
    for (auto folder = whole.parent_path();; folder = folder.parent_path()) {
        if (fs::is_regular_file(folder / "game.toml", error))
            return folder;
        if (folder == folder.parent_path())
            return std::nullopt;
    }
}

/// `path` as a path in `pack`; none where it does not lie in it.
std::optional<std::string> inside(const fs::path& path, const std::optional<fs::path>& pack) {
    if (!pack)
        return std::nullopt;
    const auto in = fs::absolute(path).lexically_normal().lexically_relative(*pack);
    if (in.empty() || *in.begin() == "..")
        return std::nullopt;
    return in.generic_string();
}

/// The ledgers of a pack: its `ASSETS.toml` and those of its folder `ledger/`.
core::result<std::vector<ledger_text>> ledgers_in(const fs::path& pack) {
    std::vector<fs::path> paths;
    std::error_code error;
    if (fs::is_regular_file(pack / "ASSETS.toml", error))
        paths.push_back(pack / "ASSETS.toml");
    std::vector<fs::path> more;
    for (const auto& e : fs::directory_iterator(pack / "ledger", error))
        if (e.path().extension() == ".toml")
            more.push_back(e.path());
    std::ranges::sort(more);
    paths.insert(paths.end(), more.begin(), more.end());
    std::vector<ledger_text> out;
    for (const auto& path : paths) {
        const auto bytes = sprite_file_bytes(path, 64u * 1024 * 1024);
        if (!bytes)
            return std::unexpected(bytes.error());
        out.emplace_back(path.lexically_relative(pack).generic_string(),
                         std::string(text_of(*bytes)));
    }
    return out;
}

} // namespace

bool is_sprite_name(std::string_view name) {
    return !name.empty() && name.size() <= 60 && name.front() != '.' &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '.' || c == '-' || c == '_';
           });
}

core::result<rendered_sprite> render_sprite(const sprite_model& model,
                                            const present::model_sprite_order& order,
                                            const sprite_place& place) {
    auto made = drawn_sprite(model, order);
    if (!made)
        return std::unexpected(made.error());
    auto files = files_of_sprite(made->sheet, place);
    if (!files)
        return std::unexpected(files.error());
    rendered_sprite out;
    out.files = std::move(*files);
    out.frames = static_cast<int>(made->sheet.frames.size());
    out.tags = static_cast<int>(made->sheet.tags.size());
    out.width = made->sheet.frames.front().w, out.height = made->sheet.frames.front().h;
    out.says = std::move(made->says);
    return out;
}

std::string render_command(const std::string& model, const std::string& name,
                           const present::model_sprite_order& order, const std::string& mesh,
                           bool marks) {
    const present::model_sprite_order usual;
    std::string out = std::string(sprite_renderer) + " " + one_word(model);
    const auto add = [&out](const std::string& option, const std::string& value) {
        out += " --" + option + " " + one_word(value);
    };
    if (name != fs::path(model).stem().generic_string())
        add("name", name);
    if (!mesh.empty())
        add("mesh", mesh);
    for (const auto& clip : order.clips) {
        if (clip.clip.empty())
            add("still", clip.tag);
        else
            add(clip.once ? "once" : "clip",
                clip.clip + (clip.tag.empty() || clip.tag == clip.clip ? "" : "=" + clip.tag));
    }
    if (order.ways.size() == 1 && order.ways.front().name.empty()) {
        if (order.ways.front().turn != 0)
            add("turn", number(order.ways.front().turn));
    } else {
        std::string ways;
        for (const auto& way : order.ways)
            ways += (ways.empty() ? "" : ",") + way.name;
        add("ways", ways);
    }
    if (order.down != usual.down)
        add("down", number(order.down));
    if (order.scale)
        add("scale", number(*order.scale));
    else
        add("height", number(order.height));
    add("fps", number(order.frames_a_second));
    if (order.light.round != usual.light.round || order.light.up != usual.light.up)
        add("light", number(order.light.round) + "," + number(order.light.up));
    if (order.light.strength != usual.light.strength)
        add("light-strength", number(order.light.strength));
    if (order.light.everywhere != usual.light.everywhere)
        add("ambient", number(order.light.everywhere));
    if (order.origin_at_feet)
        out += " --feet";
    if (!marks)
        out += " --no-marks";
    return out;
}

std::string sprite_entries(const sprite_origin& origin, const sprite_files& files) {
    return entry_text("sprites/" + origin.name + ".json", files.json, origin) + "\n" +
           entry_text("sprites/" + origin.name + ".png", text_of(files.png), origin);
}

core::result<std::optional<ledger_text>> ledger_with_sprite(const std::vector<ledger_text>& ledgers,
                                                            const sprite_origin& asked,
                                                            const sprite_files& files) {
    if (ledgers.empty())
        return std::nullopt;
    const std::string json = "sprites/" + asked.name + ".json",
                      png = "sprites/" + asked.name + ".png";
    std::vector<ledger_facts> facts;
    for (const auto& one : ledgers) {
        auto read = facts_of(one);
        if (!read)
            return std::unexpected(read.error());
        facts.push_back(std::move(*read));
    }
    // (The ledger that has the sprite already, else the one that has sprites, or the model.)
    const auto that_has = [&](auto&& has) {
        for (std::size_t i = 0; i < facts.size(); ++i)
            if (std::ranges::any_of(facts[i].files, [&](const auto& f) { return has(f.first); }))
                return std::optional(i);
        return std::optional<std::size_t>();
    };
    auto chosen = that_has([&](const std::string& path) { return path == json || path == png; });
    if (!chosen)
        chosen = that_has([](const std::string& path) { return path.starts_with("sprites/"); });
    const auto of_model = that_has([&](const std::string& path) { return path == asked.model; });
    if (!chosen)
        chosen = of_model.value_or(0);

    sprite_origin origin = asked;
    if (origin.licence.empty() && origin.in_pack && of_model)
        origin.licence = facts[*of_model].files.at(origin.model).licence;
    if (asked.licence.empty() && !origin.licence.empty())
        for (const auto& path : origin.beside)
            for (const auto& one : facts)
                if (const auto at = one.files.find(path); path.ends_with(".glb") &&
                                                          at != one.files.end() &&
                                                          at->second.licence != origin.licence)
                    return refuse(
                        core::tr("sprite_render.clips_of_another_licence",
                                 {path, at->second.licence, origin.model, origin.licence}));
    if (origin.licence.empty())
        return refuse(core::tr("sprite_render.no_licence", {origin.model, ledgers[*chosen].first}));
    if (origin.source.empty() && !(origin.in_pack && of_model))
        return refuse(core::tr("sprite_render.no_source", {origin.model, ledgers[*chosen].first}));
    const auto& allowed = facts[*chosen].allowed;
    if (facts[*chosen].has_list && !allowed.contains(origin.licence)) {
        std::string list;
        for (const auto& one : allowed)
            list += (list.empty() ? "" : ", ") + one;
        return refuse(core::tr("sprite_render.licence_not_allowed",
                               {origin.licence, ledgers[*chosen].first, list}));
    }

    std::string text = ledgers[*chosen].second;
    for (const auto& [path, entry] :
         {std::pair{json, entry_text(json, files.json, origin)},
          std::pair{png, entry_text(png, text_of(files.png), origin)}}) {
        const auto entries = entries_of(text);
        const auto old = std::ranges::find(entries, path, &entry_place::path);
        if (old != entries.end()) {
            text.replace(old->from, old->to - old->from, entry);
            continue;
        }
        const auto next =
            std::ranges::find_if(entries, [&](const entry_place& one) { return one.path > path; });
        if (next != entries.end()) {
            text.insert(next->from, entry + "\n");
        } else {
            if (!text.empty() && !text.ends_with('\n'))
                text += '\n';
            text += (text.empty() || text.ends_with("\n\n") ? "" : "\n") + entry;
        }
    }
    // (A ledger written in another form of TOML is not one to be changed by lines.)
    ledger_text out{ledgers[*chosen].first, std::move(text)};
    const auto again = facts_of(out);
    if (!again || !again->files.contains(json) || !again->files.contains(png) ||
        again->files.at(png).generator != sprite_renderer)
        return refuse(core::tr("sprite_render.ledger_of_another_form",
                               {out.first, sprite_entries(origin, files)}));
    return out;
}

bool made_by_render(const std::vector<ledger_text>& ledgers, const std::string& path) {
    return std::ranges::any_of(ledgers, [&](const ledger_text& one) {
        const auto facts = facts_of(one);
        if (!facts)
            return false;
        const auto found = facts->files.find(path);
        return found != facts->files.end() && found->second.generator == sprite_renderer;
    });
}

std::set<std::string> rendered_in(std::string_view ledger) {
    std::set<std::string> out;
    for (const auto& one : entries_of(ledger))
        if (one.generator == sprite_renderer)
            out.insert(one.path);
    return out;
}

std::string without_files(std::string_view ledger, const std::set<std::string>& files) {
    std::string out(ledger);
    auto entries = entries_of(ledger);
    for (auto one = entries.rbegin(); one != entries.rend(); ++one)
        if (files.contains(one->path))
            out.erase(one->from, one->to - one->from);
    return out;
}

core::result<std::string> render_sprite_files(const fs::path& model,
                                              const sprite_render_options& options) {
    const auto pack = pack_around(model);
    const auto model_inside = inside(model, pack);
    const std::string shown = model_inside.value_or(model.generic_string());
    const std::string name = options.name.empty() ? model.stem().generic_string() : options.name;
    if (!is_sprite_name(name))
        return refuse(core::tr("sprite_render.name_not_plain", {name}));
    if (options.out.empty() && !pack)
        return refuse(core::tr("sprite_render.no_folder", {model.generic_string()}));
    const fs::path folder = options.out.empty() ? *pack / "sprites" : options.out;
    const fs::path json = folder / (name + ".json"), png = folder / (name + ".png");
    // (The pack the sprite goes into keeps its ledger, wherever the model lies.)
    const auto home = pack_around(json);
    const bool in_sprites = inside(json, home) == "sprites/" + name + ".json";
    std::vector<ledger_text> ledgers;
    if (in_sprites) {
        auto read = ledgers_in(*home);
        if (!read)
            return std::unexpected(read.error());
        ledgers = std::move(*read);
    }
    std::error_code error;
    if (fs::exists(folder / (name + ".ase"), error))
        return refuse(core::tr("sprite_render.drawn_in_aseprite",
                               {(folder / (name + ".ase")).generic_string(), name}));
    for (const auto& file : {json, png})
        if (!options.replace && fs::exists(file, error) &&
            !made_by_render(ledgers, "sprites/" + file.filename().generic_string()))
            return refuse(core::tr("sprite_render.there_already", {file.generic_string(), name}));

    model_files pack_files;
    pack_files.read = [&](const std::string& path) {
        return sprite_file_bytes(path == shown ? model : *pack / path, 1024u * 1024 * 1024);
    };
    if (pack)
        for (const auto& e : fs::directory_iterator(*pack / "models", error))
            pack_files.paths.push_back("models/" + e.path().filename().generic_string());
    const auto drawn_from = model_for_sprite(pack_files, shown, options.mesh);
    if (!drawn_from)
        return std::unexpected(drawn_from.error());
    auto order = options.order;
    if (options.marks)
        add_marked_moments(order, *drawn_from);
    const auto made =
        render_sprite(*drawn_from, order,
                      {name, folder, folder, inside(json, home).value_or(json.generic_string()),
                       std::nullopt, true, true, std::nullopt});
    if (!made)
        return std::unexpected(made.error());

    sprite_origin origin;
    origin.name = name;
    origin.in_pack = home && inside(model, home).has_value();
    // (A path on the maker's own machine is of no use to others, and none of their business.)
    origin.model = origin.in_pack ? *inside(model, home) : model.filename().generic_string();
    for (const auto& path : inputs_of(order, *drawn_from))
        if (path != shown)
            origin.beside.push_back(origin.in_pack ? path
                                                   : fs::path(path).filename().generic_string());
    origin.command = render_command(origin.model, name, order, options.mesh, options.marks);
    origin.licence = options.licence;
    origin.source = options.source;
    const auto ledger = ledger_with_sprite(ledgers, origin, made->files);
    if (!ledger)
        return std::unexpected(ledger.error());

    fs::create_directories(folder, error);
    written_together files;
    for (const auto& [path, text] : {std::pair{json, std::string_view(made->files.json)},
                                     std::pair{png, text_of(made->files.png)}})
        if (auto ok = files.add(path, text); !ok)
            return std::unexpected(ok.error());
    if (*ledger)
        if (auto ok = files.add(*home / (*ledger)->first, (*ledger)->second); !ok)
            return std::unexpected(ok.error());
    if (auto ok = files.put(); !ok)
        return std::unexpected(ok.error());

    std::string out =
        core::tr("sprite_render.wrote", {json.generic_string(), png.generic_string(),
                                         std::to_string(made->frames), std::to_string(made->width),
                                         std::to_string(made->height), std::to_string(made->tags)});
    for (const auto& line : made->says)
        out += line + "\n";
    if (*ledger)
        out += core::tr("sprite_render.ledger_written", {(*ledger)->first});
    else if (!origin.licence.empty())
        out += core::tr("sprite_render.no_ledger") + "\n" + sprite_entries(origin, made->files);
    else
        out += core::tr("sprite_render.no_ledger_and_no_licence");
    return out;
}

} // namespace starspeed::tools::pack
