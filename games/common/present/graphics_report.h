#pragma once
/// What the game says of the path it draws on (the GPU or the software painter), and the frame-time
/// readout the player can switch on.

#include "content/content.h"
#include "render/gpu_surface.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace starspeed::games::present {

/// Why the software painter is in use, in a few words, from what went wrong in making the GPU: no
/// message is "unknown", one that names no Vulkan device "no vulkan device", any other "device
/// creation failed".
std::string software_reason(std::string_view creation_error);

/// Whether the software path is forced: by the command-line flag, or by an environment variable
/// that is set to something other than empty, "0", "false", "no" or "off" (in any case).
bool software_forced(bool flag, const char* environment_value);

/// The path as the log and the settings menu tell it: "vulkan, <device>, <driver>" with a working
/// `gpu`; "software (<reason>)" without one, or "software (device lost)" with one that has been
/// lost.
std::string graphics_path(const render::gpu_surface* gpu, std::string_view why_software);

/// "graphics: " and the path.
std::string graphics_line(const render::gpu_surface* gpu, std::string_view why_software);

/// `text` cut to at most `most` characters, with "..." in place of what is cut (a `most` under 3
/// just cuts it).
std::string ellipsize(std::string_view text, std::size_t most);

/// `text` cut so that it is at most `pixels` wide drawn in `font` (the font's real glyph widths,
/// in units), with "..." in place of what is cut. Text that fits is returned as it is; when not
/// even the dots fit, as many of them as do (none, when not one does).
std::string ellipsize_to_width(std::string_view text, const content::font& font, int pixels);

/// The times of the frames of the last second, for the readout.
class frame_meter {
public:
    /// One pass of the loop, ending at `now`: its whole length, and the parts of it spent on the
    /// simulation, drawing the picture, and presenting it (all in nanoseconds).
    void add(std::uint64_t now, std::uint64_t frame, std::uint64_t simulation,
             std::uint64_t drawing, std::uint64_t present);
    void clear() { samples_.clear(); }
    bool empty() const { return samples_.empty(); }

    /// The readout's lines for the path `path` (see `graphics_path`); empty before a first frame.
    std::string text_lines(std::string_view path) const;

    double average_frame_ms() const;
    /// Frames per second over the last second: the gaps between the frames held, divided by the
    /// time from the first to the last (0 with fewer than two frames).
    double average_fps() const;
    double worst_frame_ms() const;

private:
    struct sample {
        std::uint64_t at, frame, simulation, drawing, present;
    };
    std::deque<sample> samples_;
};

} // namespace starspeed::games::present
