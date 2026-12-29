#include "dos16/import/manifest.h"

#include "core/words.h"
#include "dos16/import/embedded_manifests.h"

#include <toml++/toml.hpp>

namespace starspeed::import {

using core::errc;
using core::fail;

namespace {

core::result<field_type> parse_type(const std::string& s) {
    if (s == "u8")
        return field_type::u8;
    if (s == "i8")
        return field_type::i8;
    if (s == "u16")
        return field_type::u16;
    if (s == "i16")
        return field_type::i16;
    if (s == "u32")
        return field_type::u32;
    if (s == "i32")
        return field_type::i32;
    if (s == "cstring_ptr")
        return field_type::cstring_ptr;
    return fail(errc::bad_format, core::tr("manifest.manifest_unknown_field_type", {s}));
}

std::size_t type_size(field_type t) {
    switch (t) {
    case field_type::u8:
    case field_type::i8:
        return 1;
    case field_type::u16:
    case field_type::i16:
    case field_type::cstring_ptr:
        return 2;
    case field_type::u32:
    case field_type::i32:
        return 4;
    }
    return 0;
}

/// An integer key with a range check (TOML integers are signed 64-bit).
core::result<std::uint32_t> read_uint(const toml::table& t, std::string_view key, std::int64_t max,
                                      const std::string& where) {
    const auto v = t[key].value<std::int64_t>();
    if (!v || *v < 0 || *v > max) {
        return fail(errc::bad_format,
                    core::tr("manifest.manifest_missing_out_range", {where, std::string(key)}));
    }
    return static_cast<std::uint32_t>(*v);
}

} // namespace

core::result<import_manifest> parse_import_manifest(std::string_view toml_text) {
    toml::table t;
    try {
        t = toml::parse(toml_text);
    } catch (const toml::parse_error& e) {
        return fail(errc::bad_format,
                    core::tr("manifest.manifest", {std::string(e.description())}));
    }
    import_manifest m;
    m.build = t["build"].value_or(std::string{});
    if (m.build.empty())
        return fail(errc::bad_format, core::tr("manifest.manifest_build_required"));

    if (const auto* arr = t["string_array"].as_array()) {
        for (const auto& node : *arr) {
            const auto* e = node.as_table();
            if (!e)
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_string_array_entries_must"));
            string_array_spec s;
            s.id = (*e)["id"].value_or(std::string{});
            if (s.id.empty())
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_string_array_entry_without"));
            auto off = read_uint(*e, "offset", 0xFFFF, s.id);
            auto cnt = read_uint(*e, "count", 65535, s.id);
            if (!off)
                return std::unexpected(off.error());
            if (!cnt)
                return std::unexpected(cnt.error());
            s.offset = static_cast<std::uint16_t>(*off);
            s.count = *cnt;
            if (e->contains("stride")) {
                auto stride = read_uint(*e, "stride", 65535, s.id);
                if (!stride)
                    return std::unexpected(stride.error());
                s.stride = *stride;
            }
            m.string_arrays.push_back(std::move(s));
        }
    }
    if (const auto* arr = t["blob_table"].as_array()) {
        for (const auto& node : *arr) {
            const auto* e = node.as_table();
            if (!e)
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_blob_table_entries_must"));
            blob_table_spec b;
            b.id = (*e)["id"].value_or(std::string{});
            if (b.id.empty())
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_blob_table_entry_without"));
            auto off = read_uint(*e, "offset", 0xFFFF, b.id);
            auto cnt = read_uint(*e, "count", 65535, b.id);
            auto stride = read_uint(*e, "stride", 65535, b.id);
            auto seg = e->contains("segment") ? read_uint(*e, "segment", 0xFFFF, b.id)
                                              : core::result<std::uint32_t>(0u);
            if (!off)
                return std::unexpected(off.error());
            if (!cnt)
                return std::unexpected(cnt.error());
            if (!stride)
                return std::unexpected(stride.error());
            if (*stride == 0)
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_blob_table_needs_stride", {b.id}));
            if (!seg)
                return std::unexpected(seg.error());
            b.segment = static_cast<std::uint16_t>(*seg);
            b.offset = static_cast<std::uint16_t>(*off);
            b.count = *cnt;
            b.stride = *stride;
            m.blob_tables.push_back(std::move(b));
        }
    }
    if (const auto* arr = t["table"].as_array()) {
        for (const auto& node : *arr) {
            const auto* e = node.as_table();
            if (!e)
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_table_entries_must_tables"));
            table_spec s;
            s.id = (*e)["id"].value_or(std::string{});
            if (s.id.empty())
                return fail(errc::bad_format, core::tr("manifest.manifest_table_entry_without_id"));
            auto off = read_uint(*e, "offset", 0xFFFF, s.id);
            auto cnt = read_uint(*e, "count", 65535, s.id);
            auto stride = read_uint(*e, "stride", 4096, s.id);
            if (!off)
                return std::unexpected(off.error());
            if (!cnt)
                return std::unexpected(cnt.error());
            if (!stride)
                return std::unexpected(stride.error());
            s.offset = static_cast<std::uint16_t>(*off);
            s.count = *cnt;
            s.stride = *stride;
            const auto* fields = (*e)["fields"].as_array();
            if (!fields || fields->empty())
                return fail(errc::bad_format,
                            core::tr("manifest.manifest_table_has_no_fields", {s.id}));
            for (const auto& fn : *fields) {
                const auto* f = fn.as_table();
                if (!f)
                    return fail(errc::bad_format,
                                core::tr("manifest.manifest_table_fields_must_tables", {s.id}));
                field_spec fs;
                fs.name = (*f)["name"].value_or(std::string{});
                if (fs.name.empty())
                    return fail(errc::bad_format,
                                core::tr("manifest.manifest_table_field_without_name", {s.id}));
                auto type = parse_type((*f)["type"].value_or(std::string{}));
                if (!type)
                    return std::unexpected(type.error());
                fs.type = *type;
                auto foff = read_uint(*f, "offset", 4096, s.id + "." + fs.name);
                if (!foff)
                    return std::unexpected(foff.error());
                fs.offset = *foff;
                if (fs.offset + type_size(fs.type) > s.stride) {
                    return fail(errc::bad_format, core::tr("manifest.manifest_table_field_does_not",
                                                           {s.id, fs.name}));
                }
                s.fields.push_back(std::move(fs));
            }
            m.tables.push_back(std::move(s));
        }
    }
    return m;
}

core::result<import_manifest> shipped_manifest(std::string_view build_id) {
    const auto text = embedded_manifest_text(build_id);
    if (text.empty()) {
        return fail(errc::not_found,
                    core::tr("manifest.no_import_manifest_has_been", {std::string(build_id)}));
    }
    auto m = parse_import_manifest(text);
    // (A manifest may be for a family of builds that share a program file: "hyperspeed" serves
    // "hyperspeed-1991" and "hyperspeed-gog".)
    if (m && m->build != build_id && !build_id.starts_with(m->build + "-")) {
        return fail(errc::bad_format, core::tr("manifest.shipped_manifest_names_build",
                                               {std::string(build_id), m->build}));
    }
    return m;
}

core::result<content::game_content> extract_content(const formats::program_image& prog,
                                                    const import_manifest& manifest) {
    content::game_content out;

    // A NUL-terminated string at a data-segment offset, which must lie inside the image.
    auto read_string = [&](std::uint16_t off,
                           const std::string& where) -> core::result<std::string> {
        if (prog.data(off, 1).empty())
            return fail(errc::bad_format,
                        core::tr("manifest.string_pointer_outside_data_segment", {where}));
        const auto s = prog.cstring(off);
        if (prog.data(off, s.size() + 1).size() != s.size() + 1) {
            return fail(errc::bad_format, core::tr("manifest.string_not_terminated", {where}));
        }
        return std::string(s);
    };

    for (const auto& arr : manifest.string_arrays) {
        const auto table = prog.data(arr.offset, std::size_t{arr.count} * arr.stride);
        if (table.size() != std::size_t{arr.count} * arr.stride) {
            return fail(errc::bad_format,
                        core::tr("manifest.string_array_lies_outside_data", {arr.id}));
        }
        for (std::uint32_t i = 0; i < arr.count; ++i) {
            const std::string where =
                core::tr("manifest.string_array_entry", {arr.id, std::to_string(i)});
            const auto at = std::size_t{i} * arr.stride;
            const auto ptr = static_cast<std::uint16_t>(table[at] | table[at + 1] << 8);
            auto s = read_string(ptr, where);
            if (!s)
                return std::unexpected(s.error());
            out.strings.set(arr.id + "." + std::to_string(i), std::move(*s));
        }
    }

    for (const auto& spec : manifest.blob_tables) {
        const auto raw =
            spec.segment
                ? prog.far_data(spec.segment, spec.offset, std::size_t{spec.count} * spec.stride)
                : prog.data(spec.offset, std::size_t{spec.count} * spec.stride);
        if (raw.size() != std::size_t{spec.count} * spec.stride) {
            return fail(errc::bad_format,
                        core::tr("manifest.blob_table_lies_outside_image", {spec.id}));
        }
        out.blob_offsets[spec.id] = static_cast<std::uint16_t>(spec.offset);
        auto& rows = out.blobs[spec.id];
        for (std::uint32_t r = 0; r < spec.count; ++r) {
            const auto rec = raw.subspan(std::size_t{r} * spec.stride, spec.stride);
            rows.emplace_back(rec.begin(), rec.end());
        }
    }

    for (const auto& spec : manifest.tables) {
        const auto raw = prog.data(spec.offset, std::size_t{spec.count} * spec.stride);
        if (raw.size() != std::size_t{spec.count} * spec.stride) {
            return fail(errc::bad_format,
                        core::tr("manifest.table_lies_outside_data_segment", {spec.id}));
        }
        content::data_table table;
        for (const auto& f : spec.fields)
            table.columns.push_back(f.name);
        for (std::uint32_t r = 0; r < spec.count; ++r) {
            const auto rec = raw.subspan(std::size_t{r} * spec.stride, spec.stride);
            std::vector<content::cell> row;
            for (const auto& f : spec.fields) {
                const auto* p = rec.data() + f.offset;
                switch (f.type) {
                case field_type::u8:
                    row.emplace_back(std::int64_t{p[0]});
                    break;
                case field_type::i8:
                    row.emplace_back(std::int64_t{static_cast<std::int8_t>(p[0])});
                    break;
                case field_type::u16:
                    row.emplace_back(std::int64_t{p[0] | p[1] << 8});
                    break;
                case field_type::i16:
                    row.emplace_back(std::int64_t{static_cast<std::int16_t>(p[0] | p[1] << 8)});
                    break;
                case field_type::u32:
                    row.emplace_back(std::int64_t{static_cast<std::uint32_t>(
                        p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24)});
                    break;
                case field_type::i32:
                    row.emplace_back(std::int64_t{static_cast<std::int32_t>(
                        p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24)});
                    break;
                case field_type::cstring_ptr: {
                    const auto ptr = static_cast<std::uint16_t>(p[0] | p[1] << 8);
                    auto s = read_string(ptr, core::tr("manifest.table_row_field",
                                                       {spec.id, std::to_string(r), f.name}));
                    if (!s)
                        return std::unexpected(s.error());
                    row.emplace_back(std::move(*s));
                    break;
                }
                }
            }
            table.rows.push_back(std::move(row));
        }
        out.tables[spec.id] = std::move(table);
    }
    return out;
}

} // namespace starspeed::import
