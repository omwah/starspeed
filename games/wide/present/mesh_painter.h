#pragma once
/// The painters of new models (meshes, from glTF): on the GPU, or in software where there is none.
/// Both place a mesh as the original's renderer places a model, from the game's camera, zoom,
/// window and pixel shape, so that what the game works out in whole numbers (the target's bracket)
/// falls where the mesh is drawn.

#include "games/common/present/presentation.h"
#include "render/gpu_surface.h"
#include "render/pattern.h"
#include "render/surface.h"
#include "wide/formats/gltf_read.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace starspeed::games::present {

struct mesh_rig; // (mesh_pose.h)

/// A model made of meshes, ready to draw: its points in the game's model space (a unit of the
/// model is a unit of the original models; x across, y and z as theirs).
struct mesh_model {
    /// What a part has for its points that nothing holds (see `mesh_rig`).
    static constexpr std::uint32_t not_held = static_cast<std::uint32_t>(-1);
    /// A lamp of a part (`glow_each_lamp`): its triangles that meet at their corners.
    struct mesh_lamp {
        std::vector<std::uint32_t> triangles; ///< the first index of each, in the part's indices
        std::array<float, 3> lo{}, hi{};      ///< the box about it
        /// Points on its own faces, spread over it: the lamp is in sight where the pixel of one
        /// of them shows its colour (the middle of its box may lie off it: an arc, a ring, an L).
        std::array<std::array<float, 3>, 4> sights{};
    };
    /// One surface of the model and the triangles that have it.
    struct part : render::surface {
        std::vector<render::gpu_vertex> points;
        std::vector<std::uint32_t> indices; ///< three a triangle
        int texture = -1;                   ///< in `textures`, or -1
        /// What the software painter, which paints no pictures, has of the one a glTF model gives
        /// the part: for each triangle the colour its stretch of the picture comes to (red, green
        /// and blue, 0 to 1), which the base colour is multiplied by, and how much of the triangle
        /// is there (0 to 1: one of which less than half is left is not painted). Empty: nothing.
        std::vector<std::array<float, 4>> faces;
        /// Above 0: the picture cuts holes in the part (`render::gpu_draw::cutoff`).
        float cutoff = 0;
        /// A lamp's glow colour (the emissive factor's, or the base colour where that is black
        /// and white).
        std::array<float, 3> glow{0, 0, 0};
        /// How many layers the part's faces lie over others of the model (0: none, at most
        /// `most_raised`): each layer is tested `raised_depth` nearer in the depth both painters
        /// keep, so that a face lying a little over another (a window on a hull) is not lost in
        /// the depth's rounding far away (see `raise_decals`).
        int raised = 0;
        /// The pattern laid on it and the marking its faces have (`surface_looks.h`), in `patterns`,
        /// or -1; how the pattern is laid, and how far it goes at the most (0 to 1). `points` hold
        /// the places on the pattern (`s`, `t`) and on the marking (`u`, `v`).
        int pattern = -1, mark = -1;
        render::pattern_lay lay = render::pattern_lay::faces;
        float strength = 0;
        /// Of a pane of glass (`panes`): how much of what is behind it its colour covers, looked
        /// at straight on (0 to 1).
        float glass = 0;
        /// Where its glows are drawn one to a lamp, its lamps (empty: a glow to each triangle).
        std::vector<mesh_lamp> lamps;
        /// The lamps of the model whose glass this is, a bit each (`find_glass`; 0: none's). It is
        /// as bright as the brightest of them (`draw_object::lamps`), and dark while all are out.
        std::uint32_t lit_by = 0;
        /// How its points are held by the model's parts and joints, in `rig`: all of them one way,
        /// or (of a mesh a skin bends) each its own, in `holds`.
        std::uint32_t hold = not_held;
        std::vector<std::uint32_t> holds;
        /// How the shapes of the model move each of its points, in `rig` (`mesh_rig::shifts_from`),
        /// or `not_held` for a point that none moves (empty: none moves any).
        std::vector<std::uint32_t> shifts;
    };
    /// The box about all its points, in model space, and the radius of the sphere about the box's
    /// middle that holds them.
    struct mesh_box {
        std::array<float, 3> lo{}, hi{};
        float radius = 0;
    };
    std::vector<part> parts;
    /// Its parts of glass (`glaze`): see-through, tinted in their colour (see `add_panes`). They
    /// are no part of the rest: they are no surface that hides or shadows anything, wear nothing,
    /// and are left out where glass is not shown.
    std::vector<part> panes;
    /// Set by `make_mesh_model` (and `bound_mesh`): the painters leave out a model whose box is
    /// wholly outside the picture. Without it they work through every triangle. A model whose
    /// points are moved afterwards is to be bounded again.
    std::optional<mesh_box> box;
    /// Its surface closes on itself everywhere, each face's corners running anticlockwise as seen
    /// from outside: both painters leave out the faces turned away from the eye, while all of its
    /// box is in front of what the original draws (a model the eye may be inside shows all its
    /// faces). Needs `box`.
    bool closed = false;
    /// A smooth ball painted from a picture (`make_ball_model`): its radius in model units, about
    /// the model's origin. The software painter draws it pixel by pixel and the GPU's from the
    /// model's one part, looking the colours up in `textures`, which are the picture's levels
    /// (`ball_levels`), the largest first.
    std::optional<float> ball;
    /// Of a ball whose picture is in full colour: the part of its colours that its night side
    /// shows, 0 to 1.
    float ball_night = render::ambient_light;
    std::vector<content::image> textures; ///< RGBA pictures
    /// The patterns and markings its parts have (shared by the models that have the same).
    std::vector<std::shared_ptr<const render::pattern>> patterns;
    /// How the glows of its lamps are drawn.
    render::glow_look glows{};
    /// What its parts and joints hold of it, for posing it (null: nothing of it can be posed).
    std::shared_ptr<mesh_rig> rig;
    /// Coarser forms of it, each shown under fewer pixels than the one before it (`detail_of`).
    /// The painters draw one in its place; what the model covers (`extent_of`) is its own.
    /// (No initialiser here: `mesh_level` holds a `mesh_model`, so it is not whole yet, and Clang
    /// takes `{}` to ask for that.)
    std::vector<struct mesh_level> levels;
};

/// A coarser form of a model, drawn in its place while the model's radius on the picture is under
/// `under` pixels.
struct mesh_level {
    mesh_model model;
    float under = 0;
};

/// How much over a level's limit a model's radius is to be before the finer form comes back.
inline constexpr double level_return = 1.15;

/// The depth (as both painters keep it, see `screen_point`) a face is tested nearer by for each
/// layer it is raised (`mesh_model::part::raised`): 2^-23. In units of the world that is about
/// 6e-8 times the square of the distance from the eye: a hundredth of a unit at 400 units, 54
/// units at 30,000, 216 at 60,000 (the farthest a body of the scenery is drawn at; one farther is
/// drawn nearer and smaller) and 483 at 90,000. A surface nearer than that in front of a raised
/// face may be drawn behind it. (It was two of the steps the depth took between a half and one when
/// it was kept from 0 near to 1 far, the least that beat that rounding; the depth is finer now, and
/// the raise is as it was.) A GPU whose depth is 16 bits (`render::gpu_surface::depth_bits`) raises
/// nothing: its steps are 256 times as long.
///
/// Only a face turned to the eye is raised. One turned away lies behind the surface it is on, and
/// raised it would show through the edge of whatever of its model is a little in front of it: the
/// lamps on the far side of the ark's ring, 300 units of raise at 90,000 units off, showed as
/// specks of light on the near side.
inline constexpr double raised_depth = 1.0 / 8388608.0;
/// The most layers a face is raised.
inline constexpr int most_raised = 2;

struct mesh_placement;

/// The radius in pixels of the sphere about `model`'s box, placed so; without a box, or with its
/// middle nearer than the original draws, larger than any limit.
double radius_on_picture(const mesh_model& model, const mesh_placement& place);

/// The form of `model` to draw at `radius` pixels where `was` was last drawn: 0 the model itself,
/// n its `levels[n - 1]`. A coarser form is taken as soon as the radius is under its limit; a finer
/// one only once the radius is `level_return` times the limit that was passed.
std::size_t detail_of(const mesh_model& model, double radius, std::size_t was);

/// Finds the faces of `model` that lie over a face of another part (facing the same way, every
/// corner in front of that face's plane by more than nothing and no more than `gap` units, and
/// covering some of it, by more than an edge, as seen along its normal: a window or a lamp on a
/// hull), and raises each one layer above the highest face it lies over (at most `most_raised`),
/// splitting a part whose faces are raised differently into a part for each layer; the faces of a
/// lamp taken as one (`glow_each_lamp`) are raised together, as high as the highest of them, so a
/// lamp stays whole. Nothing is moved: only the depth the painters test changes. A `gap` of 0 or
/// less changes nothing. The faces are found through a grid of the model's space, so the pairs
/// tried grow with the faces near each other, not with the square of all of them; returns how
/// many pairs were tried.
std::size_t raise_decals(mesh_model& model, double gap);

/// Has the glows of `model`'s lamps drawn one to a lamp in place of one to each of its triangles:
/// a lamp is a set of triangles that meet at their corners, its glow is at the middle of its box
/// and as large as the box, and it is drawn where a point on the lamp's own faces is in sight.
/// Run before `raise_decals`.
void glow_each_lamp(mesh_model& model);

/// A lamp put on a model: its place in the model's space, and its number (0 to 31), the bit it has
/// in `mesh_model::part::lit_by` and its place in `draw_object::lamps`.
struct lamp_place {
    std::array<float, 3> at{};
    int number = 0;
};

/// Finds the glass of each of `lamps` on `model`: of the lamps the model is made with (a set of
/// triangles of one material that meet at their corners, as `glow_each_lamp` has it) the one whose
/// box is nearest to the lamp, where it is no farther off than the box is across. Each glass is
/// made a part of its own, with `lit_by` set, and is drawn as it was while a lamp of it is full on.
/// A lamp with nothing so near has no glass, and nothing changes for it. Run last, after
/// `raise_decals` and `dress_model`.
void find_glass(mesh_model& model, std::span<const lamp_place> lamps);

/// Has the light move evenly over `model`, which is a world: along its colour runs, and from face
/// to face, each point's normal made the mean of those of the points in its place that are turned
/// to within 60 degrees of it. Lamps stay as they are, and so do parts with no colour run.
void light_evenly(mesh_model& model);

/// Has the parts of `model` made of the material `material` be glass (`mesh_model::panes`), of
/// which `cover` of what is behind is covered (0 to 1), and `shine` how strongly the sun glints on
/// it. A lamp stays one. Run before `raise_decals`.
void glaze(mesh_model& model, const std::string& material, float cover, float shine);

/// What of its colour a pane covers what is behind it with (0 to 1), where one looked at straight
/// on covers `cover` of it: `facing` is 1 there and 0 along its face, where glass is seen best.
float glass_cover(float cover, float facing);

/// Adds the panes of the glass of `model`, placed so, that fall inside `cut` to `out`. `light` is
/// the way to the sun in model space (zero: none, the glass in its own colour), and `share` how
/// much of the sun reaches it. Each pane has one colour all over: lighter the more it is turned to
/// or from the sun, and near white where it throws the sun at the eye.
void add_panes(const mesh_model& model, const mesh_placement& place,
               const std::array<float, 3>& light, float share, const render::rect& cut,
               std::vector<render::gpu_pane>& out);

/// A lamp by itself: a round ball of one colour (0 to 1) and of `radius` about `at` (in the model's
/// space), with one glow (see `glow_each_lamp`).
mesh_model make_lamp_ball(const std::array<float, 3>& at, float radius,
                          const std::array<float, 3>& colour);

/// A smooth ball of `radius` model units about the origin painted from `picture` (see
/// `ball_picture.h`): one part of 3,920 triangles for the GPU, closed. `night` is its `ball_night`.
/// A picture of another form is refused, saying what is wrong.
core::result<mesh_model> make_ball_model(const content::image& picture, float radius,
                                         float night = render::ambient_light);

/// How far the furthest point of `model`, its glass among them, is from its origin.
float reach_of(const mesh_model& model);

/// Gives `model` the box about its points (`mesh_model::box`); none where it has no point.
void bound_mesh(mesh_model& model);

/// The pictures a glTF model's meshes are painted with.
struct model_pictures {
    /// Each of the model's pictures as RGBA pixels; none of one that paints nothing, or that cannot
    /// be used.
    std::vector<std::optional<content::image>> of;
    /// The same with its own alpha, of each that cuts holes in what it paints.
    std::vector<std::optional<content::image>> cutting;
    /// Why each of those that cannot be used is not, in a sentence that names it.
    std::vector<std::string> refused;
};
model_pictures pictures_of(const formats::gltf_model& model);

/// A glTF model's meshes as a `mesh_model`, each point times `scale`, its pictures decoded (one
/// that cannot be read is left out: its parts are drawn in their colour, and `refused`, if given,
/// gets what `pictures_of` says of it). The model's axes are
/// glTF's (+y up, +z the nose, +x its left): they are turned half a turn about the up axis into
/// the game's object space, where a thing's nose is along -z (a thing with a heading of 0 flies
/// away from the camera), so that a mesh shows its bow to a camera it is flying towards.
mesh_model make_mesh_model(const formats::gltf_model& model, float scale = 1.0f,
                           std::vector<std::string>* refused = nullptr);

/// Finds the mesh model a `model_ref` names, or null (then nothing is drawn for it). The GPU
/// painter keeps its own copy of a model on the device, found by the model's address and checked
/// against the model's sizes, colours and a sample of its points: a model should stay where it is,
/// unchanged, while a painter that drew it lives (another put in its place is uploaded anew).
using mesh_source = std::function<const mesh_model*(const model_ref&)>;

/// Where an object's meshes go: model space to the GPU's clip space for a picture `width` x
/// `height` pixels at `per_unit` to a unit, and to the picture's pixels.
struct mesh_placement {
    /// Model to clip space, column-major: clip x and y with +y up, depth 1 at the nearest the
    /// original draws (a depth of 65,536) toward 0 far off (see `screen_point`).
    std::array<float, 16> clip{};
    /// Model space to the camera's (x, y across and down the picture, z its depth), as the
    /// original works it out: `camera[c] = sum over r of point[r] * axes[r][c] + centre[c]`.
    std::array<std::array<double, 3>, 3> axes{};
    std::array<double, 3> centre{};
    /// Towards the light, in model space, as a unit vector (zero when unlit).
    std::array<float, 3> light{};
    double centre_x = 0, centre_y = 0; ///< the view's centre, in units
    int per_unit = 1;
    int focal =
        256; ///< the picture plane's distance from the eye, in units (256 in the original games)
    /// The part of its true distance the object is drawn at (`draw_object::nearer`): the depth both
    /// painters keep is `near / z` times this, that of the true distance. (Taken into `clip` too.)
    double nearer = 1;
    /// The eye in model space: a raised face turned away from it is not raised (see
    /// `raised_depth`).
    std::array<double, 3> eye{};
    /// Whether the model is drawn with its patterns and markings, and how much of them shows (0 to
    /// 1: less as the model is smaller on the picture, see `pattern_share`).
    bool details = false;
    double patterned = 0;
    /// How far the lamps of the model are turned down (`draw_object::lamps`).
    lamp_levels lamps;

    /// How bright `part` is, in per cent: a glass as its brightest lamp, anything else 100.
    int level_of(const mesh_model::part& part) const {
        int level = part.lit_by == 0 ? 100 : 0;
        for (std::size_t n = 0; n < lamps.down.size() && level < 100; ++n)
            if ((part.lit_by >> n) & 1)
                level = std::max(level, 100 - std::min<int>(lamps.down[n], 100));
        return level;
    }

    /// Where `point` (model space) lands on the picture, in its pixels (continuous: pixel n spans
    /// n to n + 1), and its depth; nothing if it is nearer than the original draws.
    std::optional<std::array<double, 3>> project(const std::array<float, 3>& point) const;
    /// `point` (model space) in the camera's space, whether or not it is nearer than the original
    /// draws.
    std::array<double, 3> camera_of(const std::array<float, 3>& point) const;
    /// Where a point of the camera's space (not nearer than the original draws) lands on the
    /// picture, as `project` gives it.
    std::array<double, 3> on_picture(const std::array<double, 3>& camera) const;
};

/// Where `object` goes in `view`, on a picture `width` x `height` pixels at `per_unit` to a unit.
/// `looked_at` is the place in each pixel the picture is taken at, in parts of a pixel from its
/// middle, across and down (a layer of several samples: `render::sample_place`): the picture is
/// moved that much the other way.
mesh_placement place_mesh(const view3d& view, const draw_object& object, int width, int height,
                          int per_unit, const std::array<double, 2>& looked_at = {});

/// What `model` placed so covers of the picture, in units. A triangle that reaches nearer than the
/// original draws is cut at that depth, as it is when drawn. None where all of it is nearer.
std::optional<seen_extent> mesh_extent(const mesh_model& model, const mesh_placement& place);

/// Whether the patterns and markings of the models are drawn, or their glass: by a graphics card
/// alone (`automatic`), always, or never.
enum class surface_detail { automatic, on, off };

/// That choice, which a presentation's painters read at each picture (null: automatic).
using detail_choice = std::shared_ptr<const surface_detail>;

/// How much of the strength of its patterns a model of `radius` pixels on the picture shows, 0 to
/// 1: none under `least`, all of it from half as much again.
double pattern_share(double radius, bool round);
/// The least radius in pixels: of a ship or a station, and of a world or a sun.
inline constexpr double least_patterned = 40, least_patterned_round = 25;

/// The software painter: flat-shaded triangles in their base colours, with a depth test, on the
/// target's RGBA picture. A part that is not whole triangles of its own points is left out (by
/// both painters), and so is a model it has no mesh for (a game of files' catalogues are stand-ins
/// for its meshes, whose shapes draw nothing; neither painter reaches the original games'
/// renderer). With a layer in the target, the meshes of a `begin` to `end` are one pass of it,
/// drawn on the layer as they would have been at once (each mesh, then its lamps' glows); with a
/// layer of several samples (`render::mesh_layer::samples`), a pass for each sample, the meshes
/// placed as it looks at them. The models' glass is drawn where `glass` says, and only on a layer,
/// once over the finished meshes as the view's particles are.
std::unique_ptr<model_painter> make_software_painter(mesh_source meshes,
                                                     detail_choice detail = nullptr,
                                                     detail_choice glass = nullptr);

/// The GPU painter: meshes drawn on `gpu` (null: the software painter instead) into a layer laid
/// over the target's RGBA picture, with their pictures and the game's light. If the device is
/// lost, or cannot draw the layer, it draws as the software painter; a mesh or picture the device
/// refuses is left out, and so is a model it has no mesh for, as for the software painter. With a
/// layer in the target, the meshes of a `begin` to `end` are one pass of it (its
/// draws, and the same drawing on the layer when the pass is drawn), or with a layer of several
/// samples a pass for each; the meshes and pictures are uploaded as they are drawn.
std::unique_ptr<model_painter> make_gpu_painter(mesh_source meshes,
                                                std::shared_ptr<render::gpu_surface> gpu,
                                                detail_choice detail = nullptr,
                                                detail_choice glass = nullptr);

/// A point on the picture, with its depth as both painters keep it: 1 at the nearest the original
/// draws toward 0 far off (`near / z` of a camera depth z), the greater kept. There is no far
/// plane: a mesh at any distance is drawn by either painter. (There was one at a depth of 2^31,
/// 65,538 units off at the usual zoom, beyond which the GPU drew nothing and software did: a ship
/// seen from 70,000 units off showed in software only.) A float's steps are as fine as the number
/// it holds is small, so a depth that grows less as a thing is farther keeps faces thousands of
/// units off apart to a few thousandths of a unit; kept the other way (0 near to 1 far, as the
/// painters once did), the depths of everything past twice the nearest lie between a half and one,
/// where the steps are all 2^-24, and two faces tens of units apart at 30,000 units off took the
/// same depth and showed by turns, from pixel to pixel and from frame to frame.
struct screen_point {
    double x, y, depth;
};

/// Which pixels of a triangle's bounding box `fill_triangle` tests.
enum class triangle_scan {
    by_rows,  ///< in each row only the columns where an edge's test can pass (the same pixels are
              ///< drawn)
    whole_box ///< every pixel of the box, as the plain loop does (for a test to compare with)
};

/// A corner of a triangle with a pattern or a marking: one over its true depth, and its place on
/// the pattern, or in the model for one laid by direction (`on`), and on the marking (`mark`).
struct laid_corner {
    double nearness = 0;
    std::array<double, 3> on{};
    std::array<double, 2> mark{};
    double towards = 0; ///< how far the point is turned to the light (of a `smooth` surface)
};

/// What a triangle with a pattern or a marking is painted with.
struct laid_paint {
    /// What the base colour of `of` is multiplied by on this face (`mesh_model::part::faces`).
    std::array<float, 3> tint{1, 1, 1};
    const render::surface* of = nullptr;
    const render::pattern* pattern = nullptr; ///< (null: none)
    const render::pattern* mark = nullptr;
    render::pattern_lay lay = render::pattern_lay::faces;
    float strength = 0; ///< with everything taken into it that is the same all over the face
    float mark_share = 1; ///< how much of the marking shows
    bool lit = false;
    std::optional<double> towards; ///< how far the face is turned to the light
    bool from_corners = false;     ///< the corners' own `towards` is taken in its place
};

/// `fill_triangle` for a triangle with a pattern or a marking: the same pixels and depths, each
/// pixel in the colour `render::patterned_colour` gives there.
void fill_laid_triangle(screen_point a, screen_point b, screen_point c,
                        const std::array<laid_corner, 3>& corners, const laid_paint& paint,
                        const paint_target& target, const render::rect& cut,
                        std::vector<float>& depth);

/// The software painter's flat triangle (it is public to be tested): draws one triangle in
/// `colour` (RGB) on `target`'s RGBA picture, inside `cut`, where it is nearer than `depth` has
/// (a float a pixel of the picture). A pixel is covered when its centre is inside, or on a top or
/// left edge. Both scans draw the same pixels, and keep the same depths.
void fill_triangle(screen_point a, screen_point b, screen_point c,
                   const std::array<std::uint8_t, 3>& colour, const paint_target& target,
                   const render::rect& cut, std::vector<float>& depth,
                   triangle_scan scan = triangle_scan::by_rows);

/// A presentation in true colour: the two-plane renderer at `per_unit` pixels to a unit, and the
/// GPU painter where `gpu` (if given, or later through `use_gpu`) has not been lost, else the
/// software painter. It wants a GPU. What `presentation::show_surface_detail` was told last is what
/// its painters draw of patterns and markings, and `show_glass` of glass. `per_unit` is kept to 1
/// to `two_plane_renderer::max_pixels_per_unit`. A model with no mesh is not drawn.
std::unique_ptr<presentation>
make_truecolour_presentation(int per_unit, mesh_source meshes,
                             std::shared_ptr<render::gpu_surface> gpu = nullptr);

/// A presentation in true colour whose picture is `frame_width` x `frame_height` pixels whatever
/// the screen's space: each screen's pictures are `pixels_per_unit_filling` pixels to a unit, so a
/// screen laid out in 960 x 540 units and one in 1920 x 1080 both fill a frame of 1920 x 1080.
/// (A space that does not divide the frame is shown at the whole pixels that fit, the rest
/// bare.) Painters as for `make_truecolour_presentation`. Sizes are kept to at least 1. A soft
/// font's edges are blended (as `two_plane_renderer::set_soft_text`) unless `soft_text` is false.
std::unique_ptr<presentation>
make_framed_presentation(int frame_width, int frame_height, mesh_source meshes,
                         std::shared_ptr<render::gpu_surface> gpu = nullptr, bool soft_text = true);

} // namespace starspeed::games::present
