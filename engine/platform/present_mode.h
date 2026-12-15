#pragma once
// Which way the GPU executor's swapchain presents its pictures, from what the player asked for
// (vsync on, or low latency) and what the window and device can do. No SDL here, so that the
// choice is testable everywhere; the platform layer asks the device which modes the window has
// and sets the one chosen.
//
// Vsync is FIFO (each picture waits for the display's refresh; every Vulkan device has it). Low
// latency is immediate (a picture is shown at once and may tear), else mailbox (the newest picture
// is shown at the next refresh and none waits), else FIFO, the one mode every device has: the
// pictures then wait for the refresh although low latency was asked for. Where vsync is asked for
// and FIFO cannot be had, mailbox, which never tears but does not wait (the loop then paces the
// pictures by its own clock), else immediate.

namespace starspeed::platform {

/// The swapchain's present modes, as SDL's GPU API names them.
enum class present_mode { vsync, mailbox, immediate };

/// The modes the window has on the device.
struct present_modes {
    bool vsync = true;
    bool mailbox = false;
    bool immediate = false;
};

/// The mode chosen, and whether a present in it waits for the display's refresh (only FIFO does:
/// where it does not, the loop paces the pictures by its clock).
struct present_choice {
    present_mode mode = present_mode::vsync;
    bool waits = true;
    friend bool operator==(const present_choice&, const present_choice&) = default;
};

/// The mode for `vsync_wanted` among the modes the window has (see above). Where it has none of
/// them, FIFO is asked for anyway (it is the mode every device has; setting it fails if not).
present_choice choose_present_mode(bool vsync_wanted, const present_modes& has);

/// The mode's name, as the log says it ("vsync", "mailbox", "immediate").
const char* present_mode_name(present_mode mode);

} // namespace starspeed::platform
