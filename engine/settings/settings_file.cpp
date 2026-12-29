#include "settings/settings_file.h"

#include "core/words.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <system_error>
#include <toml++/toml.hpp>

namespace starspeed::settings {

using core::errc;
using core::fail;
namespace fs = std::filesystem;

std::filesystem::path default_data_dir() {
    if (const char* xdg = std::getenv("XDG_DATA_HOME"))
        return fs::path(xdg) / "starspeed";
    if (const char* home = std::getenv("HOME"))
        return fs::path(home) / ".local" / "share" / "starspeed";
    if (const char* appdata = std::getenv("APPDATA"))
        return fs::path(appdata) / "starspeed";
    return fs::path("saves");
}

namespace {

/// Where in `text` a position the parser names is (lines and columns count from 1, columns in
/// characters).
std::size_t offset_of(std::string_view text, const toml::source_position& at) {
    std::size_t i = 0;
    if (text.starts_with("\xEF\xBB\xBF"))
        i = 3;
    for (auto line = at.line; line > 1 && i < text.size(); ++i)
        if (text[i] == '\n')
            --line;
    for (auto column = at.column; column > 1 && i < text.size(); --column) {
        ++i;
        while (i < text.size() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80)
            ++i;
    }
    return i;
}

template <class T> std::string written(const T& value) {
    std::ostringstream out;
    out << toml::value<T>{value};
    return out.str();
}

std::string written(const std::vector<std::string>& list) {
    std::string out = "[";
    for (const auto& item : list)
        out += (out.size() > 1 ? ", " : "") + written<std::string>(item);
    return out + "]";
}

/// The key of an action's binding in the table or tables it may be spread over: its table and its
/// key there.
struct place {
    const toml::table* in = nullptr;
    const toml::key* key = nullptr;
    const toml::node* value = nullptr;
};

place find_binding(const toml::table& table, const std::string& prefix, const std::string& action) {
    for (const auto& [key, node] : table) {
        const std::string name = prefix + std::string(key.str());
        if (const auto* inner = node.as_table()) {
            if (const auto found = find_binding(*inner, name + ".", action); found.value)
                return found;
        } else if (name == action)
            return {&table, &key, &node};
    }
    return {};
}

core::result<toml::table> parsed(std::string_view text) {
    try {
        return toml::parse(text);
    } catch (const toml::parse_error& e) {
        return fail(errc::bad_format,
                    core::tr("settings_file.settings", {std::string(e.description())}));
    }
}

/// Adds `line` (a key and its value) to `[section]`: under its heading, or with a new heading at
/// the end; if the section is there only by other means, as a dotted key ahead of all headings.
void add_line(std::string& text, std::string_view section, const std::string& line) {
    const std::string heading = "[" + std::string(section) + "]";
    for (std::size_t at = 0; at < text.size();) {
        const auto end = std::min(text.find('\n', at), text.size());
        std::string_view row(text.data() + at, end - at);
        while (!row.empty() && (row.front() == ' ' || row.front() == '\t'))
            row.remove_prefix(1);
        if (row.starts_with(heading)) {
            if (end == text.size())
                text += '\n';
            text.insert(std::min(end + 1, text.size()), line + "\n");
            return;
        }
        at = end + 1;
    }
    const auto table = parsed(text);
    if (table && table->contains(section)) {
        text.insert(0, std::string(section) + "." + line + "\n");
        return;
    }
    if (!text.empty() && text.back() != '\n')
        text += '\n';
    if (!text.empty())
        text += '\n';
    text += heading + "\n" + line + "\n";
}

core::result<void> set_value(std::string& text, std::string_view section, std::string_view key,
                             const std::string& value) {
    const auto table = parsed(text);
    if (!table)
        return std::unexpected(table.error());
    if (const auto* in = (*table)[section].as_table())
        if (const auto* node = in->get(key)) {
            const auto from = offset_of(text, node->source().begin),
                       to = offset_of(text, node->source().end);
            text.replace(from, to - from, value);
            return {};
        }
    add_line(text, section, std::string(key) + " = " + value);
    return {};
}

core::result<void> set_binding(std::string& text, const std::string& action,
                               const std::optional<std::vector<std::string>>& codes) {
    const auto table = parsed(text);
    if (!table)
        return std::unexpected(table.error());
    place at;
    if (const auto* bindings = (*table)["bindings"].as_table())
        at = find_binding(*bindings, "", action);
    if (!at.value) {
        if (codes)
            add_line(text, "bindings", written<std::string>(action) + " = " + written(*codes));
        return {};
    }
    const auto from = offset_of(text, at.value->source().begin),
               to = offset_of(text, at.value->source().end);
    if (codes) {
        text.replace(from, to - from, written(*codes));
        return {};
    }
    // The whole line (or lines) goes, if nothing but a comment shares it.
    auto start = offset_of(text, at.key->source().begin);
    while (start > 0 && (text[start - 1] == ' ' || text[start - 1] == '\t'))
        --start;
    auto end = std::min(text.find('\n', to), text.size());
    const auto rest = text.find_first_not_of(" \t\r", to);
    if ((start > 0 && text[start - 1] != '\n') || (rest < end && text[rest] != '#'))
        return fail(errc::invalid,
                    core::tr("settings_file.settings_binding_cannot_taken_out", {action}));
    text.erase(start, std::min(end + 1, text.size()) - start);
    return {};
}

} // namespace

fs::path default_settings_file() {
    fs::path folder;
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        folder = xdg;
    else if (const char* home = std::getenv("HOME"); home && *home)
        folder = fs::path(home) / ".config";
    else if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata)
        folder = appdata;
    else
        return {};
    return folder / "starspeed" / "settings.toml";
}

core::result<std::string> edit_settings(std::string_view old_text, const settings& before,
                                        const settings& after) {
    if (auto old = parse_settings(old_text); !old)
        return std::unexpected(old.error());
    std::string text(old_text);
    core::result<void> r;
    // (Each change is checked afterwards, so that nothing is written that does not read back as
    // meant.)
    struct change {
        std::string_view section, key;
        std::string value;
    };
    std::vector<change> changes;
    const auto compare = [&](std::string_view section, std::string_view key, const auto& was,
                             const auto& is) {
        if (was != is)
            changes.push_back({section, key, written(is)});
    };
    const auto wide = [](int v) { return static_cast<std::int64_t>(v); };
    compare("video", "scale", wide(before.video.scale), wide(after.video.scale));
    compare("video", "window_percent", wide(before.video.window_percent),
            wide(after.video.window_percent));
    compare("video", "fullscreen", before.video.fullscreen, after.video.fullscreen);
    compare("video", "vsync", before.video.vsync, after.video.vsync);
    compare("video", "interpolation", before.video.interpolation, after.video.interpolation);
    compare("video", "detail", wide(before.video.detail), wide(after.video.detail));
    compare("video", "field_of_view", wide(before.video.field_of_view),
            wide(after.video.field_of_view));
    compare("video", "hit_effects", before.video.hit_effects, after.video.hit_effects);
    compare("video", "view_label", before.video.view_label, after.video.view_label);
    compare("video", "cinematic", cinematic_word(before.video.cinematic),
            cinematic_word(after.video.cinematic));
    compare("video", "cinematic_auto", before.video.cinematic_auto, after.video.cinematic_auto);
    compare("video", "free_camera", before.video.free_camera, after.video.free_camera);
    compare("video", "talks_as_menus", before.video.talks_as_menus, after.video.talks_as_menus);
    compare("video", "star_map_turns", before.video.star_map_turns, after.video.star_map_turns);
    compare("video", "renderer", renderer_word(before.video.renderer),
            renderer_word(after.video.renderer));
    compare("video", "scaling", scaling_word(before.video.scaling),
            scaling_word(after.video.scaling));
    compare("video", "correct_aspect", before.video.correct_aspect, after.video.correct_aspect);
    compare("video", "gpu_models", before.video.gpu_models, after.video.gpu_models);
    compare("video", "antialias", wide(before.video.antialias), wide(after.video.antialias));
    compare("video", "lights", lights_word(before.video.lights), lights_word(after.video.lights));
    compare("video", "surface_detail", surface_detail_word(before.video.surface_detail),
            surface_detail_word(after.video.surface_detail));
    compare("video", "glass", surface_detail_word(before.video.glass),
            surface_detail_word(after.video.glass));
    compare("audio", "volume", before.audio.volume, after.audio.volume);
    compare("audio", "music", before.audio.music, after.audio.music);
    compare("audio", "effects", before.audio.effects, after.audio.effects);
    compare("audio", "sound", before.audio.sound, after.audio.sound);
    compare("audio", "device", before.audio.device, after.audio.device);
    compare("audio", "mt32_roms", before.audio.mt32_roms, after.audio.mt32_roms);
    compare("simulation", "tick_rate", wide(before.simulation.tick_rate),
            wide(after.simulation.tick_rate));
    compare("controls", "flight", before.controls.flight, after.controls.flight);
    compare("controls", "mouse_speed", before.controls.mouse_speed, after.controls.mouse_speed);
    compare("controls", "airplane", before.controls.airplane, after.controls.airplane);
    for (const auto& c : changes)
        if (!(r = set_value(text, c.section, c.key, c.value)))
            return std::unexpected(r.error());
    const auto &was = before.binding_overrides.all(), &is = after.binding_overrides.all();
    for (const auto& [action, codes] : is)
        if (const auto old = was.find(action); old == was.end() || old->second != codes)
            if (!(r = set_binding(text, action, codes)))
                return std::unexpected(r.error());
    for (const auto& [action, codes] : was)
        if (!is.contains(action))
            if (!(r = set_binding(text, action, std::nullopt)))
                return std::unexpected(r.error());

    const auto now = parse_settings(text);
    if (!now)
        return std::unexpected(now.error());
    for (const auto& [action, codes] : is)
        if (was.find(action) == was.end() || was.at(action) != codes)
            if (!now->binding_overrides.all().contains(action) ||
                now->binding_overrides.codes(action) != codes)
                return fail(errc::invalid,
                            core::tr("settings_file.settings_binding_could_not_written", {action}));
    for (const auto& [action, codes] : was)
        if (!is.contains(action) && now->binding_overrides.all().contains(action))
            return fail(errc::invalid,
                        core::tr("settings_file.settings_binding_could_not_taken", {action}));
    return text;
}

core::result<void> save_settings(const fs::path& file, const settings& before,
                                 const settings& after) {
    std::error_code ec;
    // (A file that is a link stays one: what it leads to is rewritten.)
    fs::path target = file;
    if (const auto real = fs::canonical(file, ec); !ec)
        target = real;
    std::string text;
    if (fs::exists(target, ec)) {
        std::ifstream in(target, std::ios::binary);
        if (!in)
            return fail(errc::io,
                        core::tr("settings_file.settings_cannot_read", {target.string()}));
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const auto next = edit_settings(text, before, after);
    if (!next)
        return std::unexpected(next.error());
    if (*next == text)
        return {};
    if (target.has_parent_path())
        fs::create_directories(target.parent_path(), ec);
    const fs::path temporary = target.string() + ".new";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << *next;
        out.flush();
        if (!out)
            return fail(errc::io,
                        core::tr("settings_file.settings_cannot_write", {temporary.string()}));
    }
    fs::rename(temporary, target, ec);
    if (ec) {
        fs::remove(temporary, ec);
        return fail(errc::io, core::tr("settings_file.settings_cannot_replace", {target.string()}));
    }
    return {};
}

} // namespace starspeed::settings
