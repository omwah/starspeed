#include "pack/pack_tool.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <new>
#include <ostream>
#include <string>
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
    err << "usage: starspeed-pack check <dir> [--provenance <ledger.toml>] [--unused <trace>...]\n"
           "       starspeed-pack new <dir>\n"
           "       starspeed-pack picture <in.png> <out.png> --palette <picture.png | "
           "palette.json>\n"
           "                              [--size WxH] [--fit contain|stretch] [--entries 1-239]\n"
           "                              [--pad clear|black] [--dither]\n"
           "       starspeed-pack palette <dir> [--reference <picture.png>]\n"
           "       starspeed-pack cuts <dir> <out dir>\n"
           "       starspeed-pack folders <dir> [--fix] [--all] [--ledger <file.toml>]...\n"
           "       starspeed-pack sprite import <file.ase> [--out <dir>] [--palette "
           "<picture.png>]\n"
           "                                    [--ledger --licence <id>]\n"
           "       starspeed-pack room import <file.tmj> [--out <dir>] [--palette <picture.png>]\n"
           "                                  [--full-colour] [--ledger --licence <id>]\n"
           "       starspeed-pack room preview <rooms/name.json | file.tmj> [--out <file.png>] "
           "[--scale 1-4]\n"
           "                                  [--full-colour]\n";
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

/// `starspeed-pack picture`: brings a picture onto a palette.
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
                err << "--size is the width and height in pixels, 1 to 16384 each and at most 67108864 pixels in all, as 640x360\n";
                return 2;
            }
            if (static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) > formats::most_png_pixels) {
                err << "--size " << w << "x" << h << " is more than the game reads of a picture ("
                    << formats::most_png_pixels << " pixels in all, as 8192x8192): ask for a smaller size\n";
                return 2;
            }
            options.width = w, options.height = h;
        } else if (a == "--fit" && more) {
            const std::string& how = args[++i];
            if (how != "contain" && how != "stretch") {
                err << "--fit is contain (the whole picture, its proportions kept, padded) or "
                       "stretch (the whole picture, made the size asked for)\n";
                return 2;
            }
            options.fit = how == "contain" ? picture_fit::contain : picture_fit::stretch;
        } else if (a == "--pad" && more) {
            const std::string& how = args[++i];
            if (how != "clear" && how != "black") {
                err << "--pad is clear (entry 0, which is not drawn) or black\n";
                return 2;
            }
            options.pad = how == "clear" ? picture_pad::clear : picture_pad::black;
        } else if (a == "--entries" && more) {
            const auto runs = parse_entry_runs(args[++i]);
            if (!runs) {
                err << "--entries is the entries a pixel may take, 1 to 255 (entry 0 is clear), as "
                       "1-239 or 1-63,96-215\n";
                return 2;
            }
            options.entries = *runs;
        } else if (a == "--dither") {
            options.dither = true;
        } else if (!a.starts_with("--")) {
            files.push_back(a);
        } else {
            return usage(err);
        }
    }
    if (files.size() != 2 || options.palette.empty()) {
        if (files.size() == 2)
            err << "starspeed-pack picture needs --palette: the picture of the pack whose palette "
                   "the new picture is to have\n";
        else
            usage(err);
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

/// `starspeed-pack sprite import`: writes an Aseprite file's sprite as its JSON and sheet.
int run_sprite(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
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
        err << "starspeed-pack sprite import: --ledger needs --licence, the licence of the "
               "Aseprite file (CC0-1.0, say), which the ledger's entries name\n";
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
        } else if (args[i] == "--full-colour" && !options.full_colour) {
            options.full_colour = preview.full_colour = true;
        } else if (import && args[i] == "--ledger" && !options.ledger) {
            options.ledger = true;
        } else if (!import && args[i] == "--scale" && i + 1 < args.size() && !scale_given) {
            const std::string& n = args[++i];
            if (n.size() != 1 || n[0] < '1' || n[0] > '4') {
                err << "--scale is the pixels of the picture to a unit of the room, 1 to 4\n";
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
        err << "starspeed-pack room import: --ledger needs --licence, the licence of the Tiled "
               "map (CC0-1.0, say), which the ledger's entry names\n";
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
        err << "starspeed-pack cuts: ran out of memory; the pictures are too large\n";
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
        out << "wrote a pack in " << args[1] << " (its README says what to fill in)\n";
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
    check_options options;
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--provenance" && i + 1 < args.size() && !with_ledger) {
            ledger = args[++i];
            with_ledger = true;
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
    auto problems = check_pack(args[1], options);
    if (with_ledger)
        for (auto& p : check_provenance(args[1], ledger))
            problems.push_back(std::move(p));
    for (const auto& p : problems)
        out << format(p) << "\n";
    return has_errors(problems) ? 1 : 0;
}

} // namespace starspeed::tools::pack
