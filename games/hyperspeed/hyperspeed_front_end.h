#pragma once
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/screen_catalog.h"

#include <memory>
#include <string>

namespace starspeed::games::common {
class campaign;
}

namespace starspeed::games::hyperspeed {

class front_screens;

/// The module's screens, which its services share: read from the host's files the first time they
/// are asked for.
class shared_screens {
public:
    shared_screens();
    ~shared_screens();
    /// The screens for this host; null if they cannot be read (`why`, if given, then says why).
    front_screens* of(hooks::host_view& view, std::string* why = nullptr);
    /// The same for whoever has the files and the campaign instead (`campaign` may be null).
    front_screens* of(const vfs::vfs& files, common::campaign* campaign,
                      std::string* why = nullptr);

private:
    std::unique_ptr<front_screens> screens_;
};

/// Its start: the opening, over the title and the first menu.
std::unique_ptr<hooks::front_end> make_front_end(std::shared_ptr<shared_screens> screens);

/// Its screens by name: the opening, the menus and the ship viewer of its own, the rest the
/// campaign's.
std::unique_ptr<hooks::screen_catalog> make_screen_catalog(std::shared_ptr<shared_screens> screens);

} // namespace starspeed::games::hyperspeed
