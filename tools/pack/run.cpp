#include "pack/pack_tool.h"

#include <cstddef>
#include <filesystem>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

std::string format(const problem& p) {
    return p.file + ": " + p.place + ": " + p.what;
}

namespace {

/// Tells how the tool is used; the status for a bad command line.
int usage(std::ostream& err) {
    err << "usage: starspeed-pack check <dir> [--provenance <ledger.toml>]\n"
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
    for (std::size_t i = 2; i < args.size(); ++i) {
        if (args[i] == "--provenance" && i + 1 < args.size() && !with_ledger) {
            ledger = args[++i];
            with_ledger = true;
        } else {
            return usage(err);
        }
    }
    auto problems = check_pack(args[1]);
    if (with_ledger)
        for (auto& p : check_provenance(args[1], ledger))
            problems.push_back(std::move(p));
    for (const auto& p : problems)
        out << format(p) << "\n";
    return problems.empty() ? 0 : 1;
}

} // namespace starspeed::tools::pack
