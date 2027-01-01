#include "core/script_watch.h"
#include "core/words.h"
#include "pack/pack_tool.h"
#include "pack/sprite_render.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <new>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

std::string format(const problem& p) {
    return (p.warning ? "warning: " : "") + p.file + ": " + p.place + ": " + p.what;
}

bool has_errors(const std::vector<problem>& found) {
    return std::ranges::any_of(found, [](const problem& p) { return !p.warning; });
}

namespace {

/// Tells how the tool is used; the status for a bad command line.
int usage(std::ostream& err) {
    err << core::tr("run.usage_starspeed_pack_check_dir");
    return 2;
}

/// Whole number text (1 to 16384) from `text`, or 0.
int size_part(const std::string& text) {
    if (text.empty() || text.size() > 5 ||
        !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
        return 0;
    const int value = std::stoi(text);
    return value >= 1 && value <= 16384 ? value : 0;
}

/// `starspeed-pack picture`: brings a picture to a size, and onto a palette if one is named.
int run_picture(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    picture_options options;
    std::vector<std::string> files;
    for (std::size_t i = 1; i < args.size(); ++i) {
        const std::string& a = args[i];
        const bool more = i + 1 < args.size();
        if (a == "--palette" && more && options.palette.empty()) {
            options.palette = args[++i];
        } else if (a == "--size" && more) {
            const std::string& text = args[++i];
            const auto cross = text.find('x');
            const int w = cross == std::string::npos ? 0 : size_part(text.substr(0, cross));
            const int h = cross == std::string::npos ? 0 : size_part(text.substr(cross + 1));
            if (w == 0 || h == 0) {
                err << core::tr("run.size_width_height_pixels_1");
                return 2;
            }
            if (static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) >
                formats::most_png_pixels) {
                err << core::tr("run.size_x_more_than_game", {w, h, formats::most_png_pixels});
                return 2;
            }
            options.width = w, options.height = h;
        } else if (a == "--fit" && more) {
            const std::string& how = args[++i];
            if (how != "contain" && how != "stretch") {
                err << core::tr("run.fit_contain_whole_picture_its");
                return 2;
            }
            options.fit = how == "contain" ? picture_fit::contain : picture_fit::stretch;
        } else if (a == "--pad" && more) {
            const std::string& how = args[++i];
            if (how != "clear" && how != "black") {
                err << core::tr("run.pad_clear_entry_0_which");
                return 2;
            }
            options.pad = how == "clear" ? picture_pad::clear : picture_pad::black;
        } else if (a == "--entries" && more) {
            const auto runs = parse_entry_runs(args[++i]);
            if (!runs) {
                err << core::tr("run.entries_entries_pixel_may_take");
                return 2;
            }
            options.entries = *runs, options.entries_given = true;
        } else if (a == "--dither") {
            options.dither = true;
        } else if (!a.starts_with("--")) {
            files.push_back(a);
        } else {
            return usage(err);
        }
    }
    if (files.size() != 2)
        return usage(err);
    if (options.palette.empty() && (options.dither || options.entries_given)) {
        err << core::tr("run.picture_option_needs_palette",
                        {options.dither ? "--dither" : "--entries"});
        return 2;
    }
    const auto done = convert_picture(files[0], files[1], options);
    if (!done) {
        err << done.error().message << "\n";
        return 1;
    }
    out << *done << "\n";
    return 0;
}

/// A number, all of `text`.
std::optional<double> number_in(std::string_view text) {
    double out = 0;
    const auto end = std::from_chars(text.data(), text.data() + text.size(), out);
    if (end.ec != std::errc() || end.ptr != text.data() + text.size())
        return std::nullopt;
    return out;
}

/// `starspeed-pack sprite render`: draws a sprite from a 3D model's clips.
int run_sprite_render(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    sprite_render_options options;
    auto& order = options.order;
    std::string file;
    std::set<std::string> given;
    for (std::size_t i = 2; i < args.size(); ++i) {
        const std::string& option = args[i];
        if (!option.starts_with("--")) {
            if (!file.empty())
                return usage(err);
            file = option;
            continue;
        }
        const bool again = !given.insert(option).second;
        if (option == "--feet") {
            order.origin_at_feet = true;
            continue;
        }
        if (option == "--replace") {
            options.replace = true;
            continue;
        }
        if (option == "--no-marks") {
            options.marks = false;
            continue;
        }
        if (i + 1 == args.size())
            return usage(err);
        const std::string& value = args[++i];
        if (option == "--clip" || option == "--once") {
            const auto equals = value.rfind('=');
            order.clips.push_back(
                {value.substr(0, equals),
                 equals == std::string::npos ? std::string() : value.substr(equals + 1),
                 option == "--once",
                 {}});
            if (order.clips.back().clip.empty()) {
                err << core::tr("run.sprite_render_clip", {option, value});
                return 2;
            }
            continue;
        }
        if (option == "--still") {
            order.clips.push_back({{}, value, false, {}});
            continue;
        }
        if (again)
            return usage(err);
        if (option == "--name") {
            options.name = value;
        } else if (option == "--mesh") {
            options.mesh = value;
        } else if (option == "--out") {
            options.out = value;
        } else if (option == "--licence") {
            options.licence = value;
        } else if (option == "--source") {
            options.source = value;
        } else if (option == "--ways") {
            order.ways.clear();
            for (std::size_t at = 0; at <= value.size();) {
                const auto comma = std::min(value.find(',', at), value.size());
                const auto way = value.substr(at, comma - at);
                const auto turn = games::present::turn_of_way(way);
                if (!turn) {
                    err << core::tr("run.sprite_render_ways", {value, way});
                    return 2;
                }
                order.ways.push_back({way, *turn});
                at = comma + 1;
            }
        } else if (option == "--light") {
            const auto comma = value.find(',');
            const auto round = number_in(value.substr(0, comma));
            const auto up =
                comma == std::string::npos ? std::nullopt : number_in(value.substr(comma + 1));
            if (!round || !up) {
                err << core::tr("run.sprite_render_light", {value});
                return 2;
            }
            order.light.round = *round, order.light.up = *up;
        } else {
            double scale = 0;
            const std::map<std::string, double*> numbers{
                {"--turn", &order.ways.front().turn},  {"--down", &order.down},
                {"--height", &order.height},           {"--scale", &scale},
                {"--fps", &order.frames_a_second},     {"--light-strength", &order.light.strength},
                {"--ambient", &order.light.everywhere}};
            const auto into = numbers.find(option);
            if (into == numbers.end())
                return usage(err);
            const auto number = number_in(value);
            if (!number) {
                err << core::tr("run.sprite_render_number", {option, value});
                return 2;
            }
            *into->second = *number;
            if (option == "--scale")
                order.scale = scale;
        }
    }
    if (file.empty())
        return usage(err);
    for (const auto& [one, other] :
         {std::pair{"--ways", "--turn"}, std::pair{"--height", "--scale"}})
        if (given.contains(one) && given.contains(other)) {
            err << core::tr("run.sprite_render_one_of_two", {one, other});
            return 2;
        }
    const auto done = render_sprite_files(file, options);
    if (!done) {
        err << done.error().message << "\n";
        return 1;
    }
    out << *done;
    return 0;
}

/// `starspeed-pack sprite import`: writes an Aseprite file's sprite as its JSON and sheet.
int run_sprite(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    if (args.size() >= 3 && args[1] == "render")
        return run_sprite_render(args, out, err);
    if (args.size() < 3 || args[1] != "import")
        return usage(err);
    sprite_import_options options;
    std::string file;
    bool out_given = false, palette_given = false, licence_given = false;
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size() && !out_given) {
            options.out = args[++i];
            out_given = true;
        } else if (args[i] == "--palette" && i + 1 < args.size() && !palette_given) {
            options.palette = args[++i];
            palette_given = true;
        } else if (args[i] == "--licence" && i + 1 < args.size() && !licence_given) {
            options.licence = args[++i];
            licence_given = true;
        } else if (args[i] == "--ledger" && !options.ledger) {
            options.ledger = true;
        } else if (!args[i].starts_with("--") && file.empty()) {
            file = args[i];
        } else {
            return usage(err);
        }
    }
    if (file.empty())
        return usage(err);
    if (options.ledger && options.licence.empty()) {
        err << core::tr("run.starspeed_pack_sprite_import_ledger");
        return 2;
    }
    const auto done = import_sprite(file, options);
    if (!done) {
        err << done.error().message << "\n";
        return 1;
    }
    out << *done;
    return 0;
}

/// `starspeed-pack room import` and `room preview`: a room's set file from a Tiled map, and a
/// picture of a room for its author.
int run_room(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    if (args.size() < 3 || (args[1] != "import" && args[1] != "preview"))
        return usage(err);
    const bool import = args[1] == "import";
    room_import_options options;
    room_preview_options preview;
    std::string file;
    bool out_given = false, palette_given = false, licence_given = false, scale_given = false;
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size() && !out_given) {
            options.out = preview.out = args[++i];
            out_given = true;
        } else if (import && args[i] == "--palette" && i + 1 < args.size() && !palette_given) {
            options.palette = args[++i];
            palette_given = true;
        } else if (import && args[i] == "--licence" && i + 1 < args.size() && !licence_given) {
            options.licence = args[++i];
            licence_given = true;
        } else if (args[i] == "--paletted" && !options.paletted) {
            options.paletted = preview.paletted = true;
        } else if (import && args[i] == "--ledger" && !options.ledger) {
            options.ledger = true;
        } else if (!import && args[i] == "--scale" && i + 1 < args.size() && !scale_given) {
            const std::string& n = args[++i];
            if (n.size() != 1 || n[0] < '1' || n[0] > '4') {
                err << core::tr("run.scale_pixels_picture_unit_room");
                return 2;
            }
            preview.scale = n[0] - '0';
            scale_given = true;
        } else if (!args[i].starts_with("--") && file.empty()) {
            file = args[i];
        } else {
            return usage(err);
        }
    }
    if (file.empty())
        return usage(err);
    if (options.ledger && options.licence.empty()) {
        err << core::tr("run.starspeed_pack_room_import_ledger");
        return 2;
    }
    const auto done = import ? import_room(file, options) : preview_room(file, preview);
    if (!done) {
        err << done.error().message << "\n";
        return 1;
    }
    out << *done;
    return 0;
}

/// `starspeed-pack palette`: tells which pictures of a pack are not on its palette.
int run_palette(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    std::filesystem::path reference;
    std::string dir;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--reference" && i + 1 < args.size() && reference.empty())
            reference = args[++i];
        else if (!args[i].starts_with("--") && dir.empty())
            dir = args[i];
        else
            return usage(err);
    }
    if (dir.empty())
        return usage(err);
    const auto report = palette_report(dir, reference);
    if (!report) {
        err << report.error().message << "\n";
        return 1;
    }
    out << *report;
    return 0;
}

/// `starspeed-pack cuts`: writes the picture cuts a pack's layouts and scenes use, to look at.
int run_cuts(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    if (args.size() != 3)
        return usage(err);
    try {
        const auto lines = write_cuts(args[1], args[2]);
        if (!lines) {
            err << lines.error().message << "\n";
            // (A request the tool will not make, as a picture too large or a folder it would
            // write over, is a bad command, as a command line it does not understand is.)
            return lines.error().code == core::errc::invalid ? 2 : 1;
        }
        out << *lines;
    } catch (const std::bad_alloc&) {
        err << core::tr("run.starspeed_pack_cuts_ran_out");
        return 1;
    }
    return 0;
}

/// `starspeed-pack folders`: finds the JSON files in the wrong folder, and moves them.
int run_folders(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    folders_options options;
    std::string dir;
    for (std::size_t i = 1; i < args.size(); ++i) {
        if (args[i] == "--fix" && !options.fix)
            options.fix = true;
        else if (args[i] == "--all" && !options.all)
            options.all = true;
        else if (args[i] == "--ledger" && i + 1 < args.size())
            options.ledgers.emplace_back(args[++i]);
        else if (!args[i].starts_with("--") && dir.empty())
            dir = args[i];
        else
            return usage(err);
    }
    if (dir.empty())
        return usage(err);
    return find_folders(dir, options, out, err);
}

} // namespace

int run(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    if (args.empty())
        return usage(err);
    if (args[0] == "new") {
        if (args.size() != 2)
            return usage(err);
        if (auto made = scaffold_pack(args[1]); !made) {
            err << made.error().message << "\n";
            return 1;
        }
        out << core::tr("run.wrote_pack_its_readme_says", {args[1]});
        return 0;
    }
    if (args[0] == "picture")
        return run_picture(args, out, err);
    if (args[0] == "palette")
        return run_palette(args, out, err);
    if (args[0] == "cuts")
        return run_cuts(args, out, err);
    if (args[0] == "folders")
        return run_folders(args, out, err);
    if (args[0] == "sprite")
        return run_sprite(args, out, err);
    if (args[0] == "room")
        return run_room(args, out, err);
    if (args[0] != "check" || args.size() < 2)
        return usage(err);
    std::filesystem::path ledger;
    bool with_ledger = false;
    std::optional<std::uint64_t> script_limit;
    check_options options;
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--provenance" && i + 1 < args.size() && !with_ledger) {
            ledger = args[++i];
            with_ledger = true;
        } else if (args[i] == "--script-limit" && i + 1 < args.size() && !script_limit) {
            script_limit = core::script_limit_of(args[++i]);
            if (!script_limit) {
                err << core::tr("run.script_limit", {args[i]});
                return 2;
            }
        } else if (args[i] == "--unused" && !options.unused) {
            // (The files of the runs follow, up to the next option.)
            options.unused = true;
            while (i + 1 < args.size() && !args[i + 1].starts_with("--"))
                options.traces.emplace_back(args[++i]);
            if (options.traces.empty())
                return usage(err);
        } else {
            return usage(err);
        }
    }
    // (The game's scripts are run by the check, and one that never ends is a fault to report.)
    core::set_tool_script_limit(core::tool_script_limit_for(script_limit));
    auto problems = check_pack(args[1], options);
    if (with_ledger)
        for (auto& p : check_provenance(args[1], ledger))
            problems.push_back(std::move(p));
    for (const auto& p : problems)
        out << format(p) << "\n";
    return has_errors(problems) ? 1 : 0;
}

} // namespace starspeed::tools::pack
