// The 3D model catalogs (.ZDT) as Wavefront OBJ files, and the palette catalogs (.CAT).
#include "formats/original/cat.h"
#include "formats/original/model.h"
#include "formats/original/packed.h"
#include "formats/original/pic.h"
#include "import/exporter_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <sstream>

namespace starspeed::import::detail {

namespace {

/// The palette every ship is drawn in; a model's own member replaces the colours it defines.
constexpr const char* ship_palette = "US3D.PAL";

std::string upper(std::string s) {
    for (auto& c : s)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string two_digits(std::size_t n) {
    char text[24];
    std::snprintf(text, sizeof text, "%02zu", n);
    return text;
}

std::string hex(int n) {
    char text[16];
    std::snprintf(text, sizeof text, "%02x", n);
    return text;
}

/// The colour a filled polygon of colour `c` has when the light neither brightens nor darkens it:
/// colours from 0x40 up stand for a ramp of 32 shades, of which this is the middle one.
int unlit_colour(int c) {
    return c < 0x40 ? c : (c & 0xE0) + 0x10;
}

/// The vertex loops the edges of a polygon make. Edges that do not close make an open chain, which
/// is returned as it runs.
std::vector<std::vector<int>> loops_of(const formats::model& m,
                                       const std::vector<std::uint8_t>& edges) {
    std::vector<std::pair<int, int>> left;
    for (const auto e : edges)
        if (e < m.edges.size() && m.edges[e].a != m.edges[e].b)
            left.emplace_back(m.edges[e].a, m.edges[e].b);
    std::vector<std::vector<int>> loops;
    while (!left.empty()) {
        std::vector<int> chain{left.front().first, left.front().second};
        left.erase(left.begin());
        while (chain.back() != chain.front()) {
            // Onwards from the end, or backwards from the start of a chain that is still open.
            auto touches = [&](int v) {
                return std::find_if(left.begin(), left.end(),
                                    [&](const auto& e) { return e.first == v || e.second == v; });
            };
            auto next = touches(chain.back());
            if (next != left.end()) {
                chain.push_back(next->first == chain.back() ? next->second : next->first);
            } else if (next = touches(chain.front()); next != left.end()) {
                chain.insert(chain.begin(),
                             next->first == chain.front() ? next->second : next->first);
            } else {
                break;
            }
            left.erase(next);
        }
        if (chain.size() > 1 && chain.back() == chain.front())
            chain.pop_back();
        loops.push_back(std::move(chain));
    }
    return loops;
}

/// Whether the loop turns the wrong way about the face's normal (OBJ faces run anticlockwise seen
/// from outside).
bool faces_inwards(const formats::model& m, const std::vector<int>& loop,
                   const formats::model_face& face) {
    double x = 0, y = 0, z = 0; // the loop's own normal (Newell's method)
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const auto& a = m.vertices[static_cast<std::size_t>(loop[i])];
        const auto& b = m.vertices[static_cast<std::size_t>(loop[(i + 1) % loop.size()])];
        x += double(a.y - b.y) * double(a.z + b.z);
        y += double(a.z - b.z) * double(a.x + b.x);
        z += double(a.x - b.x) * double(a.y + b.y);
    }
    return x * face.nx + y * face.ny + z * face.nz < 0;
}

std::string condition_name(const formats::model_condition& c) {
    return "_if_" + std::to_string(c.slot) + "_is_" + std::to_string(c.want);
}

struct obj_text {
    std::string text;
    int polygons = 0, lines = 0, points = 0;
};

/// One model as an OBJ file. `used_face` and `used_line` collect the colours it names.
obj_text to_obj(const formats::model& m, const std::string& header, const std::string& library,
                std::set<int>& used_face, std::set<int>& used_line) {
    using kind = formats::model_command::kind;
    obj_text out;
    std::ostringstream s;
    s << header << "mtllib " << library << "\n";
    for (const auto& v : m.vertices)
        s << "v " << v.x << ' ' << v.y << ' ' << v.z << '\n';

    std::string group, material;
    const auto count = static_cast<int>(m.vertices.size());
    auto select = [&](int vertex, const std::string& conditions, const std::string& colour) {
        const std::string g =
            "part" + std::to_string(m.vertices[static_cast<std::size_t>(vertex)].part) + conditions;
        if (g != group)
            s << "g " << (group = g) << '\n';
        if (colour != material)
            s << "usemtl " << (material = colour) << '\n';
    };
    auto in_range = [&](const std::vector<int>& vertices) {
        return !vertices.empty() &&
               std::all_of(vertices.begin(), vertices.end(), [&](int v) { return v < count; });
    };
    auto element = [&](char type, const std::vector<int>& vertices) {
        s << type;
        for (const int v : vertices)
            s << ' ' << v + 1;
        s << '\n';
    };

    for (std::size_t f = 0; f < m.lists.size(); ++f) {
        // A catalog without faces has one list and no normals.
        const auto* face = f < m.faces.size() ? &m.faces[f] : nullptr;
        std::string face_conditions;
        if (face)
            for (const auto& p : face->prefix)
                if (p.what == formats::model_face_prefix::kind::condition)
                    face_conditions += condition_name(p.condition);
        std::string pending;
        for (const auto& cmd : m.lists[f]) {
            if (cmd.what == kind::end)
                break;
            if (cmd.what == kind::condition) {
                pending += condition_name(cmd.condition);
                continue;
            }
            const std::string conditions = face_conditions + pending;
            pending.clear();
            if (cmd.what == kind::points) {
                for (const int v : cmd.items) {
                    if (v >= count)
                        continue;
                    used_line.insert(cmd.color);
                    select(v, conditions, "line_" + hex(cmd.color));
                    element('p', {v});
                    ++out.points;
                }
            } else if (cmd.what == kind::lines) {
                for (const auto e : cmd.items) {
                    if (e >= m.edges.size())
                        continue;
                    const std::vector<int> ends{m.edges[e].a, m.edges[e].b};
                    if (!in_range(ends))
                        continue;
                    used_line.insert(cmd.color);
                    select(ends[0], conditions, "line_" + hex(cmd.color));
                    element('l', ends);
                    ++out.lines;
                }
            } else if (cmd.color != 0xFF) { // (colour 0xFF is never drawn)
                for (auto loop : loops_of(m, cmd.items)) {
                    if (!in_range(loop))
                        continue;
                    used_face.insert(cmd.color);
                    select(loop[0], conditions, "face_" + hex(cmd.color));
                    if (loop.size() < 3) {
                        element('l', loop);
                        ++out.lines;
                        continue;
                    }
                    if (face && faces_inwards(m, loop, *face))
                        std::reverse(loop.begin(), loop.end());
                    element('f', loop);
                    ++out.polygons;
                }
            }
        }
    }
    out.text = s.str();
    return out;
}

std::string to_mtl(const std::string& header, const std::optional<content::palette>& palette,
                   const std::set<int>& faces, const std::set<int>& lines) {
    std::ostringstream s;
    s << header;
    auto material = [&](const std::string& name, int index) {
        const auto c = palette ? palette->colors[static_cast<std::size_t>(index)]
                               : content::rgb{128, 128, 128};
        char text[64];
        std::snprintf(text, sizeof text, "Kd %.4f %.4f %.4f\n", c.r / 255.0, c.g / 255.0,
                      c.b / 255.0);
        s << "\nnewmtl " << name << "\n# palette colour " << index << '\n' << text;
    };
    for (const int c : faces)
        material("face_" + hex(c), unlit_colour(c));
    for (const int c : lines)
        material("line_" + hex(c), c);
    return s.str();
}

} // namespace

void exporter::load_palettes() {
    for (const auto& path : game.list()) {
        if (!path.ends_with(".cat"))
            continue;
        const auto data = game.read(path);
        if (!data)
            continue;
        const auto members = formats::parse_cat(*data);
        if (!members)
            continue;
        for (const auto& e : *members)
            if (auto pic = formats::parse_pic(formats::cat_member(*data, e)); pic && pic->palette)
                palettes.emplace(upper(e.name), *pic->palette);
    }
}

void exporter::model(const std::string& file, core::byte_view data) {
    const std::string name = stem(file);
    put("models/" + file, data); // the original
    auto raw = formats::unpack_data_file(data);
    if (!raw)
        return skip(file, raw.error().message);
    put("models/" + name + ".bin", *raw);
    const auto catalog = formats::parse_model_catalog(*raw);
    if (!catalog)
        return skip(file, "unpacked, but not converted: " + catalog.error().message);

    // The colours: the ships' palette, under the model's own where it has one.
    std::optional<content::palette> colours;
    std::string from;
    for (const auto& member : {std::string(ship_palette), upper(name) + ".PAL"}) {
        const auto it = palettes.find(member);
        if (it == palettes.end() || from.ends_with(member))
            continue;
        if (!colours)
            colours.emplace();
        for (int i = it->second.first; i <= it->second.last && i < 256; ++i)
            colours->colors[static_cast<std::size_t>(i)] =
                it->second.colors.colors[static_cast<std::size_t>(i)];
        from += (from.empty() ? "" : ", then ") + member;
    }

    const std::string dir = "models/" + name + "/";
    const std::string library = name + ".mtl";
    std::set<int> used_face, used_line;
    toml::array objects;
    for (std::size_t n = 0; n < catalog->objects.size(); ++n) {
        toml::array levels;
        std::map<std::uint16_t, std::string> done; // levels may share one model
        const auto& detail = catalog->objects[n].detail;
        for (std::size_t k = 0; k < detail.size(); ++k) {
            const auto& m = detail[k].body;
            toml::table level;
            level.insert("limit", detail[k].limit);
            level.insert("radius", m.radius);
            toml::array parts;
            for (const auto& p : m.parts) {
                toml::table part;
                part.insert("angle_slot", p.angle_slot);
                part.insert("axis", p.axis);
                part.insert("pivot", toml::array{p.pivot[0], p.pivot[1], p.pivot[2]});
                parts.push_back(std::move(part));
            }
            level.insert("moving_parts", std::move(parts));
            if (const auto it = done.find(detail[k].offset); it != done.end()) {
                level.insert("file", it->second);
            } else if (m.vertex_count < 0) {
                skip(file, "object " + std::to_string(n) +
                               ": its vertices are numbers into a table of the program's");
            } else if (!m.vertices.empty()) {
                const std::string obj =
                    "object_" + two_digits(n) + (k ? "_level_" + std::to_string(k) : "") + ".obj";
                const std::string header =
                    "# " + file + ", object " + std::to_string(n) + ", level of detail " +
                    std::to_string(k) +
                    ". The game's units and axes (right handed, y up), moving parts at rest.\n";
                const auto text = to_obj(m, header, library, used_face, used_line);
                put_text(dir + obj, text.text);
                level.insert("file", obj);
                level.insert("vertices", static_cast<std::int64_t>(m.vertices.size()));
                level.insert("polygons", text.polygons);
                level.insert("lines", text.lines);
                level.insert("points", text.points);
                done.emplace(detail[k].offset, obj);
            }
            levels.push_back(std::move(level));
        }
        toml::table object;
        object.insert("number", static_cast<std::int64_t>(n));
        object.insert("level", std::move(levels));
        objects.push_back(std::move(object));
    }
    toml::table t;
    t.insert("colours_from", from);
    t.insert("object", std::move(objects));
    put_toml(dir + "model.toml", t,
             "The objects of " + file +
                 " and their levels of detail, nearest first. A level without\n"
                 "a `file` has nothing to draw.");
    put_text(dir + library, to_mtl("# Colours of " + file + " from " +
                                       (from.empty() ? "no palette" : from) + ".\n",
                                   colours, used_face, used_line));
}

void exporter::catalog(const std::string& file, core::byte_view data) {
    const auto members = formats::parse_cat(data);
    if (!members)
        return skip(file, members.error().message);
    put("palettes/" + file, data); // the original
    for (const auto& e : *members) {
        const auto bytes = formats::cat_member(data, e);
        put("palettes/" + e.name + ".bin", bytes);
        const auto pic = formats::parse_pic(bytes);
        if (!pic || !pic->palette) {
            skip(file, e.name + ": no palette to convert");
            continue;
        }
        toml::array colours;
        for (int i = pic->palette->first; i <= pic->palette->last && i < 256; ++i) {
            const auto c = pic->palette->colors.colors[static_cast<std::size_t>(i)];
            colours.push_back("#" + hex(c.r) + hex(c.g) + hex(c.b));
        }
        toml::table t;
        t.insert("first", pic->palette->first);
        t.insert("colours", std::move(colours));
        put_toml("palettes/" + e.name + ".toml", t,
                 "The colours the catalog member " + e.name + " defines, from number `first` on.");
    }
}

} // namespace starspeed::import::detail
