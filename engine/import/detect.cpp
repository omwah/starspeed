#include "import/detect.h"

#include "core/sha256.h"

namespace starspeed::import {

using core::errc;
using core::fail;

const char* to_string(game_id g) { return g == game_id::lightspeed ? "Lightspeed" : "Hyperspeed"; }

const std::vector<known_build>& known_builds() {
    static const std::vector<known_build> builds = {
        {game_id::lightspeed, "lightspeed-1990", "Lightspeed", "lightspd.exe",
         "5de6e9434fd68b3b3884314181d5e80c6f32c896b5ef3180f5a1c37dafd88f03", "lightspd.ovl",
         "04bd7945532dc0cc34703f01c848bb63193ae00cc402f4abc957ecfc792b592f"},
        {game_id::hyperspeed, "hyperspeed-gog", "Hyperspeed", "hyperspd.exe",
         "658a366af21b6b6e19ffe44055f90511483319a5af974ba2b19bc621d4634d95", "hyperspd.ovl",
         "f63f84f84bd8e150c4aa921cc8dbb7c5349acb0071611acb03c7896754331559"},
    };
    return builds;
}

core::result<detection> detect_game(const vfs::vfs& files) {
    std::string found;
    for (const auto& build : known_builds()) {
        if (!files.exists(build.exe_name)) continue;
        auto exe = files.read(build.exe_name);
        if (!exe) return std::unexpected(exe.error());
        const std::string hash = core::sha256_hex(*exe);
        if (hash != build.exe_sha256) {
            found += "  " + build.exe_name + " (SHA-256 " + hash + ") is not the supported version\n";
            continue;
        }
        if (!files.exists(build.ovl_name)) {
            return fail(errc::not_found, "found " + build.description + ", but " + build.ovl_name + " is missing");
        }
        auto ovl = files.read(build.ovl_name);
        if (!ovl) return std::unexpected(ovl.error());
        const std::string ovl_hash = core::sha256_hex(*ovl);
        if (ovl_hash != build.ovl_sha256) {
            return fail(errc::unsupported, "found " + build.exe_name + " of " + build.description + ", but " +
                                               build.ovl_name + " (SHA-256 " + ovl_hash + ") does not match it");
        }
        return detection{&build};
    }

    // Also notice other releases by their program names, to give a better message.
    for (const char* other : {"hyper.exe", "lightspd.exe", "hyperspd.exe"}) {
        if (!files.exists(other) || found.find(other) != std::string::npos) continue;
        auto data = files.read(other);
        if (data) found += std::string("  ") + other + " (SHA-256 " + core::sha256_hex(*data) + ") is not a supported version\n";
    }

    std::string msg = found.empty() ? "No Lightspeed or Hyperspeed program files were found here.\n"
                                    : "These game files are not a supported release:\n" + found;
    msg += "Supported releases:\n";
    for (const auto& b : known_builds()) msg += "  " + b.description + " (" + b.exe_name + " + " + b.ovl_name + ")\n";
    return fail(found.empty() ? errc::not_found : errc::unsupported, std::move(msg));
}

}  // namespace starspeed::import
