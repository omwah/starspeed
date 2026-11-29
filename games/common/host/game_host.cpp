#include "games/common/host/game_host.h"

namespace starspeed::games::host {

core::result<std::unique_ptr<game_host>> game_host::open(const vfs::vfs& files) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    return std::unique_ptr<game_host>(new game_host(files, std::move(*detected)));
}

} // namespace starspeed::games::host
