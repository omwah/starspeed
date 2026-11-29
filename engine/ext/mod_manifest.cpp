#include "ext/mod_manifest.h"

#include <cctype>
#include <charconv>
#include <toml++/toml.hpp>

namespace starspeed::ext {

using core::errc;
using core::fail;

namespace {

bool valid_id(std::string_view id) {
    if (id.empty())
        return false;
    for (char c : id) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok)
            return false;
    }
    return true;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
        s.remove_suffix(1);
    return s;
}

/// Reads an optional array of strings.
core::result<std::vector<std::string>> string_list(const toml::table& t, std::string_view key) {
    std::vector<std::string> out;
    const toml::node* node = t.get(key);
    if (!node)
        return out;
    const auto* arr = node->as_array();
    if (!arr)
        return fail(errc::bad_format, std::string(key) + " must be an array of strings");
    for (const auto& item : *arr) {
        const auto* s = item.as_string();
        if (!s)
            return fail(errc::bad_format, std::string(key) + " must contain only strings");
        out.push_back(s->get());
    }
    return out;
}

} // namespace

core::result<version> parse_version(std::string_view text) {
    version v;
    std::uint32_t* parts[] = {&v.major, &v.minor, &v.patch};
    text = trim(text);
    for (int i = 0; i < 3; ++i) {
        const auto dot = text.find('.');
        const auto piece = text.substr(0, dot);
        auto [end, ec] = std::from_chars(piece.data(), piece.data() + piece.size(), *parts[i]);
        if (piece.empty() || ec != std::errc{} || end != piece.data() + piece.size()) {
            return fail(errc::bad_format, "bad version: '" + std::string(text) + "'");
        }
        if (dot == std::string_view::npos)
            return v;
        if (i == 2)
            break;
        text.remove_prefix(dot + 1);
    }
    return fail(errc::bad_format, "bad version (too many parts)");
}

std::string to_string(const version& v) {
    return std::to_string(v.major) + "." + std::to_string(v.minor) + "." + std::to_string(v.patch);
}

core::result<mod_manifest> parse_manifest(std::string_view toml_text) {
    toml::table t;
    try {
        t = toml::parse(toml_text);
    } catch (const toml::parse_error& e) {
        return fail(errc::bad_format, std::string("mod.toml: ") + std::string(e.description()));
    }

    mod_manifest m;
    m.id = t["id"].value_or(std::string{});
    if (!valid_id(m.id)) {
        return fail(errc::bad_format, "mod.toml: 'id' is missing or has characters other than "
                                      "a-z, 0-9, '-' and '_'");
    }
    m.name = t["name"].value_or(m.id);
    m.entry = t["entry"].value_or(std::string{});

    const auto ver = t["version"].value<std::string>();
    if (!ver)
        return fail(errc::bad_format, "mod.toml: 'version' is required (e.g. \"1.0.0\")");
    auto parsed = parse_version(*ver);
    if (!parsed)
        return std::unexpected(parsed.error());
    m.ver = *parsed;

    const auto kind = t["kind"].value<std::string>();
    if (!kind)
        return fail(errc::bad_format, "mod.toml: 'kind' is required");
    if (*kind == "static")
        m.kind = mod_kind::static_module;
    else if (*kind == "data")
        m.kind = mod_kind::data;
    else if (*kind == "lua")
        m.kind = mod_kind::lua;
    else if (*kind == "plugin")
        m.kind = mod_kind::plugin;
    else
        return fail(errc::bad_format, "mod.toml: unknown kind '" + *kind + "'");

    if (const toml::node* node = t.get("api")) {
        const auto api = node->value_exact<std::int64_t>();
        if (!api || *api < 0 || *api > 1'000'000)
            return fail(errc::bad_format, "mod.toml: 'api' must be a whole number, e.g. 1");
        m.api = static_cast<int>(*api);
    }
    if (const toml::node* node = t.get("experimental")) {
        const auto experimental = node->value_exact<bool>();
        if (!experimental)
            return fail(errc::bad_format, "mod.toml: 'experimental' must be true or false");
        m.experimental = *experimental;
    }

    auto deps = string_list(t, "depends");
    if (!deps)
        return std::unexpected(deps.error());
    for (const auto& d : *deps) {
        mod_dependency dep;
        std::string_view spec = trim(d);
        if (const auto ge = spec.find(">="); ge != std::string_view::npos) {
            auto v = parse_version(spec.substr(ge + 2));
            if (!v)
                return std::unexpected(v.error());
            dep.minimum = *v;
            spec = trim(spec.substr(0, ge));
        }
        const bool builtin = names_builtin(spec);
        if (!valid_id(builtin ? spec.substr(spec.find('.') + 1) : spec))
            return fail(errc::bad_format, "mod.toml: bad dependency '" + d + "'");
        if (builtin && trim(d).find(">=") != std::string_view::npos)
            return fail(errc::bad_format, "mod.toml: a built-in module has no version: '" + d + "'");
        dep.id = std::string(spec);
        m.depends.push_back(std::move(dep));
    }

    auto after = string_list(t, "load_after");
    if (!after)
        return std::unexpected(after.error());
    m.load_after = std::move(*after);
    auto conflicts = string_list(t, "conflicts");
    if (!conflicts)
        return std::unexpected(conflicts.error());
    m.conflicts = std::move(*conflicts);
    return m;
}

} // namespace starspeed::ext
