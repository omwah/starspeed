#include "import/detect.h"

#include "core/sha256.h"

namespace starspeed::import {

using core::errc;
using core::fail;

const char* to_string(game_id g) { return g == game_id::lightspeed ? "Lightspeed" : "Hyperspeed"; }

const std::vector<known_build>& known_builds() {
    static const std::vector<known_build> builds = {
        {game_id::lightspeed, "lightspeed-1990", "Lightspeed", {"lightspd.exe"},
         "5de6e9434fd68b3b3884314181d5e80c6f32c896b5ef3180f5a1c37dafd88f03", "lightspd.ovl",
         "04bd7945532dc0cc34703f01c848bb63193ae00cc402f4abc957ecfc792b592f"},
        // The program bytes are the same in the 1991 floppy release (HYPER.EXE) and the second release
        // (HYPERSPD.EXE), but their overlay files differ; only the second overlay is supported.
        {game_id::hyperspeed, "hyperspeed-gog", "Hyperspeed",
         {"hyperspd.exe", "hyper.exe"},
         "658a366af21b6b6e19ffe44055f90511483319a5af974ba2b19bc621d4634d95", "hyperspd.ovl",
         "f63f84f84bd8e150c4aa921cc8dbb7c5349acb0071611acb03c7896754331559"},
    };
    return builds;
}

namespace {

/// "<what was wrong>" followed by the list of supported releases.
std::string with_supported_list(std::string problem) {
    problem += "Supported releases:\n";
    for (const auto& b : known_builds()) {
        problem += "  " + b.description + " (" + b.exe_names.front() + " + " + b.ovl_name + ")\n";
    }
    return problem;
}

}  // namespace

core::result<detection> detect_game(const vfs::vfs& files) {
    std::string found;
    for (const auto& build : known_builds()) {
        for (const auto& exe_name : build.exe_names) {
            if (!files.exists(exe_name)) continue;
            auto exe = files.read(exe_name);
            if (!exe) return std::unexpected(exe.error());
            const std::string hash = core::sha256_hex(*exe);
            if (hash != build.exe_sha256) {
                found += "  " + exe_name + " (SHA-256 " + hash + ") is not a supported version\n";
                continue;
            }
            if (!files.exists(build.ovl_name)) {
                return fail(errc::not_found, with_supported_list("Found " + exe_name + " of " + build.description +
                                                                 ", but " + build.ovl_name + " is missing.\n"));
            }
            auto ovl = files.read(build.ovl_name);
            if (!ovl) return std::unexpected(ovl.error());
            const std::string ovl_hash = core::sha256_hex(*ovl);
            if (ovl_hash != build.ovl_sha256) {
                return fail(errc::unsupported,
                            with_supported_list("Found " + exe_name + " of " + build.description + ", but " +
                                                build.ovl_name + " (SHA-256 " + ovl_hash +
                                                ") is from a different release.\n"));
            }
            return detection{&build, exe_name};
        }
    }

    std::string problem = found.empty() ? "No Lightspeed or Hyperspeed program files were found here.\n"
                                        : "These game files are not a supported release:\n" + found;
    return fail(found.empty() ? errc::not_found : errc::unsupported, with_supported_list(std::move(problem)));
}

}  // namespace starspeed::import
