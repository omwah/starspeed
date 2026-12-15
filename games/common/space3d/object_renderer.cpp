#include "games/common/space3d/object_renderer.h"

#include <algorithm>

namespace starspeed::games::space3d {

namespace {

using i16 = std::int16_t;
using u16 = std::uint16_t;
using i32 = std::int32_t;
using u32 = std::uint32_t;
using u8 = std::uint8_t;

// Q15 product, rounded as the original rounds it: the high word of the doubled 32-bit product.
i16 q15(i16 a, i16 b) {
    return static_cast<i16>(static_cast<u16>(static_cast<u32>(i32{a} * b) << 1 >> 16));
}

// 16-bit quotient of a 32-bit dividend (the original's IDIV with the overflow ignored).
i16 divide16(i32 dividend, i16 divisor) {
    if (divisor == 0 || (divisor == -1 && dividend == INT32_MIN))
        return 0;
    return static_cast<i16>(dividend / divisor);
}

// The renderer's division: while drawing, a quotient that does not fit 16 bits is redone on the
// dividend shifted right by 8 and returned shifted back left, as a 32-bit value.
i32 divide_wide(i32 dividend, i16 divisor) {
    const i32 q = divisor ? dividend / divisor : 0;
    if (q >= -32768 && q <= 32767)
        return q;
    const i16 q2 = static_cast<i16>((dividend >> 8) / divisor);
    return i32{q2} * 256;
}

u16 abs16(i16 v) {
    return static_cast<u16>(v < 0 ? -v : v);
}

i32 halve_sum(u32 a, u32 b) {
    return static_cast<i32>(a + b) >> 1;
}

// The original's halving of a sum in the edge bisection: skipped when the two halves are equal.
i32 halve_special(i32 v) {
    const u16 lo = static_cast<u16>(v), hi = static_cast<u16>(static_cast<u32>(v) >> 16);
    if (lo == hi)
        return lo == 0xFFFF ? 0 : v;
    return v >> 1;
}

// The shaded colour for a face: index below 0x40 is used as is, others pick a brightness within
// their ramp of 32 from the light level.
u16 shaded_colour(u16 param) {
    if (static_cast<u8>(param) < 0x40)
        return param & 0xFF;
    if (static_cast<u8>(param) == 0xFE)
        param = static_cast<u16>((param & 0xFF00) + 0xFF);
    u16 sign = static_cast<u16>(static_cast<i16>(param) >> 15);
    u16 v = static_cast<u16>((param ^ sign) - sign);
    v = static_cast<u16>(((static_cast<i16>(v) >> 8) ^ sign) - sign);
    sign = static_cast<u16>(static_cast<i16>(v) >> 15);
    i32 level = static_cast<i16>(
                    ((static_cast<i16>(static_cast<u16>((v ^ sign) - sign)) >> 2) ^ sign) - sign) +
                0x10;
    if (level > 0x1F)
        level = 0x1F;
    return static_cast<u16>((param & 0xE0) + level);
}

// Part of the drawing pipeline's 24-byte edge record: four 32-bit coordinates, then after clipping
// the same words hold flags and border values, so it is kept as words like the original.
struct edge_words {
    std::array<u16, 12> w{};
    i32 L(int off) const {
        return static_cast<i32>(w[static_cast<std::size_t>(off / 2)] |
                                u32{w[static_cast<std::size_t>(off / 2 + 1)]} << 16);
    }
    void L(int off, i32 v) {
        w[static_cast<std::size_t>(off / 2)] = static_cast<u16>(v);
        w[static_cast<std::size_t>(off / 2 + 1)] = static_cast<u16>(static_cast<u32>(v) >> 16);
    }
    i16 S(int off) const { return static_cast<i16>(w[static_cast<std::size_t>(off / 2)]); }
    u16 W(int off) const { return w[static_cast<std::size_t>(off / 2)]; }
    void W(int off, u16 v) { w[static_cast<std::size_t>(off / 2)] = v; }
};

struct p32 {
    i32 x = 0, y = 0;
};

constexpr int span_rows = 200;

} // namespace

mat3 rotation_zyx(const trig& t, u16 a, u16 b, u16 c) {
    const i16 s1 = t.sin(a), c1 = t.cos(a);
    const i16 s3 = t.sin(c), c3 = t.cos(c);
    const i16 s2 = t.sin(b), c2 = t.cos(b);
    mat3 m{};
    m[0][0] = static_cast<i16>(q15(c3, c1) - q15(q15(s3, s2), s1));
    m[0][1] = static_cast<i16>(q15(q15(c3, s2), s1) + q15(s3, c1));
    m[0][2] = static_cast<i16>(-q15(c2, s1));
    m[1][0] = static_cast<i16>(-q15(s3, c2));
    m[1][1] = q15(c3, c2);
    m[1][2] = s2;
    m[2][0] = static_cast<i16>(q15(q15(s3, s2), c1) + q15(c3, s1));
    m[2][1] = static_cast<i16>(q15(s3, s1) - q15(q15(c3, s2), c1));
    m[2][2] = q15(c2, c1);
    return m;
}

mat3 object_orientation(const trig& t, u16 turn, u16 pitch, u16 roll) {
    return transpose(rotation_zyx(t, static_cast<u16>(0 - turn), static_cast<u16>(0 - pitch), roll));
}

mat3 rotation_xyz(const trig& t, u16 a, u16 b, u16 c) {
    const i16 s1 = t.sin(c), c1 = t.cos(c);
    const i16 s3 = t.sin(a), c3 = t.cos(a);
    const i16 s2 = t.sin(b), c2 = t.cos(b);
    mat3 m{};
    m[0][0] = static_cast<i16>(q15(q15(s1, s2), s3) + q15(c1, c3));
    m[0][1] = q15(c2, s3);
    m[0][2] = static_cast<i16>(q15(q15(c1, s2), s3) - q15(s1, c3));
    m[1][0] = static_cast<i16>(q15(q15(s1, s2), c3) - q15(c1, s3));
    m[1][1] = q15(c2, c3);
    m[1][2] = static_cast<i16>(q15(q15(c1, s2), c3) + q15(s1, s3));
    m[2][0] = q15(s1, c2);
    m[2][1] = static_cast<i16>(-s2);
    m[2][2] = q15(c1, c2);
    return m;
}

void object_renderer::set_view(const mat3& camera, int zoom, bool wide_pixels) {
    u16 z = abs16(static_cast<i16>(zoom * 2));
    if (z < 0x100)
        z = 0x100;
    zoom_limit_ = static_cast<i32>(0x7FFF00u / z);
    view_ = camera;
    wide_pixels_ = wide_pixels;
    const i16 k = static_cast<i16>(-static_cast<i16>(zoom_limit_));
    // Column 2 of the camera matrix (the depth) is scaled by the zoom, the other columns halved,
    // and the vertical axis negated (with a correction when pixels are taller than wide).
    for (std::size_t r = 0; r < 3; ++r)
        view_[r][2] = q15(k, view_[r][2]);
    for (std::size_t r = 0; r < 3; ++r) {
        view_[r][0] = static_cast<i16>(view_[r][0] >> 1);
        view_[r][1] = static_cast<i16>(view_[r][1] >> 1);
    }
    for (std::size_t r = 0; r < 3; ++r) {
        i16 v = static_cast<i16>(-view_[r][1]);
        if (!wide_pixels_)
            v = static_cast<i16>(v - (v >> 2));
        view_[r][1] = v;
    }
}

namespace {

// One call of draw(): all the state the original keeps in its data segment while it draws an
// object.
class pass {
public:
    pass(const trig& t, const mat3& view, i32 zoom_limit, const view_window& w, const vec3& light,
         const std::array<u8, 256>& colours, bool shaded, bool later_rounding, bool lit,
         frame_surface target)
        : trig_(t), view_(view), zoom_limit_(zoom_limit), win_(w), light_(light), colours_(colours),
          shaded_(shaded), later_rounding_(later_rounding), lit_(lit), out_(target) {
        left_.fill(0x7FFF);
        right_.fill(static_cast<i16>(0x8001));
    }

    void draw(const formats::model_object& object, i16 x, i16 y, i16 z, const mat3& orientation,
              std::span<const i16> animation, bool plain);
    /// Draws nothing: what `draw` would draw goes to `out` (see `object_renderer::trace`).
    void trace_into(std::vector<traced_primitive>& out) { traced_ = &out; }

private:
    // ---- the object
    const trig& trig_;
    mat3 view_;
    i32 zoom_limit_;
    view_window win_;
    vec3 light_;
    const std::array<u8, 256>& colours_;
    bool shaded_;
    bool later_rounding_;
    bool lit_;
    frame_surface out_;
    std::vector<traced_primitive>* traced_ = nullptr;
    vec3 apply(const vec3& v, const mat3& m) const {
        return later_rounding_ ? transform_later(v, m) : transform(v, m);
    }

    const formats::model* model_ = nullptr;
    std::span<const i16> anim_;
    std::array<i16, 3> pos_{}; // camera-relative position as given
    mat3 orient_{};
    std::array<i32, 3> centre_{}; // the object's centre in camera space (32-bit)
    std::array<std::array<i32, 3>, 17> part_centre_{};
    std::array<mat3, 18> part_matrix_{}; // matrices to camera space, with a spare slot
    std::array<mat3, 17> part_matrix_t_{};
    std::array<vec3, 17> camera_{}; // the camera's position in each part's space
    std::array<vec3, 17> light_in_part_{};
    std::array<u8, 256> visible_{}, shade_{}, order_{}, used_{};
    int face_count_ = 0;
    struct projected {
        i32 x = 0, y = 0;
        bool behind = false;
    };
    std::vector<std::array<i32, 3>> xyz_; // transformed vertices: x, y, z as 32-bit
    std::vector<projected> proj_;
    std::vector<edge_words> edges_;

    // ---- clipping and filling state (the original's variable)
    i16 clip_dx_ = 0, clip_dy_ = 0;
    u8 overflow_ = 0;
    u16 code_a_ = 0, code_b_ = 0;
    p32 a0_, a1_, b0_, b1_;
    u16 poly_flags_ = 0;
    i16 right_lo_ = 0x7FFF, right_hi_ = static_cast<i16>(0x8000), left_lo_ = 0x7FFF,
        left_hi_ = static_cast<i16>(0x8000);
    u16 poly_any_ = 0, cut_count_ = 0;
    edge_words cut_edge_;
    std::array<i16, span_rows> left_{}, right_{};
    u16 min_row_ = 0x7FFF;
    u16 colour_ = 0;
    u8 face_shade_ = 0;

    // ---- stages
    bool culled(u16 radius) const;
    void setup_parts();
    void face_visibility();
    void order_faces();
    void transform_vertices();
    void project_vertex(std::size_t i);
    void build_edges();
    void build_edge(edge_words& rec, std::size_t v0, std::size_t v1);
    void draw_faces();
    void draw_list(const std::vector<formats::model_command>& list);
    void trace_list(const std::vector<formats::model_command>& list);

    // ---- clipping
    u8 outcode16(i16 x, i16 y);
    void border_flags16(edge_words& e, u8 c0, u8 c1, i16 y0, i16 y1);
    bool clip_point(u8& c, i16 x, i16 y, i16& ox, i16& oy);
    u16 outcode32(i32 x, i32 y) const;
    u8 border_flags32(edge_words& e, u16 c0, u16 c1) const;
    bool on_border(p32 p) const;
    p32 bisect(p32& in, p32& out);
    bool find_inside(p32& a, p32& b, p32& result, u16& code);
    void clip32(edge_words& e);
    void widen_and_clip32(edge_words& e);
    void clip16(edge_words& e);
    void clip_edge(edge_words& e);

    // ---- polygons, lines
    void edge_to_spans(const edge_words& e);
    void vertical_span(i16 a, i16 b, i16 x);
    void track_right(i16 a, i16 b);
    void track_left(i16 a, i16 b);
    void add_edge(edge_words& e);
    void fill_polygon(u16 colour);
    void fill_spans();
    void draw_line(const edge_words& e);
    void plot_point(i16 x, i16 y, u16 colour);
};

bool pass::culled(u16 radius) const {
    const u32 z = static_cast<u32>(centre_[2]);
    const u16 zlo = static_cast<u16>(z), zhi = static_cast<u16>(z >> 16);
    u16 a = static_cast<u16>(abs16(static_cast<i16>(zhi)) + 1);
    a = static_cast<u16>(a << 1);
    if (a >= static_cast<u16>(zoom_limit_))
        return true;
    const u32 sum = (u32{static_cast<u16>(zhi + radius)} << 16) + (u32{zhi} << 16 | zlo);
    const i16 bp = static_cast<i16>(sum >> 16);
    if (bp < 0)
        return true;
    auto abs_high = [](i32 v) {
        return static_cast<u16>((v < 0 ? 0u - static_cast<u32>(v) : static_cast<u32>(v)) >> 16);
    };
    return abs_high(centre_[0]) > static_cast<u16>(bp) ||
           abs_high(centre_[1]) > static_cast<u16>(bp);
}

void pass::setup_parts() {
    const auto& m = *model_;
    const std::size_t count = m.part_count;
    // Camera position in object space, before the object's own rotation: the negated
    // camera-relative position.
    vec3 camera_pos{static_cast<i16>(-pos_[0]), static_cast<i16>(-pos_[1]),
                    static_cast<i16>(-pos_[2])};
    // Part matrices: the object's orientation times the view, and for each further part its
    // rotation about one axis times the first part's matrix.
    part_matrix_[0] = multiply(orient_, view_);
    part_matrix_t_[0] =
        transpose(orient_); // the camera and light go back through the part's own rotation only
    for (std::size_t k = 1; k < count; ++k) {
        const auto& link = m.parts[k - 1];
        const u16 angle =
            static_cast<u16>(anim_.size() > link.angle_slot ? anim_[link.angle_slot] : 0);
        u16 a = 0, b = 0, c = 0;
        if (link.axis == 1)
            b = angle;
        else if (link.axis < 1)
            a = angle;
        else
            c = angle;
        const mat3 rot = rotation_zyx(trig_, a, b, c);
        part_matrix_[k] = multiply(rot, part_matrix_[0]);
        part_matrix_t_[k] = transpose(rot);
    }
    part_centre_[0] = centre_;
    camera_[0] = apply(camera_pos, part_matrix_t_[0]);
    light_in_part_[0] = apply(light_, part_matrix_t_[0]);
    for (std::size_t k = 1; k < count; ++k) {
        const auto& pivot = m.parts[k - 1].pivot;
        const vec3 p{pivot[0], pivot[1], pivot[2]};
        const auto moved =
            products(p, part_matrix_[0]); // the pivot in camera space, by the first part
        const vec3 neg{static_cast<i16>(-p[0]), static_cast<i16>(-p[1]), static_cast<i16>(-p[2])};
        auto out = products(neg, part_matrix_[k]);
        for (std::size_t i = 0; i < 3; ++i)
            out[i] = static_cast<i32>(static_cast<u32>(out[i]) + static_cast<u32>(centre_[i]) +
                                      static_cast<u32>(moved[i]));
        part_centre_[k] = out;
        const vec3 rel{static_cast<i16>(camera_[0][0] - p[0]),
                       static_cast<i16>(camera_[0][1] - p[1]),
                       static_cast<i16>(camera_[0][2] - p[2])};
        camera_[k] = apply(rel, part_matrix_t_[k]);
        light_in_part_[k] = apply(light_in_part_[0], part_matrix_t_[k]);
    }
}

void pass::face_visibility() {
    const auto& m = *model_;
    face_count_ = std::abs(m.face_count);
    visible_.fill(0);
    shade_.fill(0);
    std::size_t part = 0;
    for (std::size_t f = 0; f < m.faces.size(); ++f) {
        const auto& face = m.faces[f];
        u8 mask = 0xFF;
        for (const auto& p : face.prefix) {
            if (p.what == formats::model_face_prefix::kind::part) {
                part = p.part;
            } else {
                const i16 have = p.condition.slot < anim_.size() ? anim_[p.condition.slot] : 0;
                if (static_cast<i16>(p.condition.want) != have)
                    mask = 0x7F;
            }
        }
        const auto& cam = camera_[part];
        const i32 dot = static_cast<i32>(
            static_cast<u32>(i32{face.nx} * cam[0]) + static_cast<u32>(i32{face.ny} * cam[1]) +
            static_cast<u32>(i32{face.nz} * cam[2]) + static_cast<u32>(face.distance));
        const u8 vis = static_cast<u8>((dot < 0 ? 0 : 0xFF) & mask);
        visible_[f] = vis;
        if (vis & 0x80) {
            const auto& l = light_in_part_[part];
            const i32 s = static_cast<i32>(static_cast<u32>(i32{face.nx} * l[0]) +
                                           static_cast<u32>(i32{face.ny} * l[1]) +
                                           static_cast<u32>(i32{face.nz} * l[2]));
            shade_[f] = static_cast<u8>(static_cast<u32>(s) << 2 >> 16);
        }
    }
    used_.fill(0);
    for (std::size_t f = 0; f < m.faces.size(); ++f) {
        if (visible_[f] > 0x7F)
            for (const u8 v : m.faces[f].vertices)
                used_[v] = 1;
    }
    if (m.face_count < 0)
        order_faces();
}

// Faces in back-to-front order from the BSP tree: the child a face's plane hides is drawn first.
void pass::order_faces() {
    const auto& bsp = model_->bsp;
    std::size_t out = 0;
    std::vector<u16> stack;
    u16 node = bsp[0];
    u16 state = visible_[node] == 0 ? 2 : 0;
    for (;;) {
        bool first;
        switch (state) {
        case 0:
            state = 1;
            first = false;
            break;
        case 1:
            order_[out++] = static_cast<u8>(node);
            state = 4;
            first = true;
            break;
        case 2:
            state = 3;
            first = true;
            break;
        case 3:
            state = 4;
            first = false;
            break;
        default:
            if (stack.empty()) {
                order_[out] = 0xFF;
                return;
            }
            node = static_cast<u16>(stack.back() >> 8);
            state = stack.back() & 0xFF;
            stack.pop_back();
            continue;
        }
        const u8 child = bsp[1 + node * 2u + (first ? 0u : 1u)];
        if (child == 0xFF)
            continue;
        if (first && static_cast<std::int8_t>(child) < 0) {
            order_[out++] = child;
            continue;
        }
        stack.push_back(static_cast<u16>(node << 8 | state));
        node = child;
        state = visible_[node] == 0 ? 2 : 0;
    }
}

void pass::project_vertex(std::size_t i) {
    const auto& v = xyz_[i];
    const i16 zhi = static_cast<i16>(static_cast<u32>(v[2]) >> 16);
    projected& p = proj_[i];
    p.behind = false;
    if (zhi >= 0x100) {
        p.x = divide_wide(v[0] >> 8, zhi);
        p.y = divide_wide(v[1] >> 8, zhi);
        return;
    }
    if (zhi >= 1) {
        // z bits 8..23, halved
        const i16 z =
            static_cast<i16>(static_cast<u16>((static_cast<u32>(v[2]) >> 8) & 0xFFFF) >> 1);
        p.x = divide_wide(v[0] >> 1, z);
        p.y = divide_wide(v[1] >> 1, z);
        return;
    }
    p.behind = true;
}

void pass::transform_vertices() {
    const auto& m = *model_;
    if (m.vertex_count <= 0)
        return; // vertices given as indices into a table the game provides are not supported yet
    xyz_.assign(m.vertices.size(), {});
    proj_.assign(m.vertices.size(), {});
    for (std::size_t i = 0; i < m.vertices.size(); ++i) {
        if (m.face_count != 0 && !used_[i])
            continue;
        const auto& v = m.vertices[i];
        const mat3& mat = part_matrix_[v.part];
        const auto& c = part_centre_[v.part];
        const auto prod = products(vec3{v.x, v.y, v.z}, mat);
        for (std::size_t k = 0; k < 3; ++k)
            xyz_[i][k] = static_cast<i32>(static_cast<u32>(prod[k]) + static_cast<u32>(c[k]));
        project_vertex(i);
    }
}

void pass::build_edges() {
    const auto& m = *model_;
    edges_.assign(m.edges.size(), edge_words{});
    for (std::size_t i = 0; i < m.edges.size(); ++i) {
        const auto& e = m.edges[i];
        if (m.face_count != 0 && !(used_[e.a] & used_[e.b]))
            continue;
        if (e.a >= proj_.size() || e.b >= proj_.size())
            continue;
        build_edge(edges_[i], e.a, e.b);
    }
}

// The depth at which a point behind the camera meets the near plane, along one coordinate.
static i32 near_cut(i32 in, i32 out, i16 zin, i16 zout) {
    const i16 cx = static_cast<i16>(zin - zout);
    const i16 bp = static_cast<i16>(1 - zout);
    const i16 hi = static_cast<i16>(static_cast<u32>(in - out) >> 16);
    const i16 q = divide16(i32{hi} * bp, cx);
    const i32 v = static_cast<i32>((u32{static_cast<u16>(q)} << 16) + static_cast<u32>(out));
    return v >> 8;
}

void pass::build_edge(edge_words& rec, std::size_t v0, std::size_t v1) {
    const projected &p0 = proj_[v0], &p1 = proj_[v1];
    const i32 cx = win_.centre_x, cy = win_.centre_y;
    if (p0.behind && p1.behind) {
        rec.W(2, 0x8080);
        return;
    }
    if (!p0.behind && !p1.behind) {
        rec.L(0, p0.x + cx);
        rec.L(4, p0.y + cy);
        rec.L(8, p1.x + cx);
        rec.L(12, p1.y + cy);
        clip_edge(rec);
        return;
    }
    const std::size_t in_v = p0.behind ? v1 : v0, out_v = p0.behind ? v0 : v1;
    const projected& pin = proj_[in_v];
    const auto& tin = xyz_[in_v];
    const auto& tout = xyz_[out_v];
    const i16 zin = static_cast<i16>(static_cast<u32>(tin[2]) >> 16),
              zout = static_cast<i16>(static_cast<u32>(tout[2]) >> 16);
    const i32 x = near_cut(tin[0], tout[0], zin, zout) + cx;
    const i32 y = near_cut(tin[1], tout[1], zin, zout) + cy;
    const int keep = p0.behind ? 8 : 0, cut = p0.behind ? 0 : 8;
    rec.L(keep, pin.x + cx);
    rec.L(keep + 4, pin.y + cy);
    rec.L(cut, x);
    rec.L(cut + 4, y);
    rec.L(0x10, x);
    rec.L(0x14, y);
    clip_edge(rec);
    rec.W(2, static_cast<u16>(rec.W(2) | 0x4040));
}

// ---- clipping ---------------------------------------------------------------------------------

u8 pass::outcode16(i16 x, i16 y) {
    u8 c = 0;
    if (i32{x} - win_.left != static_cast<i16>(x - win_.left))
        overflow_ = 1;
    if (x < win_.left)
        c |= 4;
    if (x > win_.right)
        c |= 8;
    if (i32{y} - win_.top != static_cast<i16>(y - win_.top))
        overflow_ = 1;
    if (y < win_.top)
        c |= 1;
    if (y > win_.bottom)
        c |= 2;
    return c;
}

void pass::border_flags16(edge_words& e, u8 c0, u8 c1, i16 y0, i16 y1) {
    i16 v = y0;
    if (c0 & 1)
        v = static_cast<i16>(win_.top);
    if (c0 & 2)
        v = static_cast<i16>(win_.bottom);
    e.W(6, static_cast<u16>(v));
    v = y1;
    if (c1 & 1)
        v = static_cast<i16>(win_.top);
    if (c1 & 2)
        v = static_cast<i16>(win_.bottom);
    e.W(0xE, static_cast<u16>(v));
    u8 f = 0;
    if (c0 & 8)
        f |= 1;
    if (c0 & 4)
        f |= 2;
    if (c1 & 8)
        f |= 4;
    if (c1 & 4)
        f |= 8;
    e.W(2, static_cast<u16>(f << 8 | f));
}

bool pass::clip_point(u8& c, i16 x, i16 y, i16& ox, i16& oy) {
    if (c == 0) {
        ox = x;
        oy = y;
        return true;
    }
    i16 bp;
    if (c & 0xC) {
        bp = static_cast<i16>((c & 4) ? win_.left : win_.right);
        const i16 ny =
            static_cast<i16>(divide16(i32{static_cast<i16>(bp - x)} * clip_dy_, clip_dx_) + y);
        c = 1;
        if (ny < win_.top) {
            bp = static_cast<i16>(win_.top);
        } else if (ny > win_.bottom) {
            bp = static_cast<i16>(win_.bottom);
        } else {
            ox = bp;
            oy = ny;
            return true;
        }
    } else {
        bp = static_cast<i16>((c & 1) ? win_.top : win_.bottom);
    }
    const i16 nx =
        static_cast<i16>(divide16(i32{static_cast<i16>(bp - y)} * clip_dx_, clip_dy_) + x);
    ox = nx;
    oy = bp;
    if (nx < win_.left) {
        c = 0xA;
        return false;
    }
    if (nx > win_.right) {
        c = 5;
        return false;
    }
    return true;
}

u16 pass::outcode32(i32 x, i32 y) const {
    u16 bp = 0;
    const i16 xh = static_cast<i16>(static_cast<u32>(x) >> 16),
              yh = static_cast<i16>(static_cast<u32>(y) >> 16);
    const u16 xl = static_cast<u16>(x), yl = static_cast<u16>(y);
    if (xh < 0)
        bp |= 4;
    else if (xh != 0)
        bp |= 8;
    else if (xl < static_cast<u16>(win_.left))
        bp |= 4;
    else if (xl > static_cast<u16>(win_.right))
        bp |= 8;
    if (yh < 0)
        return static_cast<u16>(bp | 1);
    if (yh != 0)
        return static_cast<u16>(bp | 2);
    if (yl < static_cast<u16>(win_.top))
        return static_cast<u16>(bp | 1);
    if (yl > static_cast<u16>(win_.bottom))
        return static_cast<u16>(bp | 2);
    return bp;
}

u8 pass::border_flags32(edge_words& e, u16 c0, u16 c1) const {
    i16 v = e.S(4);
    if (c0 & 1)
        v = static_cast<i16>(win_.top);
    else if (c0 & 2)
        v = static_cast<i16>(win_.bottom);
    e.W(6, static_cast<u16>(v));
    v = e.S(0xC);
    if (c1 & 1)
        v = static_cast<i16>(win_.top);
    else if (c1 & 2)
        v = static_cast<i16>(win_.bottom);
    e.W(0xE, static_cast<u16>(v));
    u8 f = 0;
    if (c0 & 8)
        f |= 1;
    if (c0 & 4)
        f |= 2;
    if (c1 & 8)
        f |= 4;
    if (c1 & 4)
        f |= 8;
    return f;
}

bool pass::on_border(p32 p) const {
    if (static_cast<u32>(p.x) >> 16 || static_cast<u32>(p.y) >> 16)
        return false;
    const u16 x = static_cast<u16>(p.x), y = static_cast<u16>(p.y);
    return x == static_cast<u16>(win_.left) || x == static_cast<u16>(win_.right) ||
           y == static_cast<u16>(win_.top) || y == static_cast<u16>(win_.bottom);
}

p32 pass::bisect(p32& in, p32& out) {
    for (int n = 0x20; n; --n) {
        p32 m{halve_special(static_cast<i32>(static_cast<u32>(in.x) + static_cast<u32>(out.x))),
              halve_special(static_cast<i32>(static_cast<u32>(in.y) + static_cast<u32>(out.y)))};
        if (outcode32(m.x, m.y)) {
            out = m;
            continue;
        }
        if (on_border(m))
            return m;
        in = m;
    }
    return in;
}

bool pass::find_inside(p32& a, p32& b, p32& result, u16& code) {
    const u16 ca = code_a_, cb = code_b_;
    for (int n = 0x20; n; --n) {
        const p32 m{halve_sum(static_cast<u32>(a.x), static_cast<u32>(b.x)),
                    halve_sum(static_cast<u32>(a.y), static_cast<u32>(b.y))};
        const u16 c = code = outcode32(m.x, m.y);
        if (!c) {
            result = m;
            return true;
        }
        if (!(cb & c)) {
            a = m;
        } else {
            if (ca & c)
                return false;
            b = m;
        }
    }
    return false;
}

void pass::clip32(edge_words& e) {
    const u16 di = outcode32(e.L(8), e.L(0xC));
    const u16 bp = outcode32(e.L(0), e.L(4));
    if (!(bp | di)) {
        e.W(2, 0);
        return;
    }
    if (bp & di) {
        if ((bp & di) & 3) {
            e.W(2, 0x8080);
            return;
        }
        const u8 f = static_cast<u8>(border_flags32(e, bp, di) | 0x80);
        e.W(2, static_cast<u16>(f << 8 | f));
        return;
    }
    a0_ = b0_ = {e.L(0), e.L(4)};
    a1_ = b1_ = {e.L(8), e.L(0xC)};
    const u8 f = border_flags32(e, bp, di);
    e.W(2, static_cast<u16>(f << 8 | f));
    if (di == 0) {
        const p32 p = bisect(a1_, a0_);
        e.W(0, static_cast<u16>(p.x));
        e.W(4, static_cast<u16>(p.y));
        return;
    }
    if (bp == 0) {
        const p32 p = bisect(a0_, a1_);
        e.W(8, static_cast<u16>(p.x));
        e.W(0xC, static_cast<u16>(p.y));
        return;
    }
    code_a_ = bp;
    code_b_ = di;
    p32 mid;
    u16 code = bp;
    if (!find_inside(a0_, a1_, mid, code)) {
        u8 g = 0x8A;
        if (!(code & 4))
            g ^= 0xF;
        e.W(2, static_cast<u16>(g << 8 | g));
        return;
    }
    a0_ = mid;
    const p32 p0 = bisect(a0_, b0_);
    e.W(0, static_cast<u16>(p0.x));
    e.W(4, static_cast<u16>(p0.y));
    a0_ = p0; // the second search starts at the clipped first point
    const p32 p1 = bisect(a0_, b1_);
    e.W(8, static_cast<u16>(p1.x));
    e.W(0xC, static_cast<u16>(p1.y));
}

void pass::widen_and_clip32(edge_words& e) {
    for (int o : {0, 4, 8, 0xC})
        e.W(o + 2, static_cast<u16>(e.S(o) < 0 ? 0xFFFF : 0));
    clip32(e);
}

void pass::clip16(edge_words& e) {
    overflow_ = 0;
    const i16 x1 = e.S(8), y1 = e.S(0xC);
    const u8 c1 = outcode16(x1, y1);
    const i16 x0 = e.S(0), y0 = e.S(4);
    u8 c0 = outcode16(x0, y0);
    if (!(c0 | c1)) {
        e.W(2, 0);
        return;
    }
    if (c0 & c1) {
        if ((c0 & c1) & 3) {
            e.W(2, 0x8080);
            return;
        }
        border_flags16(e, c0, c1, y0, y1);
        const u8 g = (c0 & 8) ? 0x85 : 0x8A;
        e.W(2, static_cast<u16>(g << 8 | g));
        return;
    }
    border_flags16(e, c0, c1, y0, y1);
    const i32 ddx = i32{x1} - x0, ddy = i32{y1} - y0;
    if (ddx == static_cast<i16>(ddx)) {
        clip_dx_ = static_cast<i16>(ddx);
        if (ddy == static_cast<i16>(ddy))
            clip_dy_ = static_cast<i16>(ddy);
    }
    if (ddx != static_cast<i16>(ddx) || ddy != static_cast<i16>(ddy) || (overflow_ & 1)) {
        widen_and_clip32(e);
        return;
    }
    u8 c1b = c1;
    i16 nx, ny;
    if (!clip_point(c0, x0, y0, nx, ny)) {
        const u8 g = static_cast<u8>(c0 | 0x80);
        e.W(2, static_cast<u16>(g << 8 | g));
        return;
    }
    e.W(0, static_cast<u16>(nx));
    e.W(4, static_cast<u16>(ny));
    if (!clip_point(c1b, x1, y1, nx, ny)) {
        const u8 g = static_cast<u8>(c1b | 0x80);
        e.W(2, static_cast<u16>(g << 8 | g));
        return;
    }
    e.W(8, static_cast<u16>(nx));
    e.W(0xC, static_cast<u16>(ny));
}

void pass::clip_edge(edge_words& e) {
    auto fits = [&](int o) { return static_cast<i16>(e.W(o + 2)) == (e.S(o) < 0 ? -1 : 0); };
    if (fits(0) && fits(8) && fits(4) && fits(0xC))
        clip16(e);
    else
        clip32(e);
}

// ---- spans, polygons and lines
// --------------------------------------------------------------------

void pass::edge_to_spans(const edge_words& e) {
    i16 ax = e.S(0), dx = e.S(8), bx = e.S(4), sy = e.S(0xC);
    if (ax > dx) {
        std::swap(ax, dx);
        std::swap(bx, sy);
    }
    u16 di = static_cast<u16>(bx * 2);
    const u16 w = static_cast<u16>(dx - ax);
    i16 bp = 2;
    if (sy < bx) {
        bp = -2;
        std::swap(sy, bx);
    }
    if (bx < win_.top || bx > win_.bottom || sy < win_.top || sy > win_.bottom)
        return;
    if (bx < static_cast<i16>(min_row_))
        min_row_ = static_cast<u16>(bx);
    const u16 h = static_cast<u16>(sy - bx);
    auto row = [&](u16 d) { return static_cast<std::size_t>(d / 2) % span_rows; };
    auto L = [&]() {
        if (ax < left_[row(di)])
            left_[row(di)] = ax;
    };
    auto R = [&]() {
        if (ax > right_[row(di)])
            right_[row(di)] = ax;
    };
    if (!(h > w)) { // shallow
        u16 cx = static_cast<u16>(w + 1);
        i16 err = static_cast<i16>(-static_cast<i16>(cx >> 1));
        L();
        for (;;) {
            err = static_cast<i16>(err + h);
            if (err >= 0) {
                R();
                err = static_cast<i16>(err - w);
                if (--cx == 0)
                    return;
                ++ax;
                di = static_cast<u16>(di + bp);
                L();
                continue;
            }
            ++ax;
            if (--cx == 0)
                break;
        }
        --ax;
        R();
        return;
    }
    u16 cx = static_cast<u16>(h + 1); // steep
    i16 err = static_cast<i16>(-static_cast<i16>(cx >> 1));
    for (;;) {
        L();
        R();
        err = static_cast<i16>(err + w);
        if (err >= 0) {
            if (--cx == 0)
                return;
            err = static_cast<i16>(err - h);
            ++ax;
            di = static_cast<u16>(di + bp);
            continue;
        }
        di = static_cast<u16>(di + bp);
        if (--cx == 0)
            return;
    }
}

void pass::vertical_span(i16 a, i16 b, i16 x) {
    i16 bx = a, cx = b;
    if (cx < bx)
        std::swap(bx, cx);
    if (!(cx > win_.top) || !(bx < win_.bottom))
        return;
    if (bx < win_.top)
        bx = static_cast<i16>(win_.top);
    if (cx > win_.bottom)
        cx = static_cast<i16>(win_.bottom);
    u16 n = static_cast<u16>(cx - bx);
    if (!n)
        return;
    if (bx < static_cast<i16>(min_row_))
        min_row_ = static_cast<u16>(bx);
    ++n;
    for (u16 r = static_cast<u16>(bx * 2); n; --n, r += 2) {
        const std::size_t row = static_cast<std::size_t>(r / 2) % span_rows;
        if (x < left_[row])
            left_[row] = x;
        if (x > right_[row])
            right_[row] = x;
    }
}

void pass::track_right(i16 a, i16 b) {
    if (b < a)
        std::swap(a, b);
    if (!(b < right_hi_))
        right_hi_ = b;
    if (a < right_lo_)
        right_lo_ = a;
}

void pass::track_left(i16 a, i16 b) {
    if (b < a)
        std::swap(a, b);
    if (!(b < left_hi_))
        left_hi_ = b;
    if (a < left_lo_)
        left_lo_ = a;
}

void pass::add_edge(edge_words& e) {
    poly_flags_ = static_cast<u16>(poly_flags_ | e.W(2));
    const u16 f = e.W(2);
    if (f & 0x40) { // cut at the near plane: remember the point
        const int at = cut_count_ ? 8 : 0;
        ++cut_count_;
        for (int i = 0; i < 8; i += 2)
            cut_edge_.W(at + i, e.W(0x10 + i));
    }
    if (!(f & 0x80)) {
        poly_any_ = static_cast<u16>(poly_any_ | 4);
        edge_to_spans(e);
        if (f & 3) {
            if (f & 2)
                track_right(e.S(4), e.S(6));
            else
                track_left(e.S(4), e.S(6));
        }
        if (f & 0xC) {
            if (f & 8)
                track_right(e.S(0xC), e.S(0xE));
            else
                track_left(e.S(0xC), e.S(0xE));
        }
        return;
    }
    if (f & 3) {
        if (f & 2)
            track_right(e.S(6), e.S(0xE));
        else
            track_left(e.S(6), e.S(0xE));
    }
}

void pass::fill_spans() {
    const u8 colour = static_cast<u8>(colour_);
    if (min_row_ >= 0x7FFF) {
        min_row_ = 0x7FFF;
        return;
    }
    for (std::size_t row = min_row_; row < span_rows; ++row) {
        i16 l = left_[row], r = right_[row];
        if (l == 0x7FFF)
            break;
        if (!(l > win_.right) && !(r < win_.left)) {
            if (l < win_.left)
                l = static_cast<i16>(win_.left);
            if (r > win_.right)
                r = static_cast<i16>(win_.right);
            const u16 base =
                static_cast<u16>(row * static_cast<std::size_t>(out_.pitch) + static_cast<u16>(l));
            for (i16 n = 0; n <= r - l; ++n)
                out_.pixels[static_cast<u16>(base + n)] = colour;
        }
        left_[row] = 0x7FFF;
        right_[row] = static_cast<i16>(0x8001);
    }
    min_row_ = 0x7FFF;
}

void pass::fill_polygon(u16 colour) {
    colour_ = colour;
    if (cut_count_ == 2) {
        clip_edge(cut_edge_);
        add_edge(cut_edge_);
    }
    const u16 any = poly_any_, f = poly_flags_;
    bool fill = false;
    if (any) {
        if (f & 5)
            vertical_span(left_hi_, left_lo_, static_cast<i16>(win_.right + 1));
        if (f & 0xA)
            vertical_span(right_hi_, right_lo_, static_cast<i16>(win_.left - 1));
        fill = true;
    } else if ((f & 5) && (f & 0xA)) {
        vertical_span(left_hi_, left_lo_, static_cast<i16>(win_.right + 1));
        vertical_span(right_hi_, right_lo_, static_cast<i16>(win_.left - 1));
        fill = true;
    }
    if (fill)
        fill_spans();
    left_lo_ = 0x7FFF;
    right_lo_ = 0x7FFF;
    left_hi_ = static_cast<i16>(0x8000);
    right_hi_ = static_cast<i16>(0x8000);
    poly_any_ = 0;
    poly_flags_ = 0;
    cut_count_ = 0;
}

void pass::draw_line(const edge_words& e) {
    i16 x0 = e.S(0), y0 = e.S(4), x1 = e.S(8), y1 = e.S(0xC);
    const u16 dy = abs16(static_cast<i16>(y1 - y0)), dx = abs16(static_cast<i16>(x1 - x0));
    const u8 colour = static_cast<u8>(colour_);
    auto put = [&](u16 di) { out_.pixels[di] = colour; };
    if (dy <= dx) {
        if (x1 < x0) {
            std::swap(x0, x1);
            std::swap(y0, y1);
        }
        const i16 step = y1 < y0 ? -out_.pitch : out_.pitch;
        u16 di = static_cast<u16>(y0 * out_.pitch + x0);
        u16 cx = static_cast<u16>(x1 - x0 + 1);
        i16 err = static_cast<i16>(-static_cast<i16>(cx >> 1));
        for (;;) {
            put(di++);
            err = static_cast<i16>(err + dy);
            if (err >= 0) {
                di = static_cast<u16>(di + step);
                err = static_cast<i16>(err - dx);
            }
            if (--cx == 0)
                return;
        }
    }
    if (y1 < y0) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }
    const i16 xs = x1 < x0 ? -1 : 1;
    u16 cx = static_cast<u16>(y1 - y0 + 1);
    u16 di = static_cast<u16>(y0 * out_.pitch + x0);
    i16 err = static_cast<i16>(-static_cast<i16>(cx >> 1));
    for (;;) {
        put(di);
        di = static_cast<u16>(di + out_.pitch);
        err = static_cast<i16>(err + dx);
        if (err >= 0) {
            di = static_cast<u16>(di + xs);
            err = static_cast<i16>(err - dy);
        }
        if (--cx == 0)
            return;
    }
}

void pass::plot_point(i16 x, i16 y, u16 colour) {
    if (x < win_.left || x > win_.right || y < win_.top || y > win_.bottom)
        return;
    out_.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(out_.pitch) +
                static_cast<std::size_t>(x)] = static_cast<u8>(colour);
}

// ---- drawing a model
// --------------------------------------------------------------------------------

void pass::draw_list(const std::vector<formats::model_command>& list) {
    using kind = formats::model_command::kind;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& cmd = list[i];
        if (cmd.what == kind::end)
            return;
        if (cmd.what == kind::condition) {
            const i16 have = cmd.condition.slot < anim_.size() ? anim_[cmd.condition.slot] : 0;
            if (static_cast<i16>(cmd.condition.want) == have)
                continue;
            ++i; // the next command is skipped; if it is the end, so is the list
            if (i >= list.size() || list[i].what == kind::end)
                return;
            continue;
        }
        if (cmd.what == kind::points) {
            const u16 colour = cmd.color;
            for (const u8 v : cmd.items) {
                if (v >= proj_.size() || proj_[v].behind)
                    continue;
                const i32 x = proj_[v].x + win_.centre_x, y = proj_[v].y + win_.centre_y;
                if (x < -32768 || x > 32767 || y < -32768 || y > 32767)
                    continue;
                plot_point(static_cast<i16>(x), static_cast<i16>(y), colour);
            }
            continue;
        }
        if (cmd.what == kind::lines) {
            colour_ = colours_[cmd.color];
            for (const u8 e : cmd.items)
                if (e < edges_.size() && !(edges_[e].W(2) & 0x80))
                    draw_line(edges_[e]);
            continue;
        }
        // A filled polygon.
        if (cmd.color == 0xFF)
            continue;
        bool skip = false;
        for (const u8 e : cmd.items)
            skip = skip || e >= edges_.size();
        if (skip)
            continue;
        for (const u8 e : cmd.items)
            add_edge(edges_[e]);
        const u8 c = colours_[cmd.color];
        u16 colour = c;
        if (shaded_)
            colour = shaded_colour(static_cast<u16>(c | face_shade_ << 8));
        fill_polygon(lit_ ? u16{0x10} : colour);
    }
}

// What `draw_list` draws, told rather than drawn: the same commands, conditions and colours.
void pass::trace_list(const std::vector<formats::model_command>& list) {
    using kind = formats::model_command::kind;
    const auto& m = *model_;
    // (An edge `build_edges` makes: its points transformed, and needed by a visible face.)
    const auto made = [&](u8 e) {
        if (e >= m.edges.size())
            return false;
        const auto& ed = m.edges[e];
        if (ed.a >= xyz_.size() || ed.b >= xyz_.size())
            return false;
        return m.face_count == 0 || (used_[ed.a] & used_[ed.b]) != 0;
    };
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& cmd = list[i];
        if (cmd.what == kind::end)
            return;
        if (cmd.what == kind::condition) {
            const i16 have = cmd.condition.slot < anim_.size() ? anim_[cmd.condition.slot] : 0;
            if (static_cast<i16>(cmd.condition.want) == have)
                continue;
            ++i;
            if (i >= list.size() || list[i].what == kind::end)
                return;
            continue;
        }
        traced_primitive out;
        if (cmd.what == kind::points) {
            out.what = traced_primitive::kind::points;
            out.colour = cmd.color;
            for (const u8 v : cmd.items) {
                if (v >= proj_.size() || proj_[v].behind)
                    continue;
                const i32 x = proj_[v].x + win_.centre_x, y = proj_[v].y + win_.centre_y;
                if (x < -32768 || x > 32767 || y < -32768 || y > 32767)
                    continue;
                out.at.push_back({x, y, 0});
            }
        } else if (cmd.what == kind::lines) {
            out.what = traced_primitive::kind::lines;
            out.colour = colours_[cmd.color];
            for (const u8 e : cmd.items)
                if (made(e)) {
                    out.at.push_back(xyz_[m.edges[e].a]);
                    out.at.push_back(xyz_[m.edges[e].b]);
                }
        } else {
            if (cmd.color == 0xFF)
                continue;
            if (std::ranges::any_of(cmd.items, [&](u8 e) { return e >= m.edges.size(); }))
                continue;
            out.what = traced_primitive::kind::polygon;
            const u8 c = colours_[cmd.color];
            u16 colour = c;
            if (shaded_)
                colour = shaded_colour(static_cast<u16>(c | face_shade_ << 8));
            out.colour = static_cast<u8>(lit_ ? u16{0x10} : colour);
            for (const u8 e : cmd.items)
                if (made(e)) {
                    out.at.push_back(xyz_[m.edges[e].a]);
                    out.at.push_back(xyz_[m.edges[e].b]);
                }
        }
        if (!out.at.empty())
            traced_->push_back(std::move(out));
    }
}

void pass::draw_faces() {
    const auto& m = *model_;
    auto face = [&](std::size_t k) {
        if (k < m.lists.size() && visible_[k] > 0x7F) {
            face_shade_ = shade_[k];
            if (traced_)
                trace_list(m.lists[k]);
            else
                draw_list(m.lists[k]);
        }
    };
    if (m.face_count < 0) {
        for (std::size_t i = 0; order_[i] != 0xFF; ++i)
            face(order_[i]);
    } else if (m.face_count > 0) {
        for (std::size_t k = 0; k < static_cast<std::size_t>(m.face_count); ++k)
            face(k);
    } else if (traced_) {
        trace_list(m.lists[0]);
    } else {
        draw_list(m.lists[0]);
    }
}

void pass::draw(const formats::model_object& object, i16 x, i16 y, i16 z, const mat3& orientation,
                std::span<const i16> animation, bool plain) {
    pos_ = {x, y, z};
    orient_ = orientation;
    anim_ = animation;
    centre_ = products(vec3{x, y, z}, view_);
    const u16 distance = abs16(static_cast<i16>(static_cast<u32>(centre_[2]) >> 16));
    const auto& lod = plain ? formats::plain_model_lod_for(object, distance) : formats::model_lod_for(object, distance);
    model_ = &lod.body;
    if (culled(model_->radius))
        return;
    setup_parts();
    face_visibility();
    transform_vertices();
    if (!traced_)
        build_edges();
    draw_faces();
}

} // namespace

void object_renderer::draw(frame_surface target, const formats::model_object& object, i16 x, i16 y,
                           i16 z, const mat3& orientation, std::span<const i16> animation) {
    pass p(*trig_, view_, zoom_limit_, window_, light_, colours_, shaded_, later_rounding_, lit_, target);
    p.draw(object, x, y, z, orientation, animation, plain_);
}

void object_renderer::trace(const formats::model_object& object, i16 x, i16 y, i16 z,
                            const mat3& orientation, std::span<const i16> animation,
                            std::vector<traced_primitive>& out) {
    pass p(*trig_, view_, zoom_limit_, window_, light_, colours_, shaded_, later_rounding_, lit_,
           {});
    p.trace_into(out);
    p.draw(object, x, y, z, orientation, animation, plain_);
}

} // namespace starspeed::games::space3d
