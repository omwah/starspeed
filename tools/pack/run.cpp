#include "pack/pack_tool.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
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
           "       starspeed-pack new <dir>\n";
    return 2;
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
