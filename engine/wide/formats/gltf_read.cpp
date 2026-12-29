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
#include <stdexcept>
#include <string>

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
core::result<gltf_model> read_model(std::span<const std::uint8_t> file);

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

namespace {

core::result<gltf_model> read_model(std::span<const std::uint8_t> file) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    if (const auto r = cgltf_parse(&options, file.data(), file.size(), &raw);
        r != cgltf_result_success)
        return std::unexpected(bad(core::tr("gltf_read.cannot_read")));
    std::unique_ptr<cgltf_data, gltf_deleter> data(raw);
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
    if (cgltf_validate(data.get()) != cgltf_result_success)
        return std::unexpected(bad(core::tr("gltf_read.parts_do_not_fit_together")));

    gltf_model model;
    std::size_t triangles = 0, points = 0, image_bytes = 0;
    for (cgltf_size n = 0; n < data->nodes_count; ++n) {
        const cgltf_node& node = data->nodes[n];
        if (!node.mesh)
            continue;
        float world[16];
        cgltf_node_transform_world(&node, world);
        for (cgltf_size p = 0; p < node.mesh->primitives_count; ++p) {
            const cgltf_primitive& prim = node.mesh->primitives[p];
            if (prim.type != cgltf_primitive_type_triangles)
                continue;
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
            // The node's place: points by the whole matrix, normals by its rotation part (as it is,
            // for a transform that does not stretch).
            for (auto& v : mesh.positions) {
                const float x = v[0], y = v[1], z = v[2];
                v = {world[0] * x + world[4] * y + world[8] * z + world[12],
                     world[1] * x + world[5] * y + world[9] * z + world[13],
                     world[2] * x + world[6] * y + world[10] * z + world[14]};
            }
            for (auto& v : mesh.normals) {
                const float x = v[0], y = v[1], z = v[2];
                v = {world[0] * x + world[4] * y + world[8] * z,
                     world[1] * x + world[5] * y + world[9] * z,
                     world[2] * x + world[6] * y + world[10] * z};
            }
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
        if (image.buffer_view && image.buffer_view->buffer->data) {
            const auto* start = static_cast<const std::uint8_t*>(image.buffer_view->buffer->data) +
                                image.buffer_view->offset;
            image_bytes += image.buffer_view->size;
            if (image_bytes > most_image_bytes)
                return std::unexpected(bad(core::tr("gltf_read.more_picture_data_than_game")));
            bytes.assign(start, start + image.buffer_view->size);
        }
        model.images.push_back(std::move(bytes));
    }
    return model;
}

} // namespace

} // namespace starspeed::formats
