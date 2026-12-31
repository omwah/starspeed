#pragma once
/// A frame as the screens drew it, told in its layers: what was on the screen when the meshes were
/// put in (the under planes), the meshes (a layer of them, with the painters' passes still to be
/// drawn on it), and what was drawn after them (the over planes, with what each of their pixels
/// holds). An executor makes the picture of it: the software executor here makes the picture the
/// two-plane renderer makes, byte for byte.

#include "content/content.h"
#include "render/gpu_surface.h"
#include "render/renderer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::render {

/// The numbers of samples a pixel a layer of meshes may be drawn with to smooth its edges (one: not
/// smoothed). A GPU adds up at most this many (the sums are whole numbers in half floats).
inline constexpr int most_samples = 8;

/// Where sample `sample` of `samples` (from 0) looks at a pixel, in parts of the pixel from its
/// middle, across and down. One sample is at the middle. Four and eight are the usual places of
/// so many samples: no two in one row or column of them, so that an edge nearly upright or level
/// is shown in as many steps as there are samples; their mean is the middle, so nothing is moved.
/// (Any other number of them, which only a measure asks for, is spread evenly over the pixel.)
std::array<double, 2> sample_place(int sample, int samples);

/// The meshes of a frame: an RGBA picture of the page's pixels, clear (alpha 0) where no mesh is,
/// and the passes still to be drawn on it. A painter appends a pass (its draws as a GPU takes them,
/// and how it is drawn); the passes are drawn on the picture in the order they came, each once,
/// when the picture is asked for.
///
/// A layer started with several samples a pixel (`start`) smooths the meshes' edges: the passes
/// are drawn once for each sample, on a clear picture of their own, each pass made for its sample
/// (`pass::sample`: placed a part of a pixel aside, `sample_place`), and the layer's picture is the
/// mean of those: a pixel's colour the mean of the samples that drew on it, and its alpha the share
/// of them, so that an edge is laid over what is behind it by as much of the pixel as it covers.
class mesh_layer {
public:
    struct pass;
    /// Draws a pass on the layer's pixels (`width` x `height`, four bytes a pixel), as the painter
    /// that made it draws. `depth` is room it may use (it sizes it itself). Passes that are not of
    /// a GPU (`on_gpu`) are drawn on several threads at once in a layer of several samples, each
    /// thread on pixels and with room of its own: they only read what they share. A painting may
    /// itself share its rows among threads (`core::share_work`).
    using painting = std::function<void(const pass& self, std::uint8_t* rgba, int width, int height,
                                        std::vector<float>& depth)>;
    struct pass {
        rect scissor{};              ///< the pixels of the layer it draws in
        std::vector<gpu_draw> draws; ///< what a GPU draws for it (none: it is drawn on the CPU)
        painting paint;
        /// Whether a GPU may draw the whole pass from `draws` and `glows` in place of `paint`
        /// (each draw's pixels laid over the layer opaque, with a depth of the pass's own, then
        /// the glows), as the GPU painter's passes are; false where only `paint` draws it.
        bool on_gpu = false;
        std::vector<gpu_glow> glows{}; ///< the lamps' glows, for a GPU that draws the pass
        /// Whether it draws palette indices rather than colours: an index in red, alpha 255 where
        /// it draws and 0 elsewhere, from `paint` and `draws` alike (the original games' models
        /// drawn as meshes). A layer of nothing else (`indices_only`) is laid on a renderer's
        /// planes as indices, which follow the palette as any drawn there do; among passes of
        /// colours its pixels are laid on in the layer's palette (`palette`).
        bool indices = false;
        /// Of a layer of several samples: the sample it is drawn in (from 0), or -1: in each.
        int sample = -1;
        /// Drawn once over the finished layer (of several samples, over their mean), in their
        /// order, each hidden where this pass drew something nearer: of a layer of several
        /// samples, given with the pass of one of them.
        std::vector<gpu_particle> particles{};
        /// Its panes of glass, drawn as the particles are, before them: once, and hidden where the
        /// pass drew something nearer. They hide nothing: neither each other nor a particle.
        std::vector<gpu_pane> panes{};
        /// Whether it draws no mesh, only its particles: nothing hides them, and `paint` (which
        /// does nothing) need not leave any depths.
        bool particles_alone = false;
        bool in_sample(int s) const { return sample < 0 || sample == s; }
    };
    /// Draws the whole of a layer at once, its picture (of several samples, their mean) written to
    /// `rgba` (the layer's size, four bytes a pixel); false where it could not, with nothing
    /// written.
    using whole_drawing = std::function<bool(const mesh_layer& self, std::uint8_t* rgba)>;

    /// Makes it `width` x `height` pixels (none below 0), clear, with no passes, `samples` samples
    /// a pixel (at least 1). Its memory is kept, so that a layer started each frame is not made
    /// anew.
    void start(int width, int height, int samples = 1);
    int samples() const { return samples_; }
    /// Has a layer whose every pass a GPU may draw (`all_on_gpu`) drawn whole by `draw`; where that
    /// cannot, by the passes themselves, sample by sample. Held until the
    /// layer is started again.
    void draw_whole_with(whole_drawing draw) { whole_ = std::move(draw); }
    int width() const { return picture_.width; }
    int height() const { return picture_.height; }
    /// Its pixels as they are now, for a painter's passes to draw on (null when it has none). A
    /// painter given the layer draws only through passes: what is written here at once is not
    /// seen by a GPU that draws the layer itself (`all_on_gpu`); use `fill` for that.
    std::uint8_t* pixels() { return picture_.pixels.empty() ? nullptr : picture_.pixels.data(); }
    /// Lays one colour, `rgba` with its alpha, on every pixel at once (a fade over the frame):
    /// the layer is then no longer one a GPU may draw from its passes alone.
    void fill(const std::array<std::uint8_t, 4>& rgba);

    /// Adds a pass, to be drawn after those added before it.
    void add(pass p) { passes_.push_back(std::move(p)); }
    /// The passes not yet drawn, in order.
    std::span<const pass> passes() const { return passes_; }
    /// The palette a pass of indices is shown in: the palette in force where the layer was put in
    /// (each renderer's `place_layer` sets it, before the picture is asked for).
    void set_palette(const content::palette& pal) { palette_ = pal; }
    const content::palette& palette() const { return palette_; }
    /// Whether a GPU can draw the whole layer itself: its pixels are as `start` left them (no pass
    /// has been drawn on them; a painter given the layer draws only through passes) and every
    /// pass is one a GPU may draw (`pass::on_gpu`). The passes are then left to be drawn here too,
    /// should the picture be asked for after.
    bool all_on_gpu() const;

    /// Whether the layer holds palette indices alone: it has passes, all of indices, and nothing
    /// else was drawn on it (or they were drawn by `index_picture`), a sample a pixel.
    bool indices_only() const;
    /// The picture of a layer of indices alone: each pixel drawn holds its index in red with alpha
    /// 255, the others are clear. Its passes are drawn, each once.
    const content::image& index_picture();
    /// The same picture into `out`; this layer is left as it is.
    void paint_indices_into(content::image& out) const;

    /// The picture with every pass drawn on it.
    const content::image& picture();
    /// The same picture into `out`; this layer is left as it is (its passes are drawn again, on
    /// the copy).
    void paint_into(content::image& out) const;

private:
    /// The picture panes and particles are drawn on before they are laid over the layer: of its
    /// size, and clear but in `box`, what of it is drawn on.
    struct particle_picture {
        std::vector<std::uint8_t> rgba;
        rect box{};
    };
    /// A sample drawn on its own, and the room its passes are drawn with.
    struct sample_picture {
        std::vector<std::uint8_t> rgba;
        std::vector<float> depth;
        std::vector<std::uint8_t> scratch;
        particle_picture particles;
    };
    /// The mean of the passes' samples, into `rgba`; `drawn` is the room the samples are drawn in.
    void paint_samples(std::uint8_t* rgba, std::vector<sample_picture>& drawn) const;

    /// Draws the panes and particles of `p` on `particles`, just after `p` itself, which left its
    /// own depths in `depth`: a later pass leaves others there.
    void paint_particles_of(const pass& p, const std::vector<float>& depth,
                            particle_picture& particles) const;
    /// Lays them over `rgba`, a picture of the layer's size.
    void lay_particles_of(particle_picture& particles, std::uint8_t* rgba) const;

    content::image picture_;
    particle_picture particles_;
    int samples_ = 1;
    whole_drawing whole_;
    std::vector<pass> passes_;
    std::vector<float> depth_;
    std::vector<sample_picture> drawn_; ///< the samples, of a layer of several (kept, as the rest)
    std::vector<std::uint8_t> indices_; ///< where a pass of indices is drawn before it is laid on
    content::palette palette_{};
    bool painted_ = false; ///< a pass has been drawn on the pixels since `start`
    bool holds_indices_ = false; ///< the pixels drawn are indices (`index_picture`)
};

/// What has been drawn on a pixel of the over planes since the meshes were put in.
enum class cover : std::uint8_t {
    none = 0,              ///< nothing: it shows what is under it
    index = 1,             ///< its index and mark (its colour is what is under it)
    blends = 2,            ///< only colours laid partly over it: they wait for what is under it
    blends_then_index = 3, ///< colours laid partly over it, then its index and mark
    whole = 4,             ///< its index, mark and colour
};

/// A colour laid partly over a pixel of the over planes that held nothing of its own: it is
/// blended with what is under it once that is known.
struct pending_blend {
    std::size_t at = 0;                 ///< the pixel, row-major
    std::array<std::uint8_t, 4> rgba{}; ///< the colour and its coverage (1 to 254)
};

/// Where a layer of meshes lands on a page: the part of it that falls on the page.
struct layer_place {
    int x = 0, y = 0;           ///< the page's pixel the part's first pixel lands on
    int from_x = 0, from_y = 0; ///< the part's first pixel in the layer
    int w = 0, h = 0;           ///< the part's size, in pixels
};

/// Three planes of a page at its pixels: a palette index a pixel, a mark a pixel (1: it shows its
/// index, 0: its colour), and four bytes of colour a pixel.
struct plane_view {
    std::span<const std::uint8_t> index, marks, rgba;
};

/// The three planes of a page to be written, `width` x `height` pixels.
struct plane_refs {
    std::uint8_t* index = nullptr;
    std::uint8_t* marks = nullptr;
    std::uint8_t* rgba = nullptr;
    int width = 0, height = 0;
};

/// A stroke of a brush a GPU draws: the units from the one whose middle is at (`x0`, `y0`) to the
/// one whose middle is at (`x1`, `y1`), one unit thick and both ends included (a dot where the two
/// are the same), in `colour` (`ink::number`: a palette entry, or a colour of its own). The places
/// are told in the screen's units and may lie between them: a GPU draws the stroke there, at its
/// own pixels, each pixel covered by as much of it as falls on the pixel.
struct brush_stroke {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::uint32_t colour = 0;
};
static_assert(sizeof(brush_stroke) == 20);

/// The strokes drawn inside one window of the screen (`clip`, in units): `count` of them from the
/// `first`.
struct brush_batch {
    rect clip{};
    std::uint32_t first = 0, count = 0;
};

/// Strokes in the order drawn, in batches by the window each is cut to.
struct brush_strokes {
    std::vector<brush_stroke> strokes;
    std::vector<brush_batch> batches;
    void clear() {
        strokes.clear();
        batches.clear();
    }
    bool empty() const { return strokes.empty(); }
    /// Adds a stroke cut to `clip` (a batch begun where the last one's window is another).
    void add(const rect& clip, const brush_stroke& s);
};

/// The world's brushes of a frame (the stars and the dust of a view), kept for a GPU to draw: the
/// renderer leaves the pixels they may show on open (`open_pixel`) in the planes it keeps them
/// in, and a GPU draws the strokes on those pixels alone, over what the pixel's index shows. On
/// the processor each open pixel takes its unit's entry of `colours` instead (`resolve_world`),
/// which is the picture the brushes drawn at once make, byte for byte.
struct world_brushes {
    brush_strokes strokes;
    rect units{}; ///< the units (of the screen) the open pixels may be in
    /// A byte a unit of `units`, row-major: 1 where the unit is open for the brushes.
    std::vector<std::uint8_t> open;
    /// A byte a unit of `units`: the index an open pixel of it takes on the processor (0: its own,
    /// as a clear pixel of an indexed picture leaves it).
    std::vector<std::uint8_t> colours;
    void clear() {
        strokes.clear();
        units = {};
        open.clear();
        colours.clear();
    }
};

/// Whether a pixel of the planes is open for the world's brushes: its mark 0 and its colour wholly
/// clear, which no drawing leaves (a pixel that shows its colour has it opaque).
inline bool open_pixel(std::uint8_t mark, const std::uint8_t* rgba) {
    return mark == 0 && rgba[3] == 0;
}

/// Paints the world's brushes on `planes` as the processor draws them, `pixels_per_unit` pixels to
/// a unit: each open pixel inside `w.units` takes its unit's colour (where it is not 0) and its
/// mark, and is open no longer.
void resolve_world(const plane_refs& planes, int pixels_per_unit, const world_brushes& w);
/// The same for the one pixel `at` (row-major) of `planes`, where it is open.
void resolve_world_pixel(const plane_refs& planes, int pixels_per_unit, const world_brushes& w,
                         std::size_t at);

/// A dot or a line drawn into a window over the layer of meshes before anything else is drawn
/// over it (the effects of blows: flashes, sparks, bursts), as the renderer's `plot` or `line`
/// draws it.
struct effect_call {
    view v{};
    pen p{};
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool line = false;
};

/// The effects kept for a GPU to draw over the layer of meshes and under the over planes: the
/// calls, as the processor draws them (`replay_effects`), and the strokes a GPU draws for them.
struct effect_brushes {
    std::vector<effect_call> calls;
    brush_strokes strokes;
    void clear() {
        calls.clear();
        strokes.clear();
    }
    bool empty() const { return calls.empty(); }
};

/// Draws the calls of `e` on `planes`, `pixels_per_unit` pixels to a unit, as the two-plane
/// renderer draws them: each unit a block of pixels, its index and mark written.
void replay_effects(const plane_refs& planes, int pixels_per_unit, const effect_brushes& e);

/// A frame as a renderer describes it: good until the renderer draws again.
struct frame {
    int width = 0, height = 0; ///< in pixels
    /// The whole picture, from a renderer that keeps no planes (the indexed renderer): nothing else
    /// is told then.
    const content::image* picture = nullptr;
    content::palette palette{}; ///< what the index planes are shown in
    /// The screen's planes: all of it when no meshes were put in, else as it was when they were.
    plane_view under;
    /// The meshes and where they go (none: under is the whole frame), and the palette in force
    /// when they were put in (a partly clear pixel of them is blended with what it shows then). A
    /// layer of indices alone (`mesh_layer::indices_only`) is laid on the under planes as indices,
    /// shown in the frame's palette.
    /// Not const, so that an executor may draw the layer's passes on it (`draw_layer_passes`).
    mesh_layer* meshes = nullptr;
    layer_place meshes_at{};
    content::palette meshes_palette{};
    /// What was drawn after the meshes, with what each pixel holds and the colours waiting to be
    /// laid on what is under them (in the order drawn). Only rows `over_top` to `over_bottom - 1`
    /// hold anything.
    plane_view over;
    std::span<const cover> covers;
    std::span<const pending_blend> blends;
    int over_top = 0, over_bottom = 0;
    /// Pixels of the picture to a unit of the screen's space (for the brushes below).
    int pixels_per_unit = 1;
    /// The world's brushes, where the renderer kept them (null: none): their open pixels are in
    /// the under planes.
    const world_brushes* world = nullptr;
    /// The effects drawn first over the meshes, where the renderer kept them (null: none; only
    /// with meshes).
    const effect_brushes* effects = nullptr;
};

/// Lays colour `c` (r, g, b, a; a not 0) over a pixel of planes: an opaque one replaces it, one
/// partly clear is blended with what it shows now (its index in `pal`, or its colour); the pixel
/// then shows its colour.
void blend_into(std::uint8_t& index, std::uint8_t& mark, std::uint8_t* rgba, const std::uint8_t* c,
                const content::palette& pal);

/// Draws a pixel of planes with `p`: by its entry the pixel then shows its index, by a colour of
/// its own that colour.
inline void pen_into(std::uint8_t& index, std::uint8_t& mark, std::uint8_t* rgba, const pen& p) {
    if (p.color.is_own()) {
        const auto c = p.color.own();
        rgba[0] = c.r, rgba[1] = c.g, rgba[2] = c.b, rgba[3] = 255;
        index = 0;
        mark = 0;
        return;
    }
    const auto entry = p.color.entry();
    switch (p.op) {
    case color_op::replace:
        index = entry;
        break;
    case color_op::bit_and:
        index &= entry;
        break;
    case color_op::bit_or:
        index |= entry;
        break;
    case color_op::bit_xor:
        index ^= entry;
        break;
    }
    mark = 1;
}

/// The place of a layer `layer_w` x `layer_h` pixels drawn with its top-left at pixel (`x`, `y`)
/// of the window `fine` (told in pixels: its origin, and its extent from there; sized), on a page
/// `page_w` x `page_h`. None where none of it is inside the window; a part of no pixels where what
/// is inside lies off the page.
std::optional<layer_place> place_of_layer(const view& fine, int x, int y, int layer_w, int layer_h,
                                          int page_w, int page_h);

/// Calls `lay(at, y, colour)` for each pixel of `layer` (RGBA) that `place` puts on a page
/// `page_w` pixels across and that has any coverage: `at` the page's pixel (row-major), `y` its
/// row, `colour` the layer's four bytes. Rows top to bottom, each left to right.
template <class Lay>
void for_layer_pixels(const content::image& layer, const layer_place& place, int page_w,
                      Lay&& lay) {
    for (int r = 0; r < place.h; ++r) {
        const int py = place.y + r;
        const std::uint8_t* src =
            layer.pixels.data() +
            (static_cast<std::size_t>(place.from_y + r) * static_cast<std::size_t>(layer.width) +
             static_cast<std::size_t>(place.from_x)) *
                4;
        const std::size_t row = static_cast<std::size_t>(py) * static_cast<std::size_t>(page_w) +
                                static_cast<std::size_t>(place.x);
        for (int n = 0; n < place.w; ++n, src += 4)
            if (src[3] != 0)
                lay(row + static_cast<std::size_t>(n), py, src);
    }
}

/// Lays a picture of indices (`mesh_layer::index_picture`) on `page` at `place`: each pixel drawn
/// writes its index and mark, as drawing by index does.
void lay_indices(const plane_refs& page, const content::image& layer, const layer_place& place);

/// Lays the over planes of `f` on `page` (the frame's under planes with its meshes on them): the
/// colours waiting there are blended with what is under them, in the order they were drawn, in the
/// frame's palette; then what each pixel holds of its own is written.
void merge_over(const plane_refs& page, const frame& f);

/// Planes `width` x `height` composited into `out` (kept in place: resized, not made again): each
/// pixel in its palette colour or its own, opaque; black where the planes hold no pixel (they may
/// be shorter than the frame).
void composite_planes(int width, int height, std::span<const std::uint8_t> index,
                      std::span<const std::uint8_t> marks, std::span<const std::uint8_t> rgba,
                      const content::palette& pal, content::image& out);

/// The software executor: the picture of `f` into `out`, as the renderer that described it would
/// make it (copies of the under planes with the world's brushes painted on them, the meshes painted
/// and laid on them, the effects drawn over those, the over planes laid over that, composited). The
/// frame and its meshes are left as they are.
void execute_software(const frame& f, content::image& out);

/// Draws the passes still to be drawn on `f`'s layer of meshes, each once, on the layer itself
/// (`mesh_layer::picture`): what the renderer does when it makes the frame whole, done where an
/// executor takes the layer's picture as it is (the GPU executor). A pass the GPU draws holds the
/// device's meshes and pictures by number, so it is drawn before the next tick or screen change.
/// Nothing where the frame has no layer or its passes are drawn already. Where one of them is not
/// one a GPU may draw (it is drawn on the processor alone: the software painter's, or the mask a
/// body's fade cuts), the picture being measured counts it (`core::count_cpu_layer`). An executor
/// that draws the layer on the GPU itself (`mesh_layer::all_on_gpu`) does not call this.
void draw_layer_passes(const frame& f);

} // namespace starspeed::render
