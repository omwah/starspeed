#include "wide/formats/gltf_read.h"

#include "core/words.h"

#define CGLTF_IMPLEMENTATION
#include <algorithm>
#include <cgltf.h>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::formats {

namespace {

/// Whether every number of `values` is one: not infinite, nor what is no number.
template <std::size_t N> bool all_finite(const std::vector<std::array<float, N>>& values) {
    return std::ranges::all_of(values, [](const auto& value) {
        return std::ranges::all_of(value, [](float v) { return std::isfinite(v); });
    });
}

constexpr std::size_t most_triangles = 1000000;
constexpr std::size_t most_points = 4000000;         ///< points in all the meshes together
constexpr double most_seconds = 1000000;             ///< of a clip: eleven days
constexpr std::size_t most_motion = 64u << 20;       ///< numbers of all the clips together
constexpr std::size_t most_shifts = 64u << 20;       ///< numbers of all the shapes together
constexpr std::size_t most_shape_names = 1u << 20;   ///< of all the parts together
constexpr float farthest_shift = 1e12f;              ///< of a point by a shape: as above
constexpr float most_level = 1e6f;                   ///< of a shape: what comes of it is a number
constexpr std::size_t most_image_bytes = 256u << 20; ///< bytes of all the pictures together

struct gltf_deleter {
    void operator()(cgltf_data* data) const { cgltf_free(data); }
};

core::error bad(const std::string& why) {
    return core::error{core::errc::bad_format, core::tr("gltf_read.bad_gltf_file", {why})};
}

/// Reads an accessor of `width` floats for each element.
template <std::size_t N>
bool read_floats(const cgltf_accessor* accessor, std::vector<std::array<float, N>>& out) {
    // (An accessor with no data behind it reads as zeros: nothing a file may make us fill in.)
    if (!accessor->buffer_view || accessor->count > most_points)
        return false;
    out.resize(accessor->count);
    for (cgltf_size i = 0; i < accessor->count; ++i)
        if (!cgltf_accessor_read_float(accessor, i, out[i].data(), N))
            return false;
    return true;
}

} // namespace

namespace {
using gltf_file = std::unique_ptr<cgltf_data, gltf_deleter>;
core::result<gltf_file> open_file(std::span<const std::uint8_t> file);
core::result<gltf_model> read_model(std::span<const std::uint8_t> file);
void add_motion(const cgltf_data& data, std::shared_ptr<const model_motion>& motion,
                std::string& fault, std::vector<std::string>& ignored);

/// A material's colour run from the text of its `extras` (a JSON object): the rows of `colours`,
/// one to eight of three whole numbers 0 to 255 each. Anything else: none.
std::vector<std::array<std::uint8_t, 3>> colour_run(const char* extras) {
    std::vector<std::array<std::uint8_t, 3>> run;
    if (!extras)
        return run;
    const char* at = std::strstr(extras, "\"colours\"");
    if (!at)
        return run;
    at += 9;
    const auto skip = [&at] {
        while (*at == ' ' || *at == '\t' || *at == '\n' || *at == '\r')
            ++at;
    };
    const auto take = [&at, &skip](char c) {
        skip();
        if (*at != c)
            return false;
        ++at;
        return true;
    };
    if (!take(':') || !take('['))
        return {};
    do {
        std::array<std::uint8_t, 3> row{};
        if (!take('['))
            return {};
        for (std::size_t ch = 0; ch < 3; ++ch) {
            skip();
            int value = 0, digits = 0;
            for (; *at >= '0' && *at <= '9' && digits < 4; ++at, ++digits)
                value = value * 10 + (*at - '0');
            if (digits == 0 || value > 255 || !take(ch < 2 ? ',' : ']'))
                return {};
            row[ch] = static_cast<std::uint8_t>(value);
        }
        run.push_back(row);
    } while (run.size() <= 8 && take(','));
    if (run.size() > 8 || !take(']'))
        return {};
    return run;
}

} // namespace

core::result<gltf_model> decode_gltf(std::span<const std::uint8_t> file) {
    try {
        return read_model(file);
    } catch (const std::bad_alloc&) {
        return std::unexpected(bad(core::tr("gltf_read.needs_more_memory_than_game")));
    } catch (const std::length_error&) {
        return std::unexpected(bad(core::tr("gltf_read.needs_more_memory_than_game")));
    }
}

core::result<gltf_motion> decode_gltf_motion(std::span<const std::uint8_t> file) {
    try {
        auto data = open_file(file);
        if (!data)
            return std::unexpected(data.error());
        gltf_motion out;
        add_motion(**data, out.motion, out.motion_fault, out.ignored);
        return out;
    } catch (const std::bad_alloc&) {
        return std::unexpected(bad(core::tr("gltf_read.needs_more_memory_than_game")));
    } catch (const std::length_error&) {
        return std::unexpected(bad(core::tr("gltf_read.needs_more_memory_than_game")));
    }
}

namespace {

/// Text of the file as it is meant: JSON may write a letter as its number (\u00e9), which the
/// reader of the file leaves so.
std::string plain_text(const char* text) {
    std::string out;
    if (!text)
        return out;
    const std::string_view in(text);
    // (The four hex digits at `at` as a number, or -1.)
    const auto unit = [in](std::size_t at) {
        int value = 0;
        for (std::size_t n = at; n < at + 4; ++n) {
            const char c = n < in.size() ? in[n] : ' ';
            const int digit = c >= '0' && c <= '9'   ? c - '0'
                              : c >= 'a' && c <= 'f' ? c - 'a' + 10
                              : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                     : -1;
            if (digit < 0)
                return -1;
            value = value * 16 + digit;
        }
        return value;
    };
    for (std::size_t at = 0; at < in.size(); ++at) {
        if (in[at] != '\\' || at + 1 == in.size()) {
            out += in[at];
            continue;
        }
        const char kind = in[++at];
        if (kind != 'u') {
            constexpr std::string_view names = "bfnrt", meant = "\b\f\n\r\t";
            const auto which = names.find(kind);
            out += which == std::string_view::npos ? kind : meant[which];
            continue;
        }
        int letter = unit(at + 1);
        if (letter < 0)
            continue;
        at += 4;
        // (One past the first 65536 is written as two numbers; half of one is no letter.)
        if (letter >= 0xD800 && letter < 0xDC00 && in.substr(at + 1, 2) == "\\u")
            if (const int low = unit(at + 3); low >= 0xDC00 && low < 0xE000) {
                letter = 0x10000 + (letter - 0xD800) * 0x400 + (low - 0xDC00);
                at += 6;
            }
        if (letter >= 0xD800 && letter < 0xE000)
            letter = 0xFFFD;
        const auto put = [&out](int byte) { out += static_cast<char>(byte); };
        if (letter < 0x80) {
            put(letter);
        } else if (letter < 0x800) {
            put(0xC0 | letter >> 6), put(0x80 | (letter & 0x3F));
        } else if (letter < 0x10000) {
            put(0xE0 | letter >> 12), put(0x80 | (letter >> 6 & 0x3F)), put(0x80 | (letter & 0x3F));
        } else {
            put(0xF0 | letter >> 18), put(0x80 | (letter >> 12 & 0x3F));
            put(0x80 | (letter >> 6 & 0x3F)), put(0x80 | (letter & 0x3F));
        }
    }
    return out;
}

/// Whether `count` elements of `element` bytes, `stride` apart from `offset` on, lie in `size`
/// bytes.
bool fits(cgltf_size offset, cgltf_size stride, cgltf_size count, cgltf_size element,
          cgltf_size size) {
    if (count == 0)
        return true;
    if (element > size || offset > size - element)
        return false;
    return stride == 0 || count - 1 <= (size - element - offset) / stride;
}

/// Whether all the numbers of the file lie in its data. (`cgltf_validate` asks the same, but in
/// sums that huge numbers in a file carry round past the largest there is to a small one.)
bool data_in_reach(const cgltf_data& data) {
    for (cgltf_size i = 0; i < data.buffer_views_count; ++i) {
        const auto& view = data.buffer_views[i];
        if (!fits(view.offset, 1, view.size, 1, view.buffer->size))
            return false;
    }
    for (cgltf_size i = 0; i < data.accessors_count; ++i) {
        const auto& a = data.accessors[i];
        const auto element = cgltf_calc_size(a.type, a.component_type);
        if (a.buffer_view && !fits(a.offset, a.stride, a.count, element, a.buffer_view->size))
            return false;
        if (!a.is_sparse)
            continue;
        const auto index = cgltf_component_size(a.sparse.indices_component_type);
        if (!fits(a.sparse.indices_byte_offset, index, a.sparse.count, index,
                  a.sparse.indices_buffer_view->size) ||
            !fits(a.sparse.values_byte_offset, element, a.sparse.count, element,
                  a.sparse.values_buffer_view->size))
            return false;
    }
    return true;
}

/// The file opened, with its data in reach and its parts judged to fit together.
core::result<gltf_file> open_file(std::span<const std::uint8_t> file) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    if (const auto r = cgltf_parse(&options, file.data(), file.size(), &raw);
        r != cgltf_result_success)
        return std::unexpected(bad(core::tr("gltf_read.cannot_read")));
    gltf_file data(raw);
    // (no base path is given, so that only the file's own data and data URIs are read, never
    // another file)
    for (cgltf_size i = 0; i < data->buffers_count; ++i) {
        const cgltf_buffer& buffer = data->buffers[i];
        if (buffer.uri &&
            std::strncmp(buffer.uri, "data:", 5) != 0) // (no name: the file's own chunk)
            return std::unexpected(bad(core::tr("gltf_read.names_another_file")));
    }
    if (const auto r = cgltf_load_buffers(&options, data.get(), nullptr); r != cgltf_result_success)
        return std::unexpected(bad(core::tr("gltf_read.data_cannot_read")));
    if (!data_in_reach(*data) || cgltf_validate(data.get()) != cgltf_result_success)
        return std::unexpected(bad(core::tr("gltf_read.parts_do_not_fit_together")));
    return data;
}

/// Reads an accessor of `width` numbers for each element, every one of them finite, in a row.
bool read_row(const cgltf_accessor* accessor, std::size_t width, std::vector<float>& out) {
    if (!accessor || !accessor->buffer_view || accessor->count > most_points ||
        cgltf_num_components(accessor->type) != width)
        return false;
    out.resize(accessor->count * width);
    for (cgltf_size i = 0; i < accessor->count; ++i)
        if (!cgltf_accessor_read_float(accessor, i, out.data() + i * width, width))
            return false;
    return std::ranges::all_of(out, [](float v) { return std::isfinite(v); });
}

/// A 4 by 4 matrix, a column after another, as the place it gives.
affine place_in(const float* m) {
    affine out;
    for (std::size_t column = 0; column < 4; ++column)
        for (std::size_t row = 0; row < 3; ++row)
            out.m[3 * column + row] = static_cast<double>(m[4 * column + row]);
    return out;
}

bool finite(const affine& a) {
    return std::ranges::all_of(a.m, [](double v) { return std::isfinite(v); });
}

/// How many shapes the mesh of a part can take (0: it has no mesh).
std::size_t shapes_of(const cgltf_node& node) {
    return node.mesh && node.mesh->primitives_count > 0 ? node.mesh->primitives[0].targets_count
                                                        : 0;
}

/// How much of its shape `n` the file leaves the part in.
double level_of(const cgltf_node& node, std::size_t n) {
    const float level = n < node.weights_count         ? node.weights[n]
                        : n < node.mesh->weights_count ? node.mesh->weights[n]
                                                       : 0;
    return std::abs(level) <= most_level ? static_cast<double>(level) : 0;
}

/// The names of the shapes of the part's mesh (one with none goes by its number from 1), and how
/// much of each the file leaves it in.
void read_shape_names(const cgltf_node& node, motion_node& made) {
    const std::size_t count = shapes_of(node);
    for (std::size_t n = 0; n < count; ++n) {
        const char* const name =
            n < node.mesh->target_names_count ? node.mesh->target_names[n] : nullptr;
        made.shapes.push_back(name && *name ? plain_text(name) : std::to_string(n + 1));
        made.levels.push_back(level_of(node, n));
    }
}

/// What a clip does to the shapes of a part, or a sentence that says what is wrong of it.
std::string read_shape_levels(const cgltf_animation_channel& from, const std::string& clip,
                              motion_channel& channel) {
    const std::size_t count = shapes_of(*from.target_node);
    const std::string part = plain_text(from.target_node->name);
    channel.what = motion_channel::of::shapes;
    if (count == 0 || !read_row(from.sampler->input, 1, channel.times) || channel.times.empty() ||
        !std::ranges::is_sorted(channel.times) || channel.times.front() < 0 ||
        static_cast<double>(channel.times.back()) > most_seconds ||
        !read_row(from.sampler->output, 1, channel.values) ||
        channel.values.size() != channel.times.size() * count *
                                     (channel.between == motion_channel::way::curve ? 3u : 1u) ||
        !std::ranges::all_of(channel.values, [](float v) { return std::abs(v) <= most_level; }))
        return core::tr("gltf_read.clip_shapes_cannot_read", {clip, part});
    for (std::size_t n = 0; n < count; ++n)
        channel.shapes.push_back(static_cast<int>(n));
    return {};
}

/// The model's tree, skins and clips; an error is a sentence that says what is wrong of them.
/// `ignored` is told what is left out of the clips.
core::result<model_motion> read_motion(const cgltf_data& data, std::vector<std::string>& ignored) {
    const auto wrong = [](const std::string& why) {
        return std::unexpected(core::error{core::errc::bad_format, why});
    };
    model_motion out;
    std::size_t shape_names = 0;
    for (cgltf_size n = 0; n < data.nodes_count; ++n) {
        const cgltf_node& node = data.nodes[n];
        motion_node made;
        made.name = plain_text(node.name);
        made.parent = node.parent ? static_cast<int>(node.parent - data.nodes) : -1;
        if (node.has_matrix)
            made.whole = place_in(node.matrix);
        if (node.has_translation)
            made.place = {node.translation[0], node.translation[1], node.translation[2]};
        if (node.has_rotation)
            made.turn = {node.rotation[0], node.rotation[1], node.rotation[2], node.rotation[3]};
        if (node.has_scale)
            made.size = {node.scale[0], node.scale[1], node.scale[2]};
        // (Each part has names of its own: many parts of one mesh would fill the memory.)
        if (shape_names += shapes_of(node); shape_names > most_shape_names)
            return wrong(core::tr("gltf_read.more_shape_names_than_game"));
        read_shape_names(node, made);
        out.nodes.push_back(std::move(made));
    }
    // (Each after its parent. There is no ring: the file was judged.)
    std::vector<std::vector<int>> under(out.nodes.size());
    for (std::size_t n = 0; n < out.nodes.size(); ++n)
        if (out.nodes[n].parent < 0)
            out.order.push_back(static_cast<int>(n));
        else
            under[static_cast<std::size_t>(out.nodes[n].parent)].push_back(static_cast<int>(n));
    for (std::size_t at = 0; at < out.order.size(); ++at)
        for (const int n : under[static_cast<std::size_t>(out.order[at])])
            out.order.push_back(n);
    const auto rest = rest_places(out);
    for (std::size_t n = 0; n < rest.size(); ++n)
        if (!finite(rest[n]))
            return wrong(core::tr("gltf_read.part_place_not_number",
                                  {std::to_string(n), out.nodes[n].name}));
    for (cgltf_size s = 0; s < data.skins_count; ++s) {
        const cgltf_skin& skin = data.skins[s];
        const std::string number = std::to_string(s + 1);
        motion_skin made;
        for (cgltf_size j = 0; j < skin.joints_count; ++j)
            made.joints.push_back(static_cast<int>(skin.joints[j] - data.nodes));
        made.binds.resize(made.joints.size());
        if (skin.inverse_bind_matrices) {
            std::vector<float> numbers;
            if (skin.inverse_bind_matrices->count < made.joints.size())
                return wrong(core::tr("gltf_read.skin_has_fewer_binds",
                                      {number, std::to_string(made.joints.size()),
                                       std::to_string(skin.inverse_bind_matrices->count)}));
            if (!read_row(skin.inverse_bind_matrices, 16, numbers))
                return wrong(core::tr("gltf_read.skin_binds_cannot_read", {number}));
            for (std::size_t j = 0; j < made.binds.size(); ++j)
                made.binds[j] = place_in(numbers.data() + 16 * j);
        }
        out.skins.push_back(std::move(made));
    }
    std::size_t held = 0;
    for (cgltf_size a = 0; a < data.animations_count; ++a) {
        const cgltf_animation& animation = data.animations[a];
        motion_clip made;
        made.name = animation.name && *animation.name
                        ? plain_text(animation.name)
                        : core::tr("gltf_read.clip_with_no_name", {std::to_string(a + 1)});
        for (cgltf_size c = 0; c < animation.channels_count; ++c) {
            const cgltf_animation_channel& from = animation.channels[c];
            const bool shapes = from.target_path == cgltf_animation_path_type_weights;
            if (!from.target_node || !from.sampler ||
                (!shapes && from.target_path != cgltf_animation_path_type_translation &&
                 from.target_path != cgltf_animation_path_type_rotation &&
                 from.target_path != cgltf_animation_path_type_scale))
                continue;
            motion_channel channel;
            channel.node = static_cast<int>(from.target_node - data.nodes);
            const bool turn = from.target_path == cgltf_animation_path_type_rotation;
            channel.what = turn ? motion_channel::of::turn
                           : from.target_path == cgltf_animation_path_type_scale
                               ? motion_channel::of::size
                               : motion_channel::of::place;
            channel.between = from.sampler->interpolation == cgltf_interpolation_type_step
                                  ? motion_channel::way::step
                              : from.sampler->interpolation == cgltf_interpolation_type_cubic_spline
                                  ? motion_channel::way::curve
                                  : motion_channel::way::line;
            const auto keep = [&] {
                held += channel.times.size() + channel.values.size();
                made.seconds = std::max(made.seconds, static_cast<double>(channel.times.back()));
                made.channels.push_back(std::move(channel));
            };
            if (shapes) {
                // (Without them the clip moves what else it moves.)
                if (auto why = read_shape_levels(from, made.name, channel); !why.empty())
                    ignored.push_back(std::move(why));
                else
                    keep();
                if (held > most_motion)
                    return wrong(core::tr("gltf_read.more_motion_than_game"));
                continue;
            }
            const std::string part = out.nodes[static_cast<std::size_t>(channel.node)].name;
            if (!read_row(from.sampler->input, 1, channel.times) || channel.times.empty())
                return wrong(core::tr("gltf_read.clip_times_cannot_read", {made.name, part}));
            if (!std::ranges::is_sorted(channel.times) || channel.times.front() < 0)
                return wrong(core::tr("gltf_read.clip_times_go_back", {made.name, part}));
            if (!read_row(from.sampler->output, turn ? 4 : 3, channel.values) ||
                channel.values.size() !=
                    channel.times.size() * (turn ? 4u : 3u) *
                        (channel.between == motion_channel::way::curve ? 3u : 1u))
                return wrong(core::tr("gltf_read.clip_values_cannot_read", {made.name, part}));
            keep();
            if (held > most_motion)
                return wrong(core::tr("gltf_read.more_motion_than_game"));
        }
        if (made.seconds > most_seconds)
            return wrong(core::tr("gltf_read.clip_too_long", {made.name}));
        out.clips.push_back(std::move(made));
    }
    return out;
}

void add_motion(const cgltf_data& data, std::shared_ptr<const model_motion>& motion,
                std::string& fault, std::vector<std::string>& ignored) {
    if (auto read = read_motion(data, ignored))
        motion = std::make_shared<const model_motion>(std::move(*read));
    else
        fault = read.error().message;
}

/// How much each joint of its skin has of each point of the mesh, or a sentence that says what is
/// wrong of it. `held` counts those of all the meshes together.
std::string read_pulls(const cgltf_primitive& prim, std::size_t joints, gltf_mesh& mesh,
                       std::size_t& held) {
    struct set {
        const cgltf_accessor *joints = nullptr, *weights = nullptr;
    };
    std::vector<set> sets;
    for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
        const cgltf_attribute& attribute = prim.attributes[a];
        const bool which = attribute.type == cgltf_attribute_type_joints;
        if ((!which && attribute.type != cgltf_attribute_type_weights) || attribute.index < 0)
            continue;
        const auto n = static_cast<std::size_t>(attribute.index);
        if (n >= prim.attributes_count)
            return core::tr("gltf_read.joints_without_weights", {mesh.name});
        sets.resize(std::max(sets.size(), n + 1));
        (which ? sets[n].joints : sets[n].weights) = attribute.data;
    }
    for (const auto& one : sets)
        if (!one.joints || !one.weights)
            return core::tr("gltf_read.joints_without_weights", {mesh.name});
    for (const auto& one : sets)
        if (!one.joints->buffer_view || !one.weights->buffer_view ||
            one.joints->count != mesh.positions.size() ||
            one.weights->count != mesh.positions.size() ||
            cgltf_num_components(one.joints->type) != 4 ||
            cgltf_num_components(one.weights->type) != 4)
            return core::tr("gltf_read.joints_cannot_read", {mesh.name});
    // (A small file may give many points the same numbers many times over.)
    held += mesh.positions.size() * 4 * sets.size();
    if (held > most_motion)
        return core::tr("gltf_read.more_joints_than_game", {mesh.name});
    mesh.pulls_from.reserve(mesh.positions.size() + 1);
    mesh.pulls_from.push_back(0);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const std::size_t first = mesh.pulls.size();
        double sum = 0;
        for (const auto& one : sets) {
            std::array<cgltf_uint, 4> which{};
            std::array<float, 4> weight{};
            if (!cgltf_accessor_read_uint(one.joints, i, which.data(), 4) ||
                !cgltf_accessor_read_float(one.weights, i, weight.data(), 4))
                return core::tr("gltf_read.joints_cannot_read", {mesh.name});
            for (std::size_t n = 0; n < 4; ++n) {
                if (!std::isfinite(weight[n]))
                    return core::tr("gltf_read.weight_not_number", {mesh.name});
                if (!(weight[n] > 0))
                    continue;
                if (which[n] >= joints)
                    return core::tr("gltf_read.joint_beyond_skin",
                                    {mesh.name, std::to_string(which[n]), std::to_string(joints)});
                mesh.pulls.push_back({which[n], weight[n]});
                sum += static_cast<double>(weight[n]);
            }
        }
        for (std::size_t n = first; n < mesh.pulls.size(); ++n)
            mesh.pulls[n].weight =
                static_cast<float>(static_cast<double>(mesh.pulls[n].weight) / sum);
        mesh.pulls_from.push_back(static_cast<std::uint32_t>(mesh.pulls.size()));
    }
    return {};
}

/// What the file holds that the game makes nothing of, a sentence each.
std::vector<std::string> left_out(const cgltf_data& data) {
    std::vector<std::string> out;
    const auto named = [](const char* name) { return plain_text(name); };
    for (cgltf_size m = 0; m < data.meshes_count; ++m) {
        const auto& mesh = data.meshes[m];
        std::size_t other = 0;
        for (cgltf_size p = 0; p < mesh.primitives_count; ++p)
            other += mesh.primitives[p].type != cgltf_primitive_type_triangles;
        if (other > 0)
            out.push_back(core::tr("gltf_read.left_not_triangles",
                                   {named(mesh.name), std::to_string(other)}));
    }
    if (data.cameras_count > 0)
        out.push_back(core::tr("gltf_read.left_cameras", {std::to_string(data.cameras_count)}));
    if (data.lights_count > 0)
        out.push_back(core::tr("gltf_read.left_lights", {std::to_string(data.lights_count)}));
    std::set<const cgltf_node*> told;
    for (cgltf_size a = 0; a < data.animations_count; ++a)
        for (cgltf_size c = 0; c < data.animations[a].channels_count; ++c) {
            const auto& channel = data.animations[a].channels[c];
            if (channel.target_node && channel.target_node->has_matrix &&
                channel.target_path != cgltf_animation_path_type_weights &&
                told.insert(channel.target_node).second) {
                out.push_back(
                    core::tr("gltf_read.left_matrix",
                             {named(data.animations[a].name), named(channel.target_node->name)}));
            }
        }
    for (cgltf_size m = 0; m < data.materials_count; ++m) {
        const auto& material = data.materials[m];
        if (material.alpha_mode == cgltf_alpha_mode_blend)
            out.push_back(core::tr("gltf_read.left_blend", {named(material.name)}));
        if (!material.has_pbr_metallic_roughness)
            continue;
        const auto& picture = material.pbr_metallic_roughness.base_color_texture;
        if (!picture.texture)
            continue;
        if (!picture.texture->image)
            out.push_back(core::tr("gltf_read.left_picture", {named(material.name)}));
        else if (picture.has_transform || picture.texcoord != 0)
            out.push_back(core::tr("gltf_read.left_shift", {named(material.name)}));
    }
    return out;
}

/// Turns `normals` as the node matrix `m` turns the faces they are of. One that only turns is taken
/// as it is. One that stretches would tip them off their faces and change their length, and the
/// light on them with it: they go by its cofactors then, and come out one long.
void turn_normals(std::vector<std::array<float, 3>>& normals, const float* m) {
    const auto along = [m](std::size_t a, std::size_t b) {
        return m[4 * a] * m[4 * b] + m[4 * a + 1] * m[4 * b + 1] + m[4 * a + 2] * m[4 * b + 2];
    };
    bool only_turns = true;
    for (std::size_t a = 0; a < 3; ++a)
        for (std::size_t b = a; b < 3; ++b)
            only_turns = only_turns && std::abs(along(a, b) - (a == b ? 1.0f : 0.0f)) < 1e-4f;
    if (only_turns) {
        for (auto& v : normals) {
            const float x = v[0], y = v[1], z = v[2];
            v = {m[0] * x + m[4] * y + m[8] * z, m[1] * x + m[5] * y + m[9] * z,
                 m[2] * x + m[6] * y + m[10] * z};
        }
        return;
    }
    const auto cofactor = [m](std::size_t row, std::size_t column) {
        const auto at = [m](std::size_t r, std::size_t c) {
            return static_cast<double>(m[4 * (c % 3) + r % 3]);
        };
        return at(row + 1, column + 1) * at(row + 2, column + 2) -
               at(row + 1, column + 2) * at(row + 2, column + 1);
    };
    std::array<std::array<double, 3>, 3> by{};
    for (std::size_t r = 0; r < 3; ++r)
        for (std::size_t c = 0; c < 3; ++c)
            by[r][c] = cofactor(r, c);
    const double size = static_cast<double>(m[0]) * by[0][0] +
                        static_cast<double>(m[4]) * by[0][1] + static_cast<double>(m[8]) * by[0][2];
    for (auto& v : normals) {
        std::array<double, 3> to{};
        for (std::size_t r = 0; r < 3; ++r)
            for (std::size_t c = 0; c < 3; ++c)
                to[r] += by[r][c] * static_cast<double>(v[c]) * (size < 0 ? -1 : 1);
        // (Folded flat by the matrix, or of no length: left as it is.)
        const double length = std::hypot(to[0], to[1], to[2]);
        if (length > 0)
            for (std::size_t r = 0; r < 3; ++r)
                v[r] = static_cast<float>(to[r] / length);
    }
}

/// The three numbers of each point an accessor of a shape gives, which most often has those of the
/// points the shape moves alone (a sparse one). `count`: the points of the mesh.
bool read_shape(const cgltf_accessor& a, std::size_t count,
                std::vector<std::array<float, 3>>& out) {
    // (The reader takes the numbers of a sparse one to be as far apart as those it is laid over.)
    if (a.count != count || a.type != cgltf_type_vec3 || (!a.buffer_view && !a.is_sparse) ||
        (a.is_sparse && a.stride != cgltf_calc_size(a.type, a.component_type)))
        return false;
    out.assign(count, {});
    return cgltf_accessor_unpack_floats(&a, out.front().data(), 3 * count) == 3 * count &&
           all_finite(out);
}

/// How each shape of `prim` moves the points of `mesh`, whose points and normals are as the file
/// has them still and are to be placed by `world`; or a sentence that says what is wrong of it.
/// `held` counts the numbers of all the meshes together.
std::string read_shifts(const cgltf_primitive& prim, gltf_mesh& mesh, const float* world,
                        std::size_t& held) {
    const std::size_t count = mesh.positions.size();
    std::vector<std::pair<std::uint32_t, gltf_mesh::shift>> all;
    std::vector<std::array<float, 3>> by, tip, before, after;
    for (cgltf_size t = 0; t < prim.targets_count; ++t) {
        by.clear(), tip.clear();
        const auto& target = prim.targets[t];
        for (cgltf_size a = 0; a < target.attributes_count; ++a) {
            const auto& attribute = target.attributes[a];
            const bool place = attribute.type == cgltf_attribute_type_position;
            if (attribute.index != 0 || (!place && attribute.type != cgltf_attribute_type_normal))
                continue;
            held += 3 * count;
            if (held > most_shifts)
                return core::tr("gltf_read.more_shapes_than_game", {mesh.name});
            if (!read_shape(*attribute.data, count, place ? by : tip))
                return core::tr("gltf_read.shape_cannot_read", {mesh.name, std::to_string(t + 1)});
        }
        if (by.empty() && tip.empty())
            continue;
        const std::size_t first = all.size();
        before.clear(), after.clear();
        for (std::size_t i = 0; i < count; ++i) {
            constexpr std::array<float, 3> none{};
            gltf_mesh::shift one;
            one.shape = static_cast<std::uint32_t>(t);
            const auto d = by.empty() ? none : by[i];
            const auto n = tip.empty() || mesh.normals.empty() ? none : tip[i];
            if (d == none && n == none)
                continue;
            for (std::size_t r = 0; r < 3; ++r)
                one.by[r] = world[r] * d[0] + world[4 + r] * d[1] + world[8 + r] * d[2];
            if (!mesh.normals.empty()) {
                const auto& was = mesh.normals[i];
                before.push_back(was);
                after.push_back({was[0] + n[0], was[1] + n[1], was[2] + n[2]});
            }
            all.emplace_back(static_cast<std::uint32_t>(i), one);
        }
        turn_normals(before, world), turn_normals(after, world);
        for (std::size_t k = 0; k < before.size(); ++k)
            for (std::size_t r = 0; r < 3; ++r)
                all[first + k].second.tip[r] = after[k][r] - before[k][r];
    }
    if (all.empty())
        return {};
    for (const auto& [point, one] : all)
        for (std::size_t r = 0; r < 3; ++r)
            if (!(std::abs(one.by[r]) <= farthest_shift && std::abs(one.tip[r]) <= farthest_shift))
                return core::tr("gltf_read.shape_cannot_read",
                                {mesh.name, std::to_string(one.shape + 1)});
    std::ranges::stable_sort(all, {}, &std::pair<std::uint32_t, gltf_mesh::shift>::first);
    mesh.shifts_from.reserve(count + 1);
    mesh.shifts.reserve(all.size());
    std::size_t at = 0;
    for (std::size_t i = 0; i < count; ++i) {
        mesh.shifts_from.push_back(static_cast<std::uint32_t>(at));
        for (; at < all.size() && all[at].first == i; ++at)
            mesh.shifts.push_back(all[at].second);
    }
    mesh.shifts_from.push_back(static_cast<std::uint32_t>(at));
    return {};
}

/// Has the points of `mesh`, placed, be as the file leaves them in its shapes.
void leave_in_shapes(gltf_mesh& mesh, const cgltf_node& node) {
    if (std::ranges::all_of(mesh.shifts, [&](const gltf_mesh::shift& shift) {
            return level_of(node, shift.shape) == 0;
        }))
        return;
    for (std::size_t i = 0; i < mesh.positions.size(); ++i)
        for (auto n = mesh.shifts_from[i]; n < mesh.shifts_from[i + 1]; ++n) {
            const auto& shift = mesh.shifts[n];
            const auto level = static_cast<float>(level_of(node, shift.shape));
            for (std::size_t r = 0; r < 3; ++r) {
                mesh.positions[i][r] += level * shift.by[r];
                if (!mesh.normals.empty())
                    mesh.normals[i][r] += level * shift.tip[r];
            }
        }
    for (auto& v : mesh.normals) {
        const float length = std::hypot(v[0], v[1], v[2]);
        if (length > 0)
            for (float& part_of : v)
                part_of /= length;
    }
}

/// The bytes of a "data:" address that gives them as base64 (none: it is not one).
core::byte_vector from_base64(std::string_view address) {
    const auto comma = address.find(',');
    if (comma == std::string_view::npos || !address.substr(0, comma).ends_with(";base64"))
        return {};
    core::byte_vector out;
    std::uint32_t held = 0;
    int bits = 0;
    for (const char c : address.substr(comma + 1)) {
        const int value = c >= 'A' && c <= 'Z'   ? c - 'A'
                          : c >= 'a' && c <= 'z' ? c - 'a' + 26
                          : c >= '0' && c <= '9' ? c - '0' + 52
                          : c == '+'             ? 62
                          : c == '/'             ? 63
                                                 : -1;
        if (c == '=')
            break;
        if (value < 0)
            return {};
        held = held << 6 | static_cast<std::uint32_t>(value);
        if ((bits += 6) >= 8)
            out.push_back(static_cast<std::uint8_t>(held >> (bits -= 8)));
    }
    return out;
}

/// Whether the box from `lo` to `hi` goes to the same place by both, but for a thousandth of it.
bool same_place(const affine& a, const affine& b, const std::array<double, 3>& lo,
                const std::array<double, 3>& hi) {
    const auto apart = [](const std::array<double, 3>& p, const std::array<double, 3>& q) {
        return std::hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
    };
    const double most = 1e-3 * std::min(apart(a.at(lo), a.at(hi)), apart(b.at(lo), b.at(hi)));
    for (unsigned corner = 0; corner < 8; ++corner) {
        std::array<double, 3> p{};
        for (std::size_t k = 0; k < 3; ++k)
            p[k] = corner >> k & 1 ? hi[k] : lo[k];
        if (!(apart(a.at(p), b.at(p)) <= most))
            return false;
    }
    return true;
}

/// Where the joints that bend a mesh have it, as the file leaves them, where they all have it in
/// one place and it is not that of its part (`part`): programs that make models often leave a part
/// at another size than its skin. (Where the joints disagree, the model is not left as it was
/// bound, and it is where its part is.)
std::optional<affine> place_by_joints(const model_motion& motion, const std::vector<affine>& rest,
                                      const gltf_mesh& mesh, const affine& part) {
    if (mesh.skin < 0 || mesh.pulls.empty())
        return std::nullopt;
    std::array<double, 3> lo, hi;
    for (std::size_t k = 0; k < 3; ++k) {
        const auto [least, most] = std::ranges::minmax(
            mesh.positions | std::views::transform([k](const auto& p) { return p[k]; }));
        lo[k] = static_cast<double>(least), hi[k] = static_cast<double>(most);
    }
    const auto& skin = motion.skins[static_cast<std::size_t>(mesh.skin)];
    std::vector<bool> seen(skin.joints.size());
    std::optional<affine> out;
    for (const auto& pull : mesh.pulls) {
        if (seen[pull.joint])
            continue;
        seen[pull.joint] = true;
        const auto at =
            rest[static_cast<std::size_t>(skin.joints[pull.joint])] * skin.binds[pull.joint];
        if (!out)
            out = at;
        else if (!same_place(*out, at, lo, hi))
            return std::nullopt;
    }
    if (!out || !finite(*out) || !inverse(*out) || same_place(*out, part, lo, hi))
        return std::nullopt;
    return out;
}

core::result<gltf_model> read_model(std::span<const std::uint8_t> file) {
    auto opened = open_file(file);
    if (!opened)
        return std::unexpected(opened.error());
    const gltf_file data = std::move(*opened);
    gltf_model model;
    model.ignored = left_out(*data);
    add_motion(*data, model.motion, model.motion_fault, model.ignored);
    const auto rest = model.motion ? rest_places(*model.motion) : std::vector<affine>{};
    const auto still = [&model](const std::string& why) {
        model.motion.reset();
        if (model.motion_fault.empty())
            model.motion_fault = why;
    };
    std::size_t triangles = 0, points = 0, image_bytes = 0, held = 0, shifted = 0;
    std::set<const cgltf_mesh*>
        told; // (one whose shapes are damaged, which several parts may have)
    for (cgltf_size n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh)
            continue;
        for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
            const cgltf_primitive& prim = node.mesh->primitives[p];
            if (prim.type != cgltf_primitive_type_triangles)
                continue;
            float world[16];
            cgltf_node_transform_world(&node, world);
            gltf_mesh mesh;
            mesh.name = node.mesh->name ? node.mesh->name : (node.name ? node.name : "");
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                const cgltf_attribute& attribute = prim.attributes[a];
                if (attribute.index != 0)
                    continue;
                if (attribute.type == cgltf_attribute_type_position &&
                    !read_floats<3>(attribute.data, mesh.positions))
                    return std::unexpected(bad(core::tr("gltf_read.position_cannot_read")));
                if (attribute.type == cgltf_attribute_type_normal &&
                    !read_floats<3>(attribute.data, mesh.normals))
                    return std::unexpected(bad(core::tr("gltf_read.normal_cannot_read")));
                if (attribute.type == cgltf_attribute_type_texcoord &&
                    !read_floats<2>(attribute.data, mesh.uvs))
                    return std::unexpected(
                        bad(core::tr("gltf_read.texture_coordinate_cannot_read")));
            }
            if (mesh.positions.empty())
                continue;
            if (!mesh.normals.empty() && mesh.normals.size() != mesh.positions.size())
                return std::unexpected(bad(core::tr("gltf_read.normals_positions_differ_number")));
            if (!mesh.uvs.empty() && mesh.uvs.size() != mesh.positions.size())
                return std::unexpected(
                    bad(core::tr("gltf_read.texture_coordinates_positions_differ_number")));
            points += mesh.positions.size();
            if (points > most_points)
                return std::unexpected(bad(core::tr("gltf_read.more_points_than_game_reads")));
            if (prim.indices) {
                if (!prim.indices->buffer_view || prim.indices->count > 3 * most_triangles)
                    return std::unexpected(bad(core::tr("gltf_read.meshs_indices_cannot_read")));
                mesh.indices.resize(prim.indices->count);
                for (cgltf_size i = 0; i < prim.indices->count; ++i)
                    mesh.indices[i] =
                        static_cast<std::uint32_t>(cgltf_accessor_read_index(prim.indices, i));
            } else {
                mesh.indices.resize(mesh.positions.size());
                for (std::size_t i = 0; i < mesh.indices.size(); ++i)
                    mesh.indices[i] = static_cast<std::uint32_t>(i);
            }
            if (mesh.indices.size() % 3 != 0)
                return std::unexpected(bad(core::tr("gltf_read.meshs_indices_not_threes")));
            for (const auto index : mesh.indices)
                if (index >= mesh.positions.size())
                    return std::unexpected(bad(core::tr("gltf_read.index_beyond_meshs_points")));
            triangles += mesh.indices.size() / 3;
            if (triangles > most_triangles)
                return std::unexpected(bad(core::tr("gltf_read.more_triangles_than_game_reads")));
            mesh.node = static_cast<int>(n);
            if (node.skin) {
                mesh.skin = static_cast<int>(node.skin - data->skins);
                if (const auto why = read_pulls(prim, node.skin->joints_count, mesh, held);
                    !why.empty()) {
                    still(why);
                    mesh.skin = -1;
                    mesh.pulls_from.clear(), mesh.pulls.clear();
                }
            }
            if (model.motion)
                mesh.laid = place_by_joints(*model.motion, rest, mesh, place_in(world));
            if (mesh.laid)
                for (std::size_t column = 0; column < 4; ++column)
                    for (std::size_t row = 0; row < 3; ++row)
                        world[4 * column + row] =
                            static_cast<float>(mesh.laid->m[3 * column + row]);
            if (const auto why = read_shifts(prim, mesh, world, shifted); !why.empty()) {
                mesh.shifts_from.clear(), mesh.shifts.clear();
                if (told.insert(node.mesh).second)
                    model.ignored.push_back(why);
            }
            // The node's place: points by the whole matrix, normals by what keeps them square to
            // the faces.
            for (auto& v : mesh.positions) {
                const float x = v[0], y = v[1], z = v[2];
                v = {world[0] * x + world[4] * y + world[8] * z + world[12],
                     world[1] * x + world[5] * y + world[9] * z + world[13],
                     world[2] * x + world[6] * y + world[10] * z + world[14]};
            }
            turn_normals(mesh.normals, world);
            leave_in_shapes(mesh, node);
            // (What is painted by them takes them for numbers.)
            if (!all_finite(mesh.positions))
                return std::unexpected(
                    bad(core::tr("gltf_read.point_mesh_has_coordinate_infinite", {mesh.name})));
            if (!all_finite(mesh.normals))
                return std::unexpected(
                    bad(core::tr("gltf_read.normal_mesh_infinite_not_number", {mesh.name})));
            if (!all_finite(mesh.uvs))
                return std::unexpected(
                    bad(core::tr("gltf_read.texture_coordinate_mesh_infinite_not", {mesh.name})));
            if (prim.material) {
                if (prim.material->name)
                    mesh.material = prim.material->name;
                std::copy(std::begin(prim.material->emissive_factor),
                          std::end(prim.material->emissive_factor), mesh.emissive.begin());
                mesh.run = colour_run(prim.material->extras.data);
                if (prim.material->alpha_mode == cgltf_alpha_mode_mask &&
                    prim.material->alpha_cutoff > 0) // (not so of one that is no number)
                    mesh.cutoff = prim.material->alpha_cutoff;
            }
            if (prim.material && prim.material->has_pbr_metallic_roughness) {
                const auto& pbr = prim.material->pbr_metallic_roughness;
                std::copy(std::begin(pbr.base_color_factor), std::end(pbr.base_color_factor),
                          mesh.colour.begin());
                if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image)
                    mesh.texture =
                        static_cast<int>(pbr.base_color_texture.texture->image - data->images);
            }
            model.meshes.push_back(std::move(mesh));
        }
    }
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const cgltf_image& image = data->images[i];
        core::byte_vector bytes;
        std::string fault;
        if (image.buffer_view && image.buffer_view->buffer->data) {
            const auto* start = static_cast<const std::uint8_t*>(image.buffer_view->buffer->data) +
                                image.buffer_view->offset;
            image_bytes += image.buffer_view->size;
            if (image_bytes > most_image_bytes)
                return std::unexpected(bad(core::tr("gltf_read.more_picture_data_than_game")));
            bytes.assign(start, start + image.buffer_view->size);
        } else if (image.uri && std::strncmp(image.uri, "data:", 5) == 0) {
            bytes = from_base64(image.uri);
            image_bytes += bytes.size();
            if (image_bytes > most_image_bytes)
                return std::unexpected(bad(core::tr("gltf_read.more_picture_data_than_game")));
            if (bytes.empty())
                fault = core::tr("gltf_read.picture_data_cannot_read");
        } else if (image.uri) {
            fault = core::tr("gltf_read.picture_in_another_file", {plain_text(image.uri)});
        } else {
            fault = core::tr("gltf_read.picture_data_cannot_read");
        }
        model.images.push_back(std::move(bytes));
        model.image_faults.push_back(std::move(fault));
        model.image_names.push_back(image.name && *image.name ? plain_text(image.name)
                                                              : std::to_string(i + 1));
    }
    return model;
}

} // namespace

} // namespace starspeed::formats
