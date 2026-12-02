#pragma once
// What the pages drawn in the cockpit's window are drawn over.

#include "content/content.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/window_layout.h"

#include <memory>

namespace starspeed::games::screens {

/// The picture behind a page, as large as the pages' space: the cockpit as `panel` composes it with
/// `readings` (when the layout is over the cockpit and there is a panel), or else the layout's
/// clear colour with `backdrop` (if any) at its top left corner.
content::image window_backdrop(const window_pages_layout& layout, cockpit_panel* panel,
                               const instrument_readings& readings,
                               const std::shared_ptr<const content::image>& backdrop);

/// The panel of the cockpit a page shows, if its layout is over the cockpit and there is one.
std::unique_ptr<cockpit_panel> window_panel(const window_pages_layout& layout,
                                            const cockpit_panel::assets& cockpit,
                                            const content::palette& palette,
                                            const instrument_readings& readings);

} // namespace starspeed::games::screens
