#pragma once
/// Where the time of drawing and presenting a picture goes, stage by stage, for the frame-time
/// readout (F3) and the STARSPEED_TICK_STATS log. It only measures: nothing it holds is read by
/// the simulation, the pictures or their hashes.
///
/// A picture's work is measured between `stages_begin` and `stages_end`. A `stage_scope` names the
/// stage the code inside it belongs to; scopes nest, and each stage is given only the time spent in
/// it and not in a stage nested in it, so that the stages of a picture add up to the time from the
/// beginning to the end. What no scope names is `stage::screen` (the screens' own 2D drawing).
///
/// Off (no picture being measured), a scope costs a test of one flag and reads no clock.

#include <array>
#include <cstddef>
#include <cstdint>

namespace starspeed::core {

/// The stages of a picture, in the order they mostly come in.
enum class stage : std::uint8_t {
    screen,        ///< the screens' 2D drawing (panels, HUD, text, pages): what no other stage names
    world,         ///< the cockpit's world picture (stars, sky, dust, original models) and its copy to the page
    mesh_build,    ///< a mesh painter placing meshes and building their draws (the GPU's)
    mesh_paint,    ///< the software mesh painter's triangles
    mesh_submit,   ///< recording the GPU's pass and handing it over
    mesh_wait,     ///< waiting for the GPU to have drawn the layer and copied it out
    mesh_read,     ///< mapping the read-back layer and copying it into a picture (only where a picture of the layer is asked for)
    mesh_copy,     ///< the read-back layer laid over the screen's mesh layer from the memory it was read into
    mesh_glows,    ///< the lamps' glows
    layer_blend,   ///< the mesh layer laid over the page (where a renderer keeps it with the frame, when the frame is made whole)
    composite,     ///< the page made into the picture (screen_image)
    to_rgba,       ///< the picture made RGBA for the window (nothing now, except where the texture cannot be locked)
    upload,        ///< the picture written into the window's texture
    present,       ///< the texture drawn to the window and the window presented
    frame_upload,  ///< the GPU executor: the rows of the frame's planes that changed, its palettes and waiting colours sent
    frame_compose, ///< the GPU executor: the passes that make the picture recorded
    frame_present, ///< the GPU executor: the swapchain's picture had (with vsync on, the wait for the refresh), the picture shown on it, handed over
    frame_compare, ///< the GPU executor: each row of the frame's planes compared with the copy of what its texture holds (out of frame_upload)
    frame_meshes,  ///< the GPU executor: the layer of meshes drawn in the frame's command buffer (its passes' draws and glows recorded)
    count
};

inline constexpr std::size_t stage_count = static_cast<std::size_t>(stage::count);

/// A short name of a stage, for the log ("screen", "world", "mesh build", ...).
const char* stage_name(stage s);

/// What a picture cost: nanoseconds in each stage, and the bytes sent to and read back from the
/// GPU (or the window's texture) for it; and, for pictures the GPU executor made, whether the
/// frame's layer of meshes held a pass drawn on the processor (1) or not (0).
struct stage_totals {
    std::array<std::uint64_t, stage_count> ns{};
    std::uint64_t uploaded = 0;
    std::uint64_t read_back = 0;
    std::uint64_t cpu_layers = 0;

    std::uint64_t at(stage s) const { return ns[static_cast<std::size_t>(s)]; }
    /// The time of all the stages together.
    std::uint64_t total() const;
    stage_totals& operator+=(const stage_totals& other);
};

namespace detail {
/// (Of the thread that measures the picture: what other threads do for it is the time the measuring
/// thread waits for them.)
inline thread_local bool stages_running = false;
void enter_stage(stage s);
void leave_stage();
} // namespace detail

/// Whether a picture is being measured.
inline bool stages_on() { return detail::stages_running; }

/// The clock the stages are measured by, in nanoseconds (std::chrono::steady_clock by default; a
/// test gives its own). Null puts the default back.
using stage_clock = std::uint64_t (*)();
void set_stage_clock(stage_clock clock);

/// Begins measuring a picture: what follows is `stage::screen` until a scope says otherwise.
void stages_begin();
/// Ends it and returns what it cost (all zero if it was not begun). Scopes still open are closed.
stage_totals stages_end();

namespace detail {
void add_uploaded(std::uint64_t bytes);
void add_read_back(std::uint64_t bytes);
void add_cpu_layer();
} // namespace detail

/// Bytes sent to the GPU or the window's texture, and read back from the GPU, for the picture
/// being measured (nothing while none is).
inline void count_uploaded(std::uint64_t bytes) {
    if (stages_on())
        detail::add_uploaded(bytes);
}
inline void count_read_back(std::uint64_t bytes) {
    if (stages_on())
        detail::add_read_back(bytes);
}
/// The picture being measured was made by the GPU executor from a layer of meshes with a pass
/// drawn on the processor (nothing while none is measured).
inline void count_cpu_layer() {
    if (stages_on())
        detail::add_cpu_layer();
}

/// What the pictures drawn since the counts were last taken were given to draw: the bodies with a
/// mesh, their parts and their triangles, as handed to whichever painter draws them, and whether
/// any of the pictures asked for smoothed edges. Counted always, on the thread that draws; nothing
/// drawn reads it. (What tells a picture that lost a model from one that is only quicker.)
struct submitted_counts {
    std::uint64_t bodies = 0;
    std::uint64_t draws = 0;
    std::uint64_t triangles = 0;
    bool smoothable = false;
    friend bool operator==(const submitted_counts&, const submitted_counts&) = default;
};

namespace detail {
inline thread_local submitted_counts submitted;
} // namespace detail

/// One body drawn, of `draws` parts and `triangles` triangles.
inline void count_body(std::uint64_t draws, std::uint64_t triangles) {
    ++detail::submitted.bodies;
    detail::submitted.draws += draws;
    detail::submitted.triangles += triangles;
}
/// A picture whose meshes the setting of smoothed edges changes.
inline void note_smoothable() {
    detail::submitted.smoothable = true;
}
/// The counts since the last call, which starts them again.
inline submitted_counts take_submitted() {
    const auto out = detail::submitted;
    detail::submitted = {};
    return out;
}

/// The code from here to the end of the scope (or to `end()`) is in stage `s`.
class stage_scope {
public:
    explicit stage_scope(stage s) : open_(stages_on()) {
        if (open_)
            detail::enter_stage(s);
    }
    ~stage_scope() { end(); }
    /// Ends the scope before its end.
    void end() {
        if (open_) {
            open_ = false;
            detail::leave_stage();
        }
    }
    stage_scope(const stage_scope&) = delete;
    stage_scope& operator=(const stage_scope&) = delete;

private:
    bool open_;
};

} // namespace starspeed::core
