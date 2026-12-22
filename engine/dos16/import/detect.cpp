#include "dos16/import/detect.h"

#include "core/sha256.h"

namespace starspeed::import {

using core::errc;
using core::fail;

const char* to_string(game_id g) {
    return g == game_id::lightspeed ? "Lightspeed" : "Hyperspeed";
}

const std::vector<known_build>& known_builds() {
    static const std::vector<known_build> builds = {
        {game_id::lightspeed,
         "lightspeed-1990",
         "Lightspeed",
         {"lightspd.exe"},
         "5de6e9434fd68b3b3884314181d5e80c6f32c896b5ef3180f5a1c37dafd88f03",
         "lightspd.ovl",
         "04bd7945532dc0cc34703f01c848bb63193ae00cc402f4abc957ecfc792b592f",
         "starspeed.lightspeed"},
        // Two copies of Hyperspeed share a program file, which one of them names HYPER.EXE and the other
        // HYPERSPD.EXE; their overlay files differ, so the pair identifies the build.
        {game_id::hyperspeed,
         "hyperspeed-1991",
         "Hyperspeed",
         {"hyper.exe", "hyperspd.exe"},
         "658a366af21b6b6e19ffe44055f90511483319a5af974ba2b19bc621d4634d95",
         "hyperspd.ovl",
         "7a4fcc2f16f5fb6fc3d124f8609ac990f481e98e93d05c5183741afe941690bf",
         "starspeed.hyperspeed"},
        {game_id::hyperspeed,
         "hyperspeed-gog",
         "Hyperspeed",
         {"hyperspd.exe", "hyper.exe"},
         "658a366af21b6b6e19ffe44055f90511483319a5af974ba2b19bc621d4634d95",
         "hyperspd.ovl",
         "f63f84f84bd8e150c4aa921cc8dbb7c5349acb0071611acb03c7896754331559",
         "starspeed.hyperspeed"},
    };
    return builds;
}

namespace {

/// "<what was wrong>" followed by the list of supported releases.
std::string with_supported_list(std::string problem, std::span<const known_build> builds) {
    problem += "Supported releases:\n";
    for (const auto& b : builds) {
        problem += "  " + b.description + " (" + b.exe_names.front() + " + " + b.ovl_name + ")\n";
    }
    return problem;
}

} // namespace

core::result<detection> detect_game(const vfs::vfs& files) {
    return detect_game(files, known_builds());
}

core::result<detection> detect_game(const vfs::vfs& files, std::span<const known_build> builds) {
    // Builds can share a program file and differ only by overlay file, so a
    // mismatch on one build is not final: remember it and try the others.
    std::string found;
    auto note = [&](const std::string& line) {
        if (found.find(line) == std::string::npos)
            found += line;
    };
    for (const auto& build : builds) {
        for (const auto& exe_name : build.exe_names) {
            if (!files.exists(exe_name))
                continue;
            auto exe = files.read(exe_name);
            if (!exe)
                return std::unexpected(exe.error());
            const std::string hash = core::sha256_hex(*exe);
            if (hash != build.exe_sha256) {
                note("  " + exe_name + " (SHA-256 " + hash + ") is not a supported version\n");
                continue;
            }
            if (!files.exists(build.ovl_name)) {
                note("  " + exe_name + " is supported, but " + build.ovl_name + " is missing\n");
                continue;
            }
            auto ovl = files.read(build.ovl_name);
            if (!ovl)
                return std::unexpected(ovl.error());
            const std::string ovl_hash = core::sha256_hex(*ovl);
            if (ovl_hash != build.ovl_sha256) {
                note("  " + build.ovl_name + " (SHA-256 " + ovl_hash +
                     ") is not a supported version\n");
                continue;
            }
            return detection{&build, exe_name};
        }
    }

    std::string problem = found.empty()
                              ? "No Lightspeed or Hyperspeed program files were found here.\n"
                              : "These game files are not a supported release:\n" + found;
    return fail(found.empty() ? errc::not_found : errc::unsupported,
                with_supported_list(std::move(problem), builds));
}

} // namespace starspeed::import
