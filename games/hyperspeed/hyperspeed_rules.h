#pragma once
#include "ext/context.h"
#include "ext/registry.h"

#include <memory>

namespace starspeed::games::hyperspeed {

/// Wraps the rules where this game's differ from the common ones. Its module calls this.
void decorate_rules(ext::context& context);

/// A registry holding the common rules with this game's over them, for a game that runs without
/// modules.
std::shared_ptr<ext::registry> default_rules();

} // namespace starspeed::games::hyperspeed
