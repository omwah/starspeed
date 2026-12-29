#include "dos16/import/exporter.h"

#include "core/words.h"
#include "dos16/formats/exe.h"
#include "dos16/formats/fnt.h"
#include "dos16/import/exporter_internal.h"
#include "dos16/import/manifest.h"
#include "formats/modern/png.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace starspeed::import {

using core::errc;
using core::fail;

core::result<void> directory_writer::write(const std::string& path, core::byte_view data) {
    const auto full = root_ / path;
    std::error_code ec;
    std::filesystem::create_directories(full.parent_path(), ec);
    if (ec)
        return fail(errc::io, core::tr("exporter.cannot_create",
                                       {full.parent_path().string(), ec.message()}));
    std::ofstream f(full, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!f)
        return fail(errc::io, core::tr("exporter.cannot_write", {full.string()}));
    return {};
}

namespace detail {

std::string stem(const std::string& path) {
    const auto slash = path.rfind('/');
    const auto name = slash == std::string::npos ? path : path.substr(slash + 1);
    return name.substr(0, name.rfind('.'));
}

std::string to_utf8(std::string_view bytes) {
    std::string out;
    for (const char c : bytes) {
        const auto b = static_cast<std::uint8_t>(c);
        if (b < 0x80) {
            out += c;
        } else {
            out += static_cast<char>(0xC0 | b >> 6);
            out += static_cast<char>(0x80 | (b & 0x3F));
        }
    }
    return out;
}

std::string to_lines(std::string_view bytes) {
    std::string out;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] != '\r')
            out += bytes[i];
        else if (i + 1 >= bytes.size() || bytes[i + 1] != '\n')
            out += '\n';
    }
    return to_utf8(out);
}

void exporter::put(const std::string& path, core::byte_view data) {
    if (auto r = out.write(path, data))
        report.written.push_back(path);
    else
        report.skipped.push_back(path + ": " + r.error().message);
}

void exporter::put_text(const std::string& path, std::string_view text) {
    put(path, {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
}

void exporter::put_toml(const std::string& path, const toml::table& t, std::string_view comment) {
    std::ostringstream s;
    for (std::size_t from = 0; from < comment.size();) {
        const auto to = std::min(comment.find('\n', from), comment.size());
        s << "# " << comment.substr(from, to - from) << '\n';
        from = to + 1;
    }
    s << t << '\n';
    put_text(path, s.str());
}

void exporter::skip(const std::string& file, const std::string& why) {
    report.skipped.push_back(file + ": " + why);
}

} // namespace detail

namespace {

using detail::stem;

std::string extension(const std::string& path) {
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? "" : path.substr(dot);
}

/// Why a sound driver other than the AdLib one is left alone.
std::string unread_driver(const std::string& file) {
    if (file == "nsound.lt")
        return core::tr("exporter.driver_playing_without_sound_holds");
    if (file == "rsound.lt")
        return core::tr("exporter.sound_driver_roland_mt_32");
    std::string device;
    if (file == "isound.lt")
        device = core::tr("exporter.pc_speaker");
    else if (file == "tsound.lt")
        device = core::tr("exporter.tandy_sound");
    else
        return core::tr("exporter.sound_driver_importer_does_not");
    return core::tr("exporter.sound_driver_program_whose_music", {device});
}

struct file_exporter : detail::exporter {
    void put_png(const std::string& path, const content::image& img) {
        auto png = formats::encode_png(img);
        if (png)
            put(path, *png);
        else
            report.skipped.push_back(path + ": " + png.error().message);
    }

    void picture(const std::string& file, core::byte_view data) {
        auto img = formats::load_pic_image(data);
        if (!img)
            return skip(file, img.error().message);
        put_png("images/" + stem(file) + ".png", *img);
    }

    void animation(const std::string& file, core::byte_view data) {
        auto pan = formats::parse_pan(data);
        if (!pan)
            return skip(file, pan.error().message);
        const std::string dir = "animations/" + stem(file) + "/";
        toml::table t;
        t.insert("width", pan->width());
        t.insert("height", pan->height());
        t.insert("background_type", pan->background_type);
        if (pan->palette) {
            t.insert("palette_first", pan->palette->first);
            t.insert("palette_last", pan->palette->last);
        }
        toml::array cels;
        for (auto c : pan->cel_table) {
            if (c)
                cels.push_back(static_cast<int>(c));
        }
        t.insert("cel_ids", std::move(cels));
        toml::array depth;
        for (std::size_t i = 0; i < pan->sprites.size(); ++i)
            depth.push_back(pan->sprite_four_bit[i] ? 4 : 8);
        t.insert("sprite_bits", std::move(depth));
        put_toml(dir + "pan.toml", t);
        put(dir + "control.bin", pan->control);

        auto with_palette = [&](content::image img) {
            if (pan->palette)
                img.pal = pan->palette->colors;
            return img;
        };
        for (std::size_t i = 0; i < pan->sprites.size(); ++i) {
            char name[32];
            std::snprintf(name, sizeof name, "sprite_%02zu.png", i);
            put_png(dir + name, with_palette(pan->sprites[i]));
        }
        if (pan->background)
            put_png(dir + "background.png", with_palette(*pan->background));
    }

    void fonts(const std::string& file, core::byte_view data) {
        auto parsed = formats::parse_fnt(data);
        if (!parsed)
            return skip(file, parsed.error().message);
        for (std::size_t n = 0; n < parsed->size(); ++n) {
            const auto& f = (*parsed)[n];
            if (f.glyphs.empty())
                continue; // an empty slot
            // One cell per glyph, laid out in a single row.
            int cell_w = 8 * f.row_bytes;
            content::image sheet;
            sheet.width = cell_w * f.glyph_count;
            sheet.height = f.rows();
            sheet.pixels.assign(static_cast<std::size_t>(sheet.width) * sheet.height, 0);
            for (int g = 0; g < f.glyph_count; ++g) {
                for (int y = 0; y < f.rows(); ++y) {
                    for (int x = 0; x < cell_w; ++x) {
                        const auto byte =
                            f.glyphs[static_cast<std::size_t>(g)]
                                    [static_cast<std::size_t>(y * f.row_bytes + x / 8)];
                        if (byte & (0x80 >> (x % 8)))
                            sheet.pixels[static_cast<std::size_t>(y) * sheet.width + g * cell_w +
                                         x] = 1;
                    }
                }
            }
            content::palette bw;
            bw.colors[1] = {255, 255, 255};
            sheet.pal = bw;
            const std::string base = "fonts/" + stem(file) + "_" + std::to_string(n + 1);
            put_png(base + ".png", sheet);
            toml::table t;
            t.insert("first_char", f.first_char);
            t.insert("glyph_count", f.glyph_count);
            t.insert("cell_width", cell_w);
            t.insert("height", f.height);
            t.insert("descender", f.descender);
            t.insert("spacing", f.spacing);
            t.insert("fixed_width", f.fixed_width);
            toml::array widths;
            for (auto w : f.widths)
                widths.push_back(static_cast<int>(w));
            t.insert("widths", std::move(widths));
            put_toml(base + ".toml", t);
        }
    }

    void program_text(const detection& build) {
        auto manifest = shipped_manifest(build.build->id);
        if (!manifest)
            return skip(build.exe_name, manifest.error().message);
        auto exe = game.read(build.exe_name);
        if (!exe)
            return skip(build.exe_name, exe.error().message);
        auto prog = formats::build_program_image(*exe);
        if (!prog)
            return skip(build.exe_name, prog.error().message);
        auto content = extract_content(*prog, *manifest);
        if (!content)
            return skip(build.exe_name, content.error().message);

        // Strings: only ids the manifest declares, in id order.
        toml::table strings;
        for (const auto& a : manifest->string_arrays) {
            toml::array list;
            for (std::uint32_t i = 0; i < a.count; ++i)
                list.push_back(content->strings.get(a.id + "." + std::to_string(i)));
            strings.insert(a.id, std::move(list));
        }
        put_toml("text/strings.toml", strings);
        for (const auto& [id, table] : content->tables) {
            toml::array rows;
            for (const auto& row : table.rows) {
                toml::table r;
                for (std::size_t c = 0; c < table.columns.size(); ++c) {
                    if (const auto* n = std::get_if<std::int64_t>(&row[c]))
                        r.insert(table.columns[c], *n);
                    else
                        r.insert(table.columns[c], std::get<std::string>(row[c]));
                }
                rows.push_back(std::move(r));
            }
            toml::table t;
            t.insert("rows", std::move(rows));
            put_toml("tables/" + id + ".toml", t);
        }
    }
};

} // namespace

core::result<export_report> export_pack(const vfs::vfs& game, const detection& build,
                                        pack_writer& out, const export_options& options) {
    file_exporter ex{{game, out, {}}};
    ex.load_palettes();
    for (const auto& path : game.list()) {
        const std::string ext = extension(path);
        auto data = game.read(path);
        if (!data) {
            ex.skip(path, data.error().message);
            continue;
        }
        if (data->empty()) {
            ex.skip(path, core::tr("exporter.file_empty"));
            continue;
        }
        if (ext == ".pic")
            ex.picture(path, *data);
        else if (ext == ".pan")
            ex.animation(path, *data);
        else if (ext == ".fnt")
            ex.fonts(path, *data);
        else if (ext == ".zdt")
            ex.model(path, *data);
        else if (ext == ".cat")
            ex.catalog(path, *data);
        else if (ext == ".bin")
            ex.data_file(path, *data);
        else if (path == "asound.lt")
            ex.adlib_driver_file(path, *data, options);
        else if (ext == ".lt")
            ex.skip(path, unread_driver(path));
        else if (ext == ".bnk")
            ex.instrument_bank(path, *data);
        else if (ext == ".rol")
            ex.song(path, *data);
    }
    ex.program_text(build);
    for (const auto& file : options.files)
        ex.put_text(file.path, file.text);

    toml::table pack;
    pack.insert("generator", "starspeed-import");
    pack.insert("source_build", build.build->id);
    pack.insert("files_written", static_cast<int>(ex.report.written.size()));
    pack.insert("files_skipped", static_cast<int>(ex.report.skipped.size()));
    ex.put_toml("pack.toml", pack);
    return ex.report;
}

} // namespace starspeed::import
