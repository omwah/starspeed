#include "platform/present_mode.h"

namespace starspeed::platform {

present_choice choose_present_mode(bool vsync_wanted, const present_modes& has) {
    const auto with = [](present_mode m) { return present_choice{m, m == present_mode::vsync}; };
    if (vsync_wanted) {
        if (has.vsync)
            return with(present_mode::vsync);
        if (has.mailbox)
            return with(present_mode::mailbox);
        if (has.immediate)
            return with(present_mode::immediate);
        return with(present_mode::vsync);
    }
    if (has.immediate)
        return with(present_mode::immediate);
    if (has.mailbox)
        return with(present_mode::mailbox);
    return with(present_mode::vsync);
}

const char* present_mode_name(present_mode mode) {
    switch (mode) {
    case present_mode::mailbox:
        return "mailbox";
    case present_mode::immediate:
        return "immediate";
    case present_mode::vsync:
        break;
    }
    return "vsync";
}

} // namespace starspeed::platform
