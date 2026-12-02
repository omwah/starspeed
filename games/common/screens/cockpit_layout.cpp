#include "games/common/screens/cockpit_layout.h"

namespace starspeed::games::screens {

const cockpit_layout& original_cockpit_layout() {
    // (The record's own values are the original games'.)
    static const cockpit_layout original{};
    return original;
}

} // namespace starspeed::games::screens
