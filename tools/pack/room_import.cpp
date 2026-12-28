// `starspeed-pack room import`: makes a room's set file, `rooms/<name>.json`, from a map drawn in
// the Tiled editor and exported as JSON (`.tmj`). The map is read here, by our own reader (no code
// of Tiled's is used); what each layer and property becomes is told in
// docs/modding/experimental/tiled-rooms.md, and what is written is read back by the game's own
// reader of set files before anything is written.
#include "core/json_fault.h"
#include "core/sha256.h"
#include "formats/modern/png.h"
#include "games/wide/room/room_base.h"
#include "games/wide/room/room_set.h"
#include "games/wide/room/walkable.h"
#include "games/wide/supply/pack_palette.h"
#include "pack/pack_tool.h"
#include "pack/palettes.h"
#include "pack/tiled_tiles.h"
#include "pack/written_together.h"
#include "vfs/vfs.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <lodepng.h>
#include <map>
#include <new>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace starspeed::tools::pack {

namespace fs = std::filesystem;
namespace rm = games::room;
using json = nlohmann::json;
using ordered = nlohmann::ordered_json;

namespace {

/// The technical ceilings of a Tiled map the import reads, kept only so that a damaged or hostile
/// file cannot run it out of memory or out of its numbers' range.
namespace tiled_ceilings {
constexpr std::size_t file_bytes = 16u << 20; ///< a map's size
constexpr int nesting = 64;                   ///< objects and lists inside each other
constexpr std::size_t layers = 256;           ///< layers of a map
constexpr std::size_t objects = 8192;         ///< objects of a map, all its layers' together
constexpr std::size_t properties = 64;        ///< properties of a map or of an object
constexpr double place = rm::ceilings::place; ///< a place, each way, in the room's units
} // namespace tiled_ceilings

/// The most a backdrop's file may take, read or written.
constexpr std::uintmax_t most_picture_bytes = 64u << 20;

/// A whole unit from a place Tiled gives in fractions: the nearest, a half rounded up (toward the
/// right and down the picture), as the game rounds an actor's place.
int whole(double v) {
    return static_cast<int>(std::floor(v + 0.5));
}

/// A number as it is told: whole where it is, else to three places at most ("15", "0.25").
std::string number_words(double v) {
    if (std::floor(v) == v && std::fabs(v) < 1e15)
        return std::to_string(static_cast<long long>(v));
    std::string out = std::to_string(std::round(v * 1000) / 1000);
    while (!out.empty() && out.back() == '0')
        out.pop_back();
    if (!out.empty() && out.back() == '.')
        out.pop_back();
    return out;
}

/// `text` as a TOML string: its quotes and backslashes escaped, and its control characters as
/// \uXXXX.
std::string toml_string(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (u < 0x20 || u == 0x7F) {
            static constexpr char hex[] = "0123456789ABCDEF";
            out += "\\u00";
            out += hex[u >> 4];
            out += hex[u & 15];
        } else {
            out += c;
        }
    }
    return out + "\"";
}

/// A whole number `v` is (an integer, or a fraction with nothing after the point, as Tiled may
/// write one), within 2^32 either way; none otherwise.
std::optional<long long> whole_of(const json& v) {
    constexpr long long most = 1LL << 32;
    if (v.is_number_unsigned())
        return v.get<std::uint64_t>() <= static_cast<std::uint64_t>(most)
                   ? std::optional<long long>(static_cast<long long>(v.get<std::uint64_t>()))
                   : std::nullopt;
    if (v.is_number_integer())
        return v.get<long long>() >= -most && v.get<long long>() <= most
                   ? std::optional<long long>(v.get<long long>())
                   : std::nullopt;
    if (v.is_number_float()) {
        const double d = v.get<double>();
        if (std::isfinite(d) && std::floor(d) == d && std::fabs(d) <= static_cast<double>(most))
            return static_cast<long long>(d);
    }
    return std::nullopt;
}

/// A property of the map's or of an object's, as Tiled gives it.
struct property {
    std::string type; ///< "string", "int", "bool", "float", "object", ...
    json value;
};

/// What a Tiled object is drawn as.
enum class shape { rectangle, point, polygon, ellipse, polyline, text, tile };

std::string_view shape_words(shape s) {
    switch (s) {
    case shape::rectangle:
        return "a rectangle";
    case shape::point:
        return "a point";
    case shape::polygon:
        return "a polygon";
    case shape::ellipse:
        return "an ellipse";
    case shape::polyline:
        return "a polyline";
    case shape::text:
        return "a text";
    case shape::tile:
        return "a tile object";
    }
    return "a shape";
}

/// One object of a map, as read.
struct tiled_object {
    long long id = 0;  ///< Tiled's own number
    std::string name;  ///< its name (the room's id of it, in most layers)
    std::string kind;  ///< its class (Tiled's `type`, or `class`)
    std::string layer; ///< the layer it is in
    std::string told;  ///< "layer 'objects', object 7 'door'"
    shape is = shape::rectangle;
    double x = 0, y = 0, w = 0, h = 0;
    std::vector<std::pair<double, double>> corners;           ///< a polygon's, from (x, y)
    std::vector<std::pair<std::string, property>> properties; ///< in the map's order
};

/// The layer names the import knows, in the order they are told.
constexpr std::string_view known_layers[] = {"objects",  "actors",       "entries",
                                             "walkable", "walk_behinds", "marks"};

/// The properties each layer's objects may have (the set file's keys of the same names), and
/// those of the map.
const std::map<std::string, std::vector<std::string>, std::less<>>& allowed_properties() {
    static const std::map<std::string, std::vector<std::string>, std::less<>> allowed{
        {"objects",
         {"name", "sprite", "at", "layer", "shown", "baseline", "walk_to", "facing", "exit", "tag",
          "state"}},
        {"actors",
         {"name", "costume", "facing", "speed", "player", "layer", "shown", "scaled",
          "scale_speed"}},
        {"entries", {"facing"}},
        {"walkable", {}},
        {"walk_behinds", {"baseline"}},
        {"marks", {}},
        {"(map)",
         {"seed", "colour", "outline", "shape", "backdrop", "paletted", "scale_far", "scale_near"}},
    };
    return allowed;
}

/// The kind of value each property is (Tiled's type of it): "string", "int", "bool", or
/// "place" (a string "x, y", or an object reference to a point of `marks`).
std::string_view kind_of_property(std::string_view name) {
    static const std::map<std::string, std::string, std::less<>> kinds{
        {"name", "string"},      {"sprite", "string"},     {"costume", "string"},
        {"facing", "string"},    {"exit", "string"},       {"tag", "string"},
        {"state", "string"},     {"shape", "string"},      {"backdrop", "string"},
        {"scale_far", "string"}, {"scale_near", "string"}, {"at", "place"},
        {"walk_to", "place"},    {"layer", "int"},         {"baseline", "int"},
        {"speed", "int"},        {"seed", "int"},          {"colour", "int"},
        {"outline", "bool"},     {"shown", "bool"},        {"player", "bool"},
        {"scaled", "bool"},      {"scale_speed", "bool"},  {"paletted", "bool"},
    };
    const auto at = kinds.find(name);
    return at == kinds.end() ? std::string_view("string") : std::string_view(at->second);
}

/// Where in the set file a part came from in the map: "objects[2]" from "layer 'objects', object
/// 7 'ledger'".
struct origin {
    std::string place;
    std::string told;
};

/// The order of an object's (and an actor's, an entry's) keys in the set file the import writes.
constexpr std::string_view key_order[] = {"id",       "name",    "sprite", "costume",    "at",
                                          "area",     "walk_to", "facing", "exit",       "layer",
                                          "baseline", "shown",   "tag",    "states",     "state",
                                          "speed",    "player",  "scaled", "scale_speed"};

/// `in`'s keys in the order the import writes them.
ordered in_order(const ordered& in) {
    ordered out = ordered::object();
    for (const auto key : key_order)
        if (const auto at = in.find(std::string(key)); at != in.end())
            out[std::string(key)] = *at;
    for (const auto& [key, value] : in.items())
        if (!out.contains(key))
            out[key] = value;
    return out;
}

/// A value on one line: `{"a": 1, "b": [2, 3]}` (a space after each comma and colon).
std::string compact(const ordered& v) {
    if (v.is_object()) {
        std::string out = "{";
        bool first = true;
        for (const auto& [key, value] : v.items()) {
            out += (first ? "" : ", ") + ordered(key).dump() + ": " + compact(value);
            first = false;
        }
        return out + "}";
    }
    if (v.is_array()) {
        std::string out = "[";
        for (std::size_t i = 0; i < v.size(); ++i)
            out += (i ? ", " : "") + compact(v[i]);
        return out + "]";
    }
    return v.dump();
}

/// The widest a line of a written set file is let go before an element is broken across lines.
constexpr std::size_t line_width = 100;

/// One element of a list of the set file (an object, an area), at four spaces in: its keys on one
/// line while it stays within the width (counting the comma or brace that ends it), the rest on
/// lines of their own, five spaces in.
std::string element(const ordered& v, bool last) {
    std::string out, line = "    {";
    std::size_t i = 0;
    const std::size_t count = v.size();
    for (const auto& [key, value] : v.items()) {
        const std::string member = ordered(key).dump() + ": " + compact(value);
        const bool final = i + 1 == count;
        const std::string ending = final ? (last ? "}" : "},") : ",";
        if (i > 0) {
            if (line.size() + 2 + member.size() + ending.size() > line_width) {
                out += line + ",\n";
                line = "     " + member;
            } else {
                line += ", " + member;
            }
        } else {
            line += member;
        }
        ++i;
    }
    if (count == 0)
        line += "}" + std::string(last ? "" : ",");
    else
        line += last ? "}" : "},";
    return out + line + "\n";
}

/// The set file's text: its keys one to a line, each list of objects an element to a line.
std::string set_text(const ordered& doc) {
    std::string out = "{\n";
    std::size_t i = 0;
    for (const auto& [key, value] : doc.items()) {
        const bool last = ++i == doc.size();
        if (value.is_array() && !value.empty() && value[0].is_object()) {
            out += "  " + ordered(key).dump() + ": [\n";
            for (std::size_t k = 0; k < value.size(); ++k)
                out += element(value[k], k + 1 == value.size());
            out += std::string("  ]") + (last ? "\n" : ",\n");
        } else {
            out += "  " + ordered(key).dump() + ": " + compact(value) + (last ? "\n" : ",\n");
        }
    }
    return out + "}\n";
}

/// Reads a map and makes the set file of it.
class tiled_reader {
public:
    explicit tiled_reader(const tiled_context& context) : context_(context) {}

    core::result<tiled_room> run(std::string_view text) {
        if (text.size() > tiled_ceilings::file_bytes)
            return fail("(file)", "is larger than " +
                                      std::to_string(tiled_ceilings::file_bytes >> 20) +
                                      " MiB (a technical ceiling of the import)");
        if (depth_of(text, tiled_ceilings::nesting) > tiled_ceilings::nesting)
            return fail("(file)", "its objects and lists go more than " +
                                      std::to_string(tiled_ceilings::nesting) +
                                      " deep inside each other (a technical ceiling of the "
                                      "import; a map of Tiled's goes a few deep)");
        const json map = json::parse(text.begin(), text.end(), nullptr, false);
        if (map.is_discarded())
            return core::fail(core::errc::invalid,
                              context_.shown +
                                  ": is not JSON (export the map from Tiled as JSON, "
                                  "a .tmj file; bytes that are no UTF-8 are not "
                                  "JSON either)" +
                                  core::json_fault_note(text));
        if (!map.is_object())
            return fail("(file)", "is not a map of Tiled's: a JSON object with 'layers'");
        if (const auto type = map.find("type");
            type != map.end() && (!type->is_string() || type->get<std::string>() != "map"))
            return fail("(file)", "is not a map of Tiled's (its 'type' is not \"map\": a tileset "
                                  "or a template is not a room)");
        if (auto read = read_map(map); !read)
            return std::unexpected(read.error());
        return make();
    }

private:
    std::unexpected<core::error> fail(const std::string& where, const std::string& what) const {
        return core::fail(core::errc::invalid, context_.shown + ": " + where + ": " + what);
    }

    /// A number of `in` at `key` (none: `otherwise`), finite and within a place's range.
    core::result<double> number(const json& in, const char* key, double otherwise,
                                const std::string& where) const {
        const auto at = in.find(key);
        if (at == in.end() || at->is_null())
            return otherwise;
        if (!at->is_number())
            return fail(where, "'" + std::string(key) + "' is not a number");
        const double v = at->get<double>();
        if (!std::isfinite(v) || std::fabs(v) > tiled_ceilings::place)
            return fail(where, "'" + std::string(key) + "' is " +
                                   (std::isfinite(v) ? "further than " : "no number within ") +
                                   std::to_string(rm::ceilings::place) +
                                   " units either way (a technical ceiling of rooms)");
        return v;
    }

    /// The properties of `in` (a map or an object), in the map's order.
    core::result<std::vector<std::pair<std::string, property>>>
    properties(const json& in, const std::string& where) const {
        std::vector<std::pair<std::string, property>> out;
        const auto at = in.find("properties");
        if (at == in.end() || at->is_null())
            return out;
        if (at->is_object())
            return fail(where, "has its properties in the form of Tiled before 1.2: open the map "
                               "in a later Tiled and export it again");
        if (!at->is_array())
            return fail(where, "'properties' is not a list");
        if (at->size() > tiled_ceilings::properties)
            return fail(where, "has more than " + std::to_string(tiled_ceilings::properties) +
                                   " properties (a technical ceiling of the import)");
        for (const auto& one : *at) {
            if (!one.is_object() || !one.contains("name") || !one.at("name").is_string() ||
                !one.contains("value"))
                return fail(where, "has a property without a name or a value");
            const auto name = one.at("name").get<std::string>();
            if (std::ranges::any_of(out, [&](const auto& p) { return p.first == name; }))
                return fail(where, "has the property '" + printable(name) + "' twice");
            property p;
            p.type = one.contains("type") && one.at("type").is_string()
                         ? one.at("type").get<std::string>()
                         : "string";
            p.value = one.at("value");
            out.emplace_back(name, std::move(p));
        }
        return out;
    }

    /// Reads one object of a layer.
    core::result<tiled_object> object(const json& in, const std::string& layer, std::size_t index) {
        tiled_object o;
        o.layer = layer;
        std::string where =
            "layer '" + printable(layer) + "', object [" + std::to_string(index) + "]";
        if (!in.is_object())
            return fail(where, "is not an object");
        if (const auto id = in.find("id"); id != in.end()) {
            if (!id->is_number_integer() && !id->is_number_unsigned())
                return fail(where, "its 'id' is not a whole number");
            if (id->is_number_unsigned() && id->get<std::uint64_t>() > static_cast<std::uint64_t>(1)
                                                                           << 40)
                return fail(where, "its 'id' is too large");
            o.id = id->is_number_unsigned() ? static_cast<long long>(id->get<std::uint64_t>())
                                            : id->get<long long>();
            where = "layer '" + printable(layer) + "', object " + std::to_string(o.id);
        }
        if (const auto name = in.find("name"); name != in.end() && !name->is_null()) {
            if (!name->is_string())
                return fail(where, "its 'name' is not words");
            o.name = name->get<std::string>();
            if (o.name.size() > 256)
                return fail(where, "its name is longer than 256 bytes");
            if (!o.name.empty())
                where += " '" + printable(o.name) + "'";
        }
        o.told = where;
        if (in.contains("template"))
            return fail(where, "is made from a template (a .tx file), which the import does not "
                               "read: detach it from its template in Tiled");
        std::string type, cls;
        if (const auto t = in.find("type"); t != in.end() && t->is_string())
            type = t->get<std::string>();
        if (const auto c = in.find("class"); c != in.end() && c->is_string())
            cls = c->get<std::string>();
        if (!type.empty() && !cls.empty() && type != cls)
            return fail(where, "has two classes ('type' and 'class' differ)");
        o.kind = type.empty() ? cls : type;
        auto x = number(in, "x", 0, where), y = number(in, "y", 0, where),
             w = number(in, "width", 0, where), h = number(in, "height", 0, where),
             turn = number(in, "rotation", 0, where);
        for (const auto* n : {&x, &y, &w, &h, &turn})
            if (!*n)
                return std::unexpected(n->error());
        o.x = *x, o.y = *y, o.w = *w, o.h = *h;
        if (*turn != 0)
            return fail(where, "is turned (its rotation is " + number_words(*turn) +
                                   " degrees): the import does not turn shapes; set its rotation "
                                   "to 0, and draw it turned as a polygon");
        const auto flag = [&](const char* key) {
            const auto at = in.find(key);
            return at != in.end() && at->is_boolean() && at->get<bool>();
        };
        // (One shape at a time: an object that says two is refused, not read as either.)
        int shapes = 0;
        for (const char* key : {"gid", "polygon", "polyline", "text"})
            shapes += in.contains(key) ? 1 : 0;
        shapes += flag("point") ? 1 : 0;
        shapes += flag("ellipse") ? 1 : 0;
        if (shapes > 1)
            return fail(where, "is drawn as two shapes at once (of gid, point, ellipse, text, "
                               "polyline and polygon, it gives more than one)");
        if (o.w < 0 || o.h < 0)
            return fail(where, "has a size below nothing (" + number_words(o.w) + " by " +
                                   number_words(o.h) + ")");
        if (in.contains("gid")) {
            const auto& gid = in.at("gid");
            if (!gid.is_number_unsigned() && !gid.is_number_integer())
                return fail(where, "its 'gid' is not a whole number");
            const auto value = gid.is_number_unsigned() ? gid.get<std::uint64_t>() : 0;
            if (value == 0 || value > 0xFFFFFFFFu)
                return fail(where, "its 'gid' is no tile");
            if (value & 0xF0000000u)
                return fail(where, "is a tile object drawn flipped: the import does not flip; "
                                   "flip the sprite in its own file, or unflip the tile");
            o.is = shape::tile;
        } else if (flag("point")) {
            o.is = shape::point;
        } else if (flag("ellipse")) {
            o.is = shape::ellipse;
        } else if (in.contains("text")) {
            o.is = shape::text;
        } else if (in.contains("polyline")) {
            o.is = shape::polyline;
        } else if (in.contains("polygon")) {
            o.is = shape::polygon;
            const auto& points = in.at("polygon");
            if (!points.is_array() || points.size() < 3 ||
                points.size() > static_cast<std::size_t>(rm::ceilings::points))
                return fail(where, "its polygon must have 3 to " +
                                       std::to_string(rm::ceilings::points) +
                                       " corners (a technical ceiling of rooms)");
            for (std::size_t i = 0; i < points.size(); ++i) {
                const auto& p = points[i];
                const std::string corner = where + ", corner " + std::to_string(i);
                if (!p.is_object())
                    return fail(corner, "is not {\"x\": ..., \"y\": ...}");
                const auto px = number(p, "x", 0, corner), py = number(p, "y", 0, corner);
                if (!px)
                    return std::unexpected(px.error());
                if (!py)
                    return std::unexpected(py.error());
                const double ax = o.x + *px, ay = o.y + *py;
                if (std::fabs(ax) > tiled_ceilings::place || std::fabs(ay) > tiled_ceilings::place)
                    return fail(corner, "lies further than " + std::to_string(rm::ceilings::place) +
                                            " units either way (a technical ceiling of rooms)");
                o.corners.emplace_back(*px, *py);
            }
        }
        auto props = properties(in, where);
        if (!props)
            return std::unexpected(props.error());
        o.properties = std::move(*props);
        return o;
    }

    core::result<void> read_map(const json& map) {
        if (const auto inf = map.find("infinite");
            inf != map.end() && inf->is_boolean() && inf->get<bool>())
            return fail("(map)", "is an infinite map (its layers in chunks), which has no size: "
                                 "untick Infinite in the map's properties, so that it is the "
                                 "room's size");
        const auto orientation = map.find("orientation");
        if (orientation == map.end() || !orientation->is_string() ||
            orientation->get<std::string>() != "orthogonal")
            return fail("(map)", "is not orthogonal (its orientation must be \"orthogonal\": a "
                                 "room is a flat picture)");
        long long size[4] = {};
        const char* keys[4] = {"width", "height", "tilewidth", "tileheight"};
        for (int i = 0; i < 4; ++i) {
            const auto at = map.find(keys[i]);
            if (at == map.end() || !(at->is_number_integer() || at->is_number_unsigned()) ||
                (at->is_number_unsigned()
                     ? at->get<std::uint64_t>() > 65536
                     : (at->get<long long>() < 1 || at->get<long long>() > 65536)))
                return fail("(map)", "'" + std::string(keys[i]) +
                                         "' must be a whole number from 1 to 65536");
            size[i] = at->is_number_unsigned() ? static_cast<long long>(at->get<std::uint64_t>())
                                               : at->get<long long>();
        }
        grid_.across = static_cast<int>(size[0]), grid_.down = static_cast<int>(size[1]);
        grid_.tile_width = static_cast<int>(size[2]), grid_.tile_height = static_cast<int>(size[3]);
        if (const auto order = map.find("renderorder"); order != map.end() && order->is_string())
            grid_.order = order->get<std::string>();
        if (const auto sets = map.find("tilesets"); sets != map.end())
            tilesets_ = *sets;
        across_ = size[0] * size[2];
        down_ = size[1] * size[3];
        if (across_ < 16 || across_ > 4096 || down_ < 16 || down_ > 4096)
            return fail("(map)", "is " + std::to_string(across_) + " by " + std::to_string(down_) +
                                     " pixels: a room's space is 16 to 4096 units each way "
                                     "(a pixel of the map is a unit of the room)");
        auto props = properties(map, "(map)");
        if (!props)
            return std::unexpected(props.error());
        map_properties_ = std::move(*props);
        if (auto ok = allowed(map_properties_, "(map)", "(map)"); !ok)
            return ok;
        if (const auto* p = find(map_properties_, "paletted"))
            asks_paletted_ = p->value.get<bool>();
        grid_.full_colour = !asks_paletted_ && !context_.paletted;

        const auto layers = map.find("layers");
        if (layers == map.end() || !layers->is_array())
            return fail("(map)", "has no 'layers'");
        if (layers->size() > tiled_ceilings::layers)
            return fail("(map)", "has more than " + std::to_string(tiled_ceilings::layers) +
                                     " layers (a technical ceiling of the import)");
        std::set<std::string> names;
        std::size_t objects = 0;
        for (std::size_t i = 0; i < layers->size(); ++i) {
            const auto& layer = (*layers)[i];
            std::string where = "layer [" + std::to_string(i) + "]";
            if (!layer.is_object() || !layer.contains("type") || !layer.at("type").is_string())
                return fail(where, "is not a layer of Tiled's (it has no 'type')");
            std::string name;
            if (const auto n = layer.find("name"); n != layer.end() && n->is_string())
                name = n->get<std::string>();
            if (name.size() > 256 || !rm::utf8_text(name))
                return fail(where, "its name is not words of at most 256 bytes");
            where = "layer '" + printable(name) + "'";
            const auto type = layer.at("type").get<std::string>();
            if (type == "group")
                return fail(where, "is a group of layers, which the import does not open: put "
                                   "its layers at the top of the map");
            for (const char* key : {"offsetx", "offsety", "x", "y"}) {
                const auto off = number(layer, key, 0, where);
                if (!off)
                    return std::unexpected(off.error());
                if (*off != 0)
                    return fail(where, "is moved (its '" + std::string(key) +
                                           "' is not 0), which the import does not do: set "
                                           "its offset to 0 and move what is on it");
            }
            if (const auto p = layer.find("properties");
                p != layer.end() && !p->is_null() && !(p->is_array() && p->empty()))
                return fail(where, "has properties, which the import does not read: put them on "
                                   "its objects, or on the map");
            if (type == "tilelayer") {
                if (auto ok = tile_layer(layer, where); !ok)
                    return ok;
                continue;
            }
            if (type == "imagelayer") {
                if (!image_.empty())
                    return fail(where, "is a second image layer: a room has one backdrop");
                for (const char* key : {"repeatx", "repeaty"})
                    if (const auto r = layer.find(key);
                        r != layer.end() && r->is_boolean() && r->get<bool>())
                        return fail(where, "repeats its picture, which a backdrop does not");
                const auto image = layer.find("image");
                if (image == layer.end() || !image->is_string() ||
                    image->get<std::string>().empty() || image->get<std::string>().size() > 4096 ||
                    !rm::utf8_text(image->get<std::string>()))
                    return fail(where, "has no picture");
                image_ = image->get<std::string>();
                image_layer_ = where;
                image_shown_ = shown_in_tiled(layer);
                image_faded_ = faded(layer, grid_.full_colour);
                image_look_ = faded(layer, false);
                drawn_.push_back({where, {}, path_of_utf8(image_), opacity_of(layer)});
                continue;
            }
            if (type != "objectgroup")
                return fail(where, "is a layer of the kind '" + printable(type) +
                                       "', which the import does not know");
            if (std::ranges::find(known_layers, std::string_view(name)) == std::end(known_layers)) {
                std::string list;
                for (const auto known : known_layers)
                    list += (list.empty() ? "" : ", ") + std::string(known);
                return fail(where, "is no layer the import knows (an object layer is named one "
                                   "of: " +
                                       list + ")");
            }
            if (!names.insert(name).second)
                return fail(where, "is a second layer of that name: put their objects in one");
            const auto list = layer.find("objects");
            if (list == layer.end() || !list->is_array())
                return fail(where, "has no 'objects'");
            objects += list->size();
            if (objects > tiled_ceilings::objects)
                return fail(where, "brings the map to more than " +
                                       std::to_string(tiled_ceilings::objects) +
                                       " objects (a technical ceiling of the import)");
            auto& into = layers_[name];
            for (std::size_t k = 0; k < list->size(); ++k) {
                auto o = object((*list)[k], name, k);
                if (!o)
                    return std::unexpected(o.error());
                if (o->id != 0 && !ids_.emplace(o->id, o->told).second)
                    return fail(o->told, "has the number of another object (" + ids_.at(o->id) +
                                             "): give each object its own (Tiled does)");
                if (auto ok = allowed(o->properties, name, o->told); !ok)
                    return ok;
                into.push_back(std::move(*o));
            }
        }
        // (The points of `marks`, which other objects' places name by reference.)
        if (const auto marks = layers_.find("marks"); marks != layers_.end())
            for (const auto& o : marks->second) {
                if (!o.kind.empty())
                    return fail(o.told, "has the class '" + printable(o.kind) +
                                            "', which a mark has not (leave it empty)");
                if (o.is != shape::point)
                    return fail(o.told, "is " + std::string(shape_words(o.is)) +
                                            ": the layer marks holds points only (places other "
                                            "objects' walk_to and at name)");
                marks_.emplace(o.id, std::pair{whole(o.x), whole(o.y)});
            }
        return {};
    }

    /// Whether Tiled shows the layer (its eye is open).
    static bool shown_in_tiled(const json& layer) {
        const auto at = layer.find("visible");
        return at == layer.end() || !at->is_boolean() || at->get<bool>();
    }

    /// Tiled's Opacity of the layer, in 255ths.
    static int opacity_of(const json& layer) {
        const auto at = layer.find("opacity");
        return at == layer.end() || !at->is_number()
                   ? 255
                   : static_cast<int>(std::lround(std::clamp(at->get<double>(), 0.0, 1.0) * 255));
    }

    /// What of the layer's look the backdrop drawn cannot have, in words; empty where nothing is.
    /// (With `partly_clear`, as in full colour, a layer may be so.)
    static std::string faded(const json& layer, bool partly_clear) {
        if (const auto at = layer.find("opacity"); at != layer.end()) {
            const bool number = at->is_number();
            if (!number || (!partly_clear && at->get<double>() != 1))
                return "is drawn partly clear in Tiled (its Opacity is not 1)";
        }
        if (const auto at = layer.find("tintcolor");
            at != layer.end() && *at != "" && *at != "#ffffff")
            return "is drawn tinted in Tiled (it has a Tint Color)";
        if (const auto at = layer.find("mode"); at != layer.end() && *at != "normal")
            return "is blended with the layers below it in Tiled (its Blend Mode is not Normal)";
        return {};
    }

    core::result<void> refuse_faded(const std::string& where, const std::string& how) const {
        if (grid_.full_colour)
            return fail(where, how + ", which the import does not draw: set the layer's Blend "
                                     "Mode to Normal and its Tint Color to none (its Opacity may "
                                     "be any number, for example 50)");
        return fail(where, how +
                               ", which a palette picture, as a backdrop is, cannot be: set the "
                               "layer's Opacity to 100, its Blend Mode to Normal and its Tint "
                               "Color to none. (A backdrop in full colour can have a layer of "
                               "any Opacity: for one, " +
                               std::string(not_paletted) + ")");
    }

    /// Reads a tile layer. One with no tile on it, as a new map has, is left alone.
    core::result<void> tile_layer(const json& layer, const std::string& where) {
        if (layer.contains("chunks"))
            return fail(where, "is in chunks (an infinite map's), which the import does not read");
        const auto data = layer.find("data");
        if (data != layer.end() && data->is_string())
            return fail(where, "has its tiles packed as base64, which the import does not read: in "
                               "Tiled, choose Map > Map Properties, set Tile Layer Format to CSV, "
                               "and save or export the map again");
        if (data == layer.end() || !data->is_array())
            return fail(where, "has no list of tiles ('data')");
        if (data->size() > tile_ceilings::cells)
            return fail(where, "has more than " + std::to_string(tile_ceilings::cells) +
                                   " cells (a technical ceiling of the import): make the map of "
                                   "larger tiles");
        if (std::ranges::all_of(*data, [](const json& t) {
                // (A cell of no tile is 0, whatever marks of a flip Tiled left on it.)
                return t == 0 || (t.is_number_unsigned() && t.get<std::uint64_t>() <= 0xFFFFFFFFu &&
                                  (t.get<std::uint64_t>() & 0x0FFFFFFFu) == 0);
            }))
            return {};
        if (!shown_in_tiled(layer)) {
            notes_.push_back("note: " + where +
                             " is hidden in Tiled, so its tiles are not drawn into the backdrop");
            return {};
        }
        if (const auto how = faded(layer, grid_.full_colour); !how.empty())
            return refuse_faded(where, how);
        const auto cells =
            static_cast<std::size_t>(grid_.across) * static_cast<std::size_t>(grid_.down);
        if (data->size() != cells || layer.value("width", json(grid_.across)) != grid_.across ||
            layer.value("height", json(grid_.down)) != grid_.down)
            return fail(where, "has " + std::to_string(data->size()) +
                                   " cells and is not of the map's size, which is " +
                                   std::to_string(grid_.across) + " by " +
                                   std::to_string(grid_.down) +
                                   " cells: open the map in Tiled and save it again");
        drawn_layer out{where, {}, {}, opacity_of(layer)};
        out.cells.reserve(cells);
        for (const auto& t : *data) {
            if (!t.is_number_unsigned() || t.get<std::uint64_t>() > 0xFFFFFFFFu)
                return fail(where, "its cell " + std::to_string(out.cells.size()) +
                                       " is not the number of a tile (a whole number from 0, "
                                       "which is no tile, to 4294967295)");
            out.cells.push_back(static_cast<std::uint32_t>(t.get<std::uint64_t>()));
        }
        drawn_.push_back(std::move(out));
        has_tiles_ = true;
        return {};
    }

    /// Whether each of `props` is one the layer `layer` knows, of the kind it is.
    core::result<void> allowed(const std::vector<std::pair<std::string, property>>& props,
                               const std::string& layer, const std::string& where) const {
        const auto& known = allowed_properties().at(layer);
        for (const auto& [name, p] : props) {
            if (std::ranges::find(known, name) == known.end()) {
                std::string list;
                for (const auto& k : known)
                    list += (list.empty() ? "" : ", ") + k;
                return fail(where, "has the property '" + printable(name) + "', which " +
                                       (layer == "(map)" ? std::string("a map")
                                                         : "an object of the layer " + layer) +
                                       " has not (" + (list.empty() ? "it has none" : list) + ")");
            }
            const auto kind = kind_of_property(name);
            const auto is_whole = [](const json& v) { return whole_of(v).has_value(); };
            bool fits = false;
            if (kind == "string")
                fits = (p.type == "string" || p.type == "file") && p.value.is_string();
            else if (kind == "int")
                fits = (p.type == "int" || p.type == "float") && is_whole(p.value);
            else if (kind == "bool")
                fits = p.type == "bool" && p.value.is_boolean();
            else if (kind == "place")
                fits = (p.type == "string" && p.value.is_string()) ||
                       (p.type == "object" && is_whole(p.value));
            if (!fits)
                return fail(where, "its property '" + name + "' must be of the type " +
                                       (kind == "string" ? "string"
                                        : kind == "int"  ? "int (a whole number)"
                                        : kind == "bool" ? "bool"
                                                         : "string (\"x, y\") or object (a point "
                                                           "of the layer marks)") +
                                       ", and it is of the type " + printable(p.type));
            if (p.value.is_string() && (p.value.get<std::string>().size() >
                                            static_cast<std::size_t>(rm::ceilings::text_bytes) ||
                                        !rm::utf8_text(p.value.get<std::string>())))
                return fail(where, "its property '" + name + "' is not words of at most " +
                                       rm::text_ceiling() + " (UTF-8)");
        }
        return {};
    }

    static const property* find(const std::vector<std::pair<std::string, property>>& props,
                                std::string_view name) {
        for (const auto& [key, p] : props)
            if (key == name)
                return &p;
        return nullptr;
    }

    /// Two whole numbers from "x, y" (or "y, percent"), or none.
    static std::optional<std::pair<int, int>> two_numbers(const std::string& text) {
        std::size_t i = 0;
        const auto spaces = [&] {
            while (i < text.size() && text[i] == ' ')
                ++i;
        };
        const auto one = [&](int& out) {
            spaces();
            const bool minus = i < text.size() && text[i] == '-';
            if (minus)
                ++i;
            const std::size_t from = i;
            long long v = 0;
            while (i < text.size() && text[i] >= '0' && text[i] <= '9' && i - from < 7)
                v = v * 10 + (text[i++] - '0');
            if (i == from || (i < text.size() && text[i] >= '0' && text[i] <= '9'))
                return false;
            out = static_cast<int>(minus ? -v : v);
            spaces();
            return true;
        };
        int a = 0, b = 0;
        if (!one(a) || i >= text.size() || text[i] != ',')
            return std::nullopt;
        ++i;
        if (!one(b) || i != text.size())
            return std::nullopt;
        return std::pair{a, b};
    }

    /// The place a property `at` or `walk_to` gives: "x, y", or a point of `marks`.
    core::result<std::optional<std::pair<int, int>>> place(const tiled_object& o,
                                                           std::string_view key) const {
        const auto* p = find(o.properties, key);
        if (!p)
            return std::nullopt;
        if (p->type == "object") {
            const auto id = *whole_of(p->value);
            if (id == 0)
                return std::nullopt; // (Tiled's reference to nothing)
            const auto at = marks_.find(id);
            if (at == marks_.end())
                return fail(o.told, "its property '" + std::string(key) + "' names object " +
                                        std::to_string(id) +
                                        ", which is no point of the layer marks");
            return std::optional{at->second};
        }
        const auto two = two_numbers(p->value.get<std::string>());
        if (!two)
            return fail(o.told, "its property '" + std::string(key) +
                                    "' must be two whole numbers \"x, y\" (or an object: a point "
                                    "of the layer marks)");
        return std::optional{*two};
    }

    /// The corners of a rectangle or a polygon, whole, in the room's units.
    core::result<std::vector<std::pair<int, int>>> corners(const tiled_object& o) const {
        std::vector<std::pair<int, int>> out;
        if (o.is == shape::rectangle) {
            const int x0 = whole(o.x), y0 = whole(o.y), x1 = whole(o.x + o.w),
                      y1 = whole(o.y + o.h);
            if (x1 <= x0 || y1 <= y0)
                return fail(o.told, "is a rectangle of no size once its corners are whole units "
                                    "(it is " +
                                        number_words(o.w) + " by " + number_words(o.h) + ")");
            out = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
            return out;
        }
        for (const auto& [px, py] : o.corners)
            out.emplace_back(whole(o.x + px), whole(o.y + py));
        return out;
    }

    static ordered points_of(const std::vector<std::pair<int, int>>& corners, int dx = 0,
                             int dy = 0) {
        ordered out = ordered::array();
        for (const auto& [x, y] : corners)
            out.push_back(ordered::array({x - dx, y - dy}));
        return out;
    }

    /// The properties of `o` that are the set file's keys as they are (all but places).
    static void copy_plain(const tiled_object& o, ordered& out) {
        for (const auto& [key, p] : o.properties) {
            const auto kind = kind_of_property(key);
            if (kind == "place")
                continue;
            if (kind == "int")
                out[key] = *whole_of(p.value);
            else if (key == "exit") {
                const auto text = p.value.get<std::string>();
                if (text == "leave") {
                    out[key] = text;
                } else {
                    const auto colon = text.find(':');
                    ordered e = ordered::object();
                    e["room"] = text.substr(0, colon);
                    if (colon != std::string::npos)
                        e["entry"] = text.substr(colon + 1);
                    out[key] = e;
                }
            } else {
                out[key] = p.value;
            }
        }
    }

    core::result<void> require_name(const tiled_object& o) const {
        if (o.name.empty())
            return fail(o.told, "has no name: an object's name in Tiled is its id in the room");
        return {};
    }

    core::result<tiled_room> make() {
        ordered doc = ordered::object();
        doc["format"] = 1;
        doc["space"] = ordered::array({across_, down_});
        // The map's properties.
        if (const auto* s = find(map_properties_, "shape"))
            doc["shape"] = s->value;
        const auto* named_backdrop = find(map_properties_, "backdrop");
        if (has_tiles_) {
            auto name = draw_backdrop(named_backdrop);
            if (!name)
                return std::unexpected(name.error());
            doc["backdrop"] = *name;
        } else if (named_backdrop && !image_.empty())
            return fail("(map)", "has a property 'backdrop' and an image layer (" + image_layer_ +
                                     "): a room has one backdrop");
        if (has_tiles_) {
            // (drawn above)
        } else if (named_backdrop) {
            doc["backdrop"] = named_backdrop->value;
        } else if (!image_.empty()) {
            // (No picture is drawn: the game shows the image layer's as it is.)
            if (!image_look_.empty())
                return fail(image_layer_,
                            image_look_ +
                                ", and with no tiles in the map the game shows its picture as the "
                                "file has it: set the layer's Opacity to 100, its Blend Mode to "
                                "Normal and its Tint Color to none, and make the change in the "
                                "picture itself");
            auto backdrop = judge_backdrop(false);
            if (!backdrop)
                return std::unexpected(backdrop.error());
            doc["backdrop"] = *backdrop;
        }
        for (const char* key : {"colour", "seed"})
            if (const auto* p = find(map_properties_, key))
                doc[key] = *whole_of(p->value);
        if (const auto* p = find(map_properties_, "outline"))
            doc["outline"] = p->value;

        std::set<std::string> ids;
        const auto take_id = [&](const tiled_object& o) -> core::result<void> {
            if (auto ok = require_name(o); !ok)
                return ok;
            if (!ids.insert(o.name).second)
                return fail(o.told, "has the name of another object or actor ('" + o.name +
                                        "'): each is its id in the room, which no two share");
            return {};
        };
        const auto of = [&](const char* layer) -> const std::vector<tiled_object>& {
            static const std::vector<tiled_object> none;
            const auto at = layers_.find(layer);
            return at == layers_.end() ? none : at->second;
        };
        // (What the set file there before has of each object, kept where the map gives it not.)
        // (A set file there before that cannot be read is refused, not passed over: its
        // hand-written states would be lost with it.)
        json before = json::object();
        if (context_.kept_from) {
            const std::string old_file =
                context_.kept_shown.empty() ? "the set file there before" : context_.kept_shown;
            const auto unreadable = [&](const std::string& why) {
                return core::fail(core::errc::invalid,
                                  context_.shown + ": the set file there before, " + old_file +
                                      ", cannot be read (" + why +
                                      "), and what of it is kept (each object's states) would be "
                                      "lost: mend it, or take it away, and import again");
            };
            const auto& text = *context_.kept_from;
            if (text.size() > rm::ceilings::file_bytes)
                return unreadable("it is larger than " +
                                  std::to_string(rm::ceilings::file_bytes >> 20) + " MiB");
            if (depth_of(text, rm::ceilings::nesting) > rm::ceilings::nesting)
                return unreadable("its objects and lists go more than " +
                                  std::to_string(rm::ceilings::nesting) + " deep");
            const auto old = json::parse(text, nullptr, false);
            if (old.is_discarded())
                return unreadable("it is not JSON" + core::json_fault_note(text));
            if (!old.is_object())
                return unreadable("it is not a JSON object");
            if (const auto list = old.find("objects"); list != old.end()) {
                if (!list->is_array())
                    return unreadable("its 'objects' is not a list");
                for (const auto& one : *list)
                    if (one.is_object() && one.contains("id") && one.at("id").is_string())
                        before[one.at("id").get<std::string>()] = one;
            }
        }
        std::vector<std::string> kept;

        ordered objects = ordered::array();
        for (const auto& o : of("objects")) {
            if (auto ok = take_id(o); !ok)
                return std::unexpected(ok.error());
            if (!o.kind.empty())
                return fail(o.told, "has the class '" + printable(o.kind) +
                                        "', which an object of the layer objects has not (leave "
                                        "it empty)");
            ordered one = ordered::object();
            one["id"] = o.name;
            copy_plain(o, one);
            auto at = place(o, "at");
            if (!at)
                return std::unexpected(at.error());
            auto walk_to = place(o, "walk_to");
            if (!walk_to)
                return std::unexpected(walk_to.error());
            if (*walk_to)
                one["walk_to"] = ordered::array({(*walk_to)->first, (*walk_to)->second});
            switch (o.is) {
            case shape::point:
            case shape::tile: {
                if (*at)
                    return fail(o.told, "is " + std::string(shape_words(o.is)) +
                                            " and has the property 'at': its place is where it "
                                            "is drawn; take the property away");
                // (A tile object stands on its bottom edge: Tiled's place of it is its bottom
                // left corner, and its sprite's origin is put at the middle of that edge.)
                const int x = o.is == shape::tile ? whole(o.x + o.w / 2) : whole(o.x);
                one["at"] = ordered::array({x, whole(o.y)});
                break;
            }
            case shape::rectangle:
            case shape::polygon: {
                auto c = corners(o);
                if (!c)
                    return std::unexpected(c.error());
                const int dx = *at ? (*at)->first : 0, dy = *at ? (*at)->second : 0;
                if (*at)
                    one["at"] = ordered::array({dx, dy});
                else if (find(o.properties, "sprite"))
                    return fail(o.told, "has a sprite, and is " + std::string(shape_words(o.is)) +
                                            " with no property 'at': a sprite is put at a place "
                                            "(draw it as a point or a tile object, or give 'at')");
                if (o.is == shape::rectangle)
                    one["area"] = {{"box", ordered::array({(*c)[0].first - dx, (*c)[0].second - dy,
                                                           (*c)[2].first - (*c)[0].first,
                                                           (*c)[2].second - (*c)[0].second})}};
                else
                    one["area"] = {{"poly", points_of(*c, dx, dy)}};
                break;
            }
            default:
                return fail(o.told, "is " + std::string(shape_words(o.is)) +
                                        ", which an object is not drawn as (a rectangle or a "
                                        "polygon for its area, a point or a tile object for its "
                                        "sprite's place)");
            }
            // (Kept: the states of an object of the same id in the set file there before.)
            if (const auto old = before.find(o.name); old != before.end()) {
                const bool tag = one.contains("tag");
                if (!tag && old->contains("states") && !one.contains("states")) {
                    one["states"] = ordered::parse(old->at("states").dump());
                    kept.push_back("objects: " + o.name + ": states");
                }
                if (!tag && old->contains("state") && !one.contains("state")) {
                    one["state"] = ordered::parse(old->at("state").dump());
                    kept.push_back("objects: " + o.name + ": state");
                }
            }
            origins_.push_back({"objects[" + std::to_string(objects.size()) + "]", o.told});
            objects.push_back(in_order(one));
        }
        // (The states of an object the map no longer has go with it: told.)
        for (const auto& [id, old] : before.items())
            if (old.contains("states") &&
                std::ranges::none_of(objects, [&](const ordered& o) { return o["id"] == id; }))
                notes_.push_back("note: the states of '" + printable(id) +
                                 "' in the set file there before are not kept: the map has no "
                                 "object '" +
                                 printable(id) + "'");
        if (!objects.empty())
            doc["objects"] = objects;

        ordered entries = ordered::array();
        for (const auto& o : of("entries")) {
            if (o.is != shape::point)
                return fail(o.told,
                            "is " + std::string(shape_words(o.is)) + ": an entry is a point");
            if (!o.kind.empty())
                return fail(o.told, "has the class '" + printable(o.kind) +
                                        "', which an entry has not (leave it empty)");
            if (auto ok = require_name(o); !ok)
                return std::unexpected(ok.error());
            ordered one = ordered::object();
            one["id"] = o.name;
            one["at"] = ordered::array({whole(o.x), whole(o.y)});
            copy_plain(o, one);
            origins_.push_back({"entries[" + std::to_string(entries.size()) + "]", o.told});
            entries.push_back(in_order(one));
        }
        if (!entries.empty())
            doc["entries"] = entries;

        // Walkable areas: each polygon or rectangle an outline, those of the class hole holes,
        // each in the outline that holds it.
        struct area {
            std::vector<std::pair<int, int>> outline;
            std::vector<std::vector<std::pair<int, int>>> holes;
            std::string told;
        };
        std::vector<area> areas;
        std::vector<const tiled_object*> holes;
        for (const auto& o : of("walkable")) {
            if (o.is != shape::polygon && o.is != shape::rectangle)
                return fail(o.told, "is " + std::string(shape_words(o.is)) +
                                        ": a walkable area or a hole is a polygon or a rectangle");
            if (o.kind == "hole") {
                holes.push_back(&o);
                continue;
            }
            if (!o.kind.empty())
                return fail(o.told, "has the class '" + printable(o.kind) +
                                        "': in the layer walkable, an object is an area (no "
                                        "class) or a hole (the class hole)");
            auto c = corners(o);
            if (!c)
                return std::unexpected(c.error());
            areas.push_back({std::move(*c), {}, o.told});
        }
        // (The corners all told are held to the room's ceiling before holes are fitted to areas,
        // which looks at each hole's corners against each area's edges.)
        {
            std::size_t total = 0;
            for (const auto& a : areas)
                total += a.outline.size();
            for (const auto* h : holes)
                total += h->is == shape::rectangle ? 4 : h->corners.size();
            if (total > static_cast<std::size_t>(rm::walk_ceilings::corners))
                return fail("layer 'walkable'", "has " + std::to_string(total) +
                                                    " corners, its holes' counted: more than " +
                                                    std::to_string(rm::walk_ceilings::corners) +
                                                    " (a technical ceiling of rooms)");
        }
        std::vector<std::vector<std::string>> hole_told(areas.size());
        for (const auto* h : holes) {
            auto c = corners(*h);
            if (!c)
                return std::unexpected(c.error());
            std::vector<std::size_t> in;
            for (std::size_t a = 0; a < areas.size(); ++a)
                if (std::ranges::all_of(*c, [&](const auto& p) {
                        return rm::polygon_holds(areas[a].outline, 2LL * p.first, 2LL * p.second);
                    }))
                    in.push_back(a);
            if (in.empty())
                return fail(h->told, "is a hole in no walkable area: draw it inside the outline "
                                     "of the area it is cut out of");
            if (in.size() > 1)
                return fail(h->told, "is a hole inside two walkable areas (" + areas[in[0]].told +
                                         " and " + areas[in[1]].told + "): areas do not overlap");
            hole_told[in[0]].push_back(h->told);
            areas[in[0]].holes.push_back(std::move(*c));
        }
        if (!areas.empty()) {
            ordered walkable = ordered::array();
            for (std::size_t a = 0; a < areas.size(); ++a) {
                ordered one = ordered::object();
                one["outline"] = points_of(areas[a].outline);
                if (!areas[a].holes.empty()) {
                    ordered hs = ordered::array();
                    for (std::size_t k = 0; k < areas[a].holes.size(); ++k) {
                        hs.push_back(points_of(areas[a].holes[k]));
                        origins_.push_back(
                            {"walkable[" + std::to_string(a) + "].holes[" + std::to_string(k) + "]",
                             hole_told[a][k]});
                    }
                    one["holes"] = hs;
                }
                origins_.push_back({"walkable[" + std::to_string(a) + "]", areas[a].told});
                walkable.push_back(one);
            }
            doc["walkable"] = walkable;
        }

        ordered behinds = ordered::array();
        for (const auto& o : of("walk_behinds")) {
            if (o.is != shape::polygon && o.is != shape::rectangle)
                return fail(o.told, "is " + std::string(shape_words(o.is)) +
                                        ": a walk-behind is a polygon or a rectangle");
            if (!o.kind.empty())
                return fail(o.told, "has the class '" + printable(o.kind) +
                                        "', which a walk-behind has not (leave it empty)");
            const auto* baseline = find(o.properties, "baseline");
            if (!baseline)
                return fail(o.told, "has no property 'baseline' (int): the down of the room an "
                                    "actor's feet are drawn behind it above");
            auto c = corners(o);
            if (!c)
                return std::unexpected(c.error());
            ordered one = ordered::object();
            one["poly"] = points_of(*c);
            one["baseline"] = *whole_of(baseline->value);
            origins_.push_back({"walk_behinds[" + std::to_string(behinds.size()) + "]", o.told});
            behinds.push_back(one);
        }
        if (!behinds.empty())
            doc["walk_behinds"] = behinds;

        // The scale line: the map's properties scale_far and scale_near, "y, percent" each.
        const auto* far = find(map_properties_, "scale_far");
        const auto* near = find(map_properties_, "scale_near");
        if ((far == nullptr) != (near == nullptr))
            return fail("(map)", "has one of the properties scale_far and scale_near: give both "
                                 "(\"y, percent\" each) or neither");
        if (far) {
            const auto f = two_numbers(far->value.get<std::string>());
            const auto n = two_numbers(near->value.get<std::string>());
            if (!f || !n)
                return fail("(map)", "the properties scale_far and scale_near must each be two "
                                     "whole numbers, \"y, percent\"");
            doc["scale"] = {{"far", ordered::array({f->first, f->second})},
                            {"near", ordered::array({n->first, n->second})}};
        }

        ordered actors = ordered::array();
        for (const auto& o : of("actors")) {
            if (auto ok = take_id(o); !ok)
                return std::unexpected(ok.error());
            if (o.is != shape::point && o.is != shape::tile)
                return fail(o.told, "is " + std::string(shape_words(o.is)) +
                                        ": an actor is a point (where its feet are) or a tile "
                                        "object (standing on the middle of its bottom edge)");
            if (!o.kind.empty())
                return fail(o.told, "has the class '" + printable(o.kind) +
                                        "', which an actor has not (leave it empty)");
            ordered one = ordered::object();
            one["id"] = o.name;
            const int x = o.is == shape::tile ? whole(o.x + o.w / 2) : whole(o.x);
            one["at"] = ordered::array({x, whole(o.y)});
            copy_plain(o, one);
            origins_.push_back({"actors[" + std::to_string(actors.size()) + "]", o.told});
            actors.push_back(in_order(one));
        }
        if (!actors.empty())
            doc["actors"] = actors;

        // The format: the lowest that has what the room has.
        int format = 1;
        for (const char* key : {"walkable", "walk_behinds", "scale", "actors"})
            if (doc.contains(key))
                format = 2;
        for (const auto& o : objects)
            for (const char* key : {"baseline", "walk_to", "facing"})
                if (o.contains(key))
                    format = std::max(format, 2);
        if (doc.contains("entries") ||
            std::ranges::any_of(objects, [](const ordered& o) { return o.contains("exit"); }))
            format = 3;
        doc["format"] = format;

        tiled_room out;
        out.name = utf8_of_path(context_.file.stem());
        out.text = set_text(doc);
        out.notes = std::move(notes_);
        out.kept = std::move(kept);
        out.backdrop_from = backdrop_from_;
        out.drawn = std::move(drawn_picture_);
        out.drawn_name = drawn_name_;
        out.drawn_from = std::move(drawn_from_);
        out.asks_paletted = asks_paletted_;
        out.backdrop_in_full_colour = backdrop_in_full_colour_;
        const std::string set_name = "rooms/" + out.name + ".json";
        const auto check = rm::read_set(out.text, set_name);
        if (!check) {
            std::string why = check.error().message;
            // (Told with where in the map the part came from.)
            const origin* best = nullptr;
            for (const auto& o : origins_) {
                const auto at = why.find(o.place);
                if (at == std::string::npos)
                    continue;
                const auto after = at + o.place.size();
                if (after < why.size() && why[after] >= '0' && why[after] <= '9')
                    continue;
                if (!best || o.place.size() > best->place.size())
                    best = &o;
            }
            if (best)
                why += " (in the map: " + best->told + ")";
            if (!out.kept.empty())
                why += " (with what was kept from the set file there before)";
            return core::fail(core::errc::invalid,
                              context_.shown + ": the room it makes is refused: " + why);
        }
        return out;
    }

    /// Whether `name` is one the game takes for a picture.
    static bool picture_name(const std::string& name) {
        return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                   c == '.' || c == '-' || c == '_';
        });
    }

    /// Draws the map's tile layers, and its image layer in its place among them, into the room's
    /// backdrop, and gives its name: the map's own, or the one its property `backdrop` gives.
    core::result<std::string> draw_backdrop(const property* named) {
        const std::string name =
            named ? named->value.get<std::string>() : utf8_of_path(context_.file.stem());
        if (!picture_name(name))
            return fail("(map)",
                        "its property 'backdrop', '" + printable(name) +
                            "', is the name of the picture its tiles are drawn into, and "
                            "is not one the game takes: give letters, digits, '.', '-' and "
                            "'_', at most 64, as harbour_shop");
        if (!image_.empty() && !image_shown_) {
            notes_.push_back("note: " + image_layer_ +
                             " is hidden in Tiled, so its picture is not drawn into the backdrop");
            std::erase_if(drawn_, [](const drawn_layer& l) { return !l.picture.empty(); });
        } else if (!image_.empty()) {
            if (!image_faded_.empty())
                return std::unexpected(refuse_faded(image_layer_, image_faded_).error());
            const auto under = judge_backdrop(true);
            if (!under)
                return std::unexpected(under.error());
            if (*under == name)
                return fail(image_layer_,
                            "its picture is pictures/" + name +
                                ".png, which the map's tiles are drawn into: give the map the "
                                "property backdrop with another name for the picture drawn, as " +
                                name + "_drawn");
            for (auto& l : drawn_)
                if (!l.picture.empty())
                    l.picture = (context_.file.parent_path() / l.picture).lexically_normal();
        }
        backdrop_from_.clear();
        drawn_name_ = name;
        if (!context_.draw_tiles)
            return name;
        grid_.folder = context_.file.parent_path();
        grid_.pack = context_.pack;
        grid_.palette = context_.palette;
        auto made = draw_tiles(tilesets_, drawn_, grid_);
        if (!made)
            return core::fail(core::errc::invalid, context_.shown + ": " + made.error().message);
        drawn_picture_ = std::move(made->picture);
        drawn_from_ = std::move(made->files);
        notes_.insert(notes_.end(), made->notes.begin(), made->notes.end());
        return name;
    }

    /// The backdrop's name, from the image layer's picture: a PNG of a folder `pictures` (the
    /// pack's, where the map is in a pack), a palette picture on the game's palette, or one in full
    /// colour where that is asked for. `drawn`: it is drawn into the backdrop with the map's tiles,
    /// so that in full colour a picture of any kind will do.
    core::result<std::string> judge_backdrop(bool drawn) {
        const fs::path image = path_of_utf8(image_);
        const fs::path found =
            (image.is_absolute() ? image : context_.file.parent_path() / image).lexically_normal();
        const std::string told = image_layer_ + ": its picture " + image_;
        if (found.extension() != ".png")
            return fail(told, "is not a PNG file (a backdrop is a picture of pictures/, a .png)");
        if (found.parent_path().filename() != "pictures")
            return fail(told, "is not in a folder pictures (a backdrop is a picture of the "
                              "pack's pictures/)");
        if (context_.pack) {
            const auto pictures = (fs::absolute(*context_.pack) / "pictures").lexically_normal();
            if (fs::absolute(found).lexically_normal().parent_path() != pictures)
                return fail(told, "is not in the pack's folder pictures/");
        }
        const std::string name = utf8_of_path(found.stem());
        if (!picture_name(name))
            return fail(told, "has a name the game does not take (letters, digits, '.', '-' and "
                              "'_', at most 64)");
        backdrop_from_ = "pictures/" + name + ".png";
        if (!context_.judge_backdrop)
            return name;
        const auto bytes = read_bounded(found, most_picture_bytes, "pictures/" + name + ".png");
        if (!bytes)
            return fail(told, "cannot be read");
        const auto picture = formats::decode_png(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()));
        if (!picture)
            return fail(told, "is not a picture the game reads (" + picture.error().message + ")");
        const auto kind = kind_of(*picture);
        const bool colour = kind == picture_kind::full_colour || kind == picture_kind::rgba;
        backdrop_in_full_colour_ = colour;
        if (colour && !grid_.full_colour)
            return fail(told, "is " + kind_words(kind) +
                                  ", and this map is imported with a palette picture as its "
                                  "backdrop: bring it to the game's palette with starspeed-pack "
                                  "picture, or, to have it in full colour, " +
                                  std::string(not_paletted));
        if (kind == picture_kind::grey && !(drawn && grid_.full_colour))
            return fail(told, "is " + kind_words(kind) +
                                  ": a backdrop is a palette picture on the game's palette "
                                  "(bring it there with starspeed-pack picture)" +
                                  (grid_.full_colour ? ", or a picture in full colour (save it as "
                                                       "RGB, for example)"
                                                     : ""));
        if (kind == picture_kind::palette && context_.palette && !(drawn && grid_.full_colour)) {
            if (const auto runs = differing_entries(*picture->pal, *context_.palette);
                !runs.empty())
                return fail(told,
                            "is a palette picture whose palette differs from the game's (" +
                                context_.palette_from + ") in entries " + runs_text(runs) +
                                " (bring it there with starspeed-pack picture --palette" +
                                (grid_.full_colour ? ", or save it in full colour, as RGB)" : ")"));
        }
        if (picture->width != across_ || picture->height != down_)
            notes_.push_back("note: the backdrop " + backdrop_from_ + " is " +
                             std::to_string(picture->width) + " by " +
                             std::to_string(picture->height) + ", and the room's space " +
                             std::to_string(across_) + " by " + std::to_string(down_) +
                             " (the map's size in pixels): it is drawn from the top left corner");
        return name;
    }

    const tiled_context& context_;
    long long across_ = 0, down_ = 0;
    std::vector<std::pair<std::string, property>> map_properties_;
    std::map<std::string, std::vector<tiled_object>, std::less<>> layers_;
    std::map<long long, std::string> ids_;
    std::map<long long, std::pair<int, int>> marks_;
    /// How a map is imported in full colour after all, for the messages.
    static constexpr std::string_view not_paletted =
        "leave out --paletted, and take the property paletted off the map";
    bool asks_paletted_ = false, backdrop_in_full_colour_ = false;
    std::string image_, image_layer_, backdrop_from_;
    bool image_shown_ = true, has_tiles_ = false;
    std::string image_faded_; ///< what of the image layer's look cannot be drawn with the tiles
    std::string image_look_;  ///< what of it is not the picture's own
    json tilesets_;           ///< the map's, as it lists them
    tile_grid grid_;          ///< its cells
    std::vector<drawn_layer> drawn_; ///< the layers drawn, where any has tiles
    std::optional<content::image> drawn_picture_;
    std::string drawn_name_;
    std::vector<fs::path> drawn_from_;
    std::vector<std::string> notes_;
    std::vector<origin> origins_;
};

/// The pack a Tiled file in its `rooms/` folder belongs to (the folder above, with a `game.toml`
/// or a `menus.json`), or none.
std::optional<fs::path> pack_of(const fs::path& file) {
    const auto folder = fs::absolute(file).lexically_normal().parent_path();
    if (folder.filename() != "rooms")
        return std::nullopt;
    const auto pack = folder.parent_path();
    std::error_code error;
    if (fs::is_regular_file(pack / "game.toml", error) ||
        fs::is_regular_file(pack / "menus.json", error))
        return pack;
    return std::nullopt;
}

/// `path` as a path in `pack` where it lies in it, else as it is given.
std::string shown(const fs::path& path, const std::optional<fs::path>& pack) {
    if (pack) {
        const auto in = fs::absolute(path).lexically_normal().lexically_relative(*pack);
        if (!in.empty() && !utf8_of_path(in).starts_with(".."))
            return utf8_of_path(in);
    }
    return utf8_of_path(path);
}

/// What a picture the import draws says of itself (a PNG `tEXt` chunk of the keyword `Source`),
/// with the SHA-256 of its pixels: so that the import draws again over its own picture alone.
/// The mark names the map too, so that two maps do not draw over each other's.
std::string drawn_mark(const std::string& map, const std::string& pixels) {
    return std::string("Source") + '\0' + "starspeed-pack room import " + map + ", pixels " +
           pixels;
}

std::string pixels_sha256(const content::image& image) {
    std::vector<std::uint8_t> all(image.pixels);
    for (const int v : {image.width, image.height})
        for (int shift = 0; shift < 32; shift += 8)
            all.push_back(static_cast<std::uint8_t>(v >> shift));
    if (image.pal)
        for (const auto& c : image.pal->colors)
            all.insert(all.end(), {c.r, c.g, c.b});
    return core::sha256_hex(all);
}

/// The PNG of a picture in full colour: red, green and blue to a pixel, and alpha where any of it
/// is clear. It is compressed, as such a picture is large.
core::result<std::vector<std::uint8_t>> full_colour_png(const content::image& image) {
    bool opaque = true;
    for (std::size_t i = 3; i < image.pixels.size() && opaque; i += 4)
        opaque = image.pixels[i] == 255;
    lodepng::State state;
    state.encoder.auto_convert = 0; // (few colours would make it a palette or a grey picture)
    state.info_png.color.colortype = opaque ? LCT_RGB : LCT_RGBA;
    state.info_png.color.bitdepth = 8;
    std::vector<std::uint8_t> out;
    if (const unsigned error =
            lodepng::encode(out, image.pixels, static_cast<unsigned>(image.width),
                            static_cast<unsigned>(image.height), state))
        return core::fail(core::errc::invalid, std::string("the picture cannot be written (") +
                                                   lodepng_error_text(error) + ")");
    return out;
}

/// The PNG of a backdrop drawn from tiles, with its mark.
core::result<std::string> drawn_png(const content::image& image, const std::string& map) {
    const auto made = image.format == content::pixel_format::rgba8 ? full_colour_png(image)
                                                                   : formats::encode_png(image);
    if (!made)
        return std::unexpected(made.error());
    const std::string text = drawn_mark(map, pixels_sha256(image));
    const auto big = [](std::uint32_t v) {
        std::string out;
        for (int shift = 24; shift >= 0; shift -= 8)
            out += static_cast<char>((v >> shift) & 0xFF);
        return out;
    };
    const std::string body = "tEXt" + text;
    const std::string chunk =
        big(static_cast<std::uint32_t>(text.size())) + body +
        big(lodepng_crc32(reinterpret_cast<const unsigned char*>(body.data()), body.size()));
    std::string out(made->begin(), made->end());
    constexpr std::size_t ending = 12; // (the IEND chunk, which stays last)
    out.insert(out.size() - ending, chunk);
    return out;
}

/// Whose the picture is whose file is `bytes`.
struct picture_owner {
    bool free = false; ///< as the import drew it from `map`, or a drawing of the very same pixels
    std::string map;   ///< the other map the import drew it from, if so
};

picture_owner owner_of_picture(const std::string& bytes, const content::image& now,
                               const std::string& map) {
    const auto there = formats::decode_png(std::span<const std::uint8_t>(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
    if (!there)
        return {};
    const auto sum = pixels_sha256(*there);
    if (bytes.find(drawn_mark(map, sum)) != std::string::npos)
        return {true, {}};
    // (Another map's: its name stands between the two halves of the mark.)
    const auto whole = drawn_mark("|", sum);
    const auto half = whole.find('|');
    if (const auto end = bytes.find(whole.substr(half + 1)); end != std::string::npos) {
        const auto start = bytes.rfind(whole.substr(0, half), end);
        if (start != std::string::npos && end - start - half <= 24)
            return {false, bytes.substr(start + half, end - start - half)};
    }
    return {sum == pixels_sha256(now), {}};
}

} // namespace

core::result<tiled_room> room_from_tiled(std::string_view text, const tiled_context& context) {
    try {
        tiled_reader reader(context);
        return reader.run(text);
    } catch (const json::exception& e) {
        // (Not met by any map seen; a value of a kind not looked for is told, not a crash.)
        return core::fail(core::errc::invalid, context.shown +
                                                   ": cannot be read as a map of Tiled's (" +
                                                   e.what() + ")");
    } catch (const std::system_error& e) {
        // (A file's name or place the system cannot give.)
        return core::fail(core::errc::invalid,
                          context.shown + ": a file it names cannot be reached (" + e.what() + ")");
    } catch (const std::bad_alloc&) {
        return core::fail(core::errc::invalid, context.shown + ": ran out of memory reading it");
    }
}

namespace {

core::result<std::string> import_map(const fs::path& tiled, const room_import_options& options) {
    if (tiled.extension() == ".tmx")
        return core::fail(core::errc::invalid,
                          utf8_of_path(tiled) +
                              ": is a map in Tiled's XML form, which the import does not read: "
                              "export it as JSON (File > Export As, a .tmj file)");
    if (tiled.extension() != ".tmj" && tiled.extension() != ".json")
        return core::fail(core::errc::invalid,
                          utf8_of_path(tiled) +
                              ": is not a Tiled map exported as JSON (a .tmj or .json file)");
    tiled_context context;
    context.file = tiled;
    context.pack = pack_of(tiled);
    context.shown = shown(tiled, context.pack);
    const std::string name = utf8_of_path(tiled.stem());
    if (!rm::room_name(name))
        return core::fail(core::errc::invalid,
                          context.shown + ": its name is the room's set file's, and '" + name +
                              "' is no room's name (1 to 24 lower case letters, digits and '_', "
                              "starting with a letter)");
    const fs::path folder = options.out.empty() ? tiled.parent_path() : options.out;
    const fs::path set_path = folder / (name + ".json");
    // (The same file by any name, a link to it included.)
    if (std::error_code error;
        fs::exists(set_path, error) && fs::equivalent(set_path, tiled, error))
        return core::fail(core::errc::invalid,
                          context.shown + ": the set file would be written over the map (" +
                              utf8_of_path(set_path) +
                              " is the map): name the map .tmj, or give --out");

    context.paletted = options.paletted;
    // The palette the backdrop is held to: the one asked for, else the pack's, else none.
    if (!options.palette.empty()) {
        const auto pal = read_palette(options.palette);
        if (!pal)
            return std::unexpected(pal.error());
        context.palette = *pal;
        context.palette_from = "that of " + utf8_of_path(options.palette);
    } else if (context.pack) {
        vfs::vfs files;
        if (auto source = vfs::directory_source::open(*context.pack))
            files.mount("pack", std::move(*source));
        if (auto pal = games::supply::game_palette_in(files)) {
            context.palette = pal->colours;
            context.palette_from = pal->from;
        }
    }
    // (The set file there before, whose states are kept: one there that cannot be read refuses
    // the import, as the states would be lost.)
    context.kept_shown = shown(set_path, context.pack);
    if (std::error_code error; fs::exists(set_path, error)) {
        auto old = read_bounded(set_path, rm::ceilings::file_bytes, context.kept_shown);
        if (!old)
            return core::fail(core::errc::invalid,
                              context.shown + ": the set file there before cannot be read (" +
                                  old.error().message +
                                  "), and what of it is kept (each object's states) would be "
                                  "lost: mend it, or take it away, and import again");
        context.kept_from = std::move(*old);
    }
    // (A set file a person has taken over from the map is left as it is, and what the map imports
    // to is written beside it. The states kept are those of the version they started from.)
    const std::string mine = context.kept_from.value_or(std::string());
    const auto held = json::parse(mine, nullptr, false);
    const bool taken = held.is_object() && held.contains("improved_from");
    std::optional<std::string> base;
    fs::path into = set_path;
    if (taken) {
        into += ".new";
        if (auto kept = read_bounded(fs::path(set_path) += ".base", rm::ceilings::file_bytes,
                                     context.kept_shown + ".base")) {
            base = std::move(*kept);
            context.kept_from = *base;
        }
    }

    const auto text = read_bounded(tiled, 16u << 20, context.shown);
    if (!text)
        return std::unexpected(text.error());
    auto room = room_from_tiled(*text, context);
    if (!room)
        return core::fail(room.error().code, room.error().message + "; nothing is written");

    // (The picture the map's tiles are drawn into: in the folder pictures beside the map's folder
    // rooms, or in --out beside the set file. One that a person drew is never written over.)
    fs::path picture_path;
    std::string picture;
    bool was_paletted = false; // (the picture there before, where this one is in full colour)
    if (room->drawn) {
        if (options.out.empty()) {
            const auto rooms = fs::absolute(tiled).lexically_normal().parent_path();
            if (rooms.filename() != "rooms")
                return core::fail(
                    core::errc::invalid,
                    context.shown + ": has tiles, which are drawn into a picture of the folder "
                                    "pictures beside the map's folder rooms, and the map is not in "
                                    "a folder rooms: put it in the game's rooms/, or name a folder "
                                    "for both files with --out, as --out made; nothing is written");
            picture_path = (tiled.has_parent_path() ? tiled.parent_path() : fs::path(".")) / ".." /
                           "pictures" / (room->drawn_name + ".png");
            picture_path = picture_path.lexically_normal();
        } else {
            picture_path = folder / (room->drawn_name + ".png");
        }
        const std::string told = shown(picture_path, context.pack);
        for (const auto& from : room->drawn_from)
            if (std::error_code error; fs::equivalent(from, picture_path, error))
                return core::fail(core::errc::invalid,
                                  context.shown + ": its tiles would be drawn into " + told +
                                      ", which is a picture the map itself is drawn from: give the "
                                      "map the property backdrop with another name, as " +
                                      room->drawn_name + "_drawn; nothing is written");
        if (std::error_code error; !taken && fs::exists(picture_path, error)) {
            const auto there = read_bounded(picture_path, most_picture_bytes, told);
            const auto owner =
                there ? owner_of_picture(*there, *room->drawn, name) : picture_owner();
            if (!owner.map.empty())
                return core::fail(core::errc::invalid,
                                  context.shown + ": its tiles would be drawn into " + told +
                                      ", which the import drew from another map, " +
                                      printable(owner.map) +
                                      ".tmj: give one of the two maps the property backdrop with "
                                      "another name, as " +
                                      name + "_drawn; nothing is written");
            if (!owner.free)
                return core::fail(core::errc::invalid,
                                  context.shown + ": its tiles would be drawn into " + told +
                                      ", and the picture there is not one the import drew, or was "
                                      "changed since: move it away, or give the map the property "
                                      "backdrop with another name, as " +
                                      room->drawn_name + "_drawn; nothing is written");
            if (there && room->drawn->format == content::pixel_format::rgba8) {
                const auto before = formats::decode_png(std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(there->data()), there->size()));
                was_paletted = before && before->format == content::pixel_format::indexed8;
            }
        }
        if (taken)
            picture_path += ".new";
        auto made = drawn_png(*room->drawn, name);
        if (!made)
            return std::unexpected(made.error());
        picture = std::move(*made);
        // (The import reads the picture there before it draws over it, and check does too.)
        if (picture.size() > options.most_drawn_bytes) {
            constexpr std::uintmax_t mib = 1u << 20;
            // (Rounded up, so that what is too large is never told as the most accepted.)
            return core::fail(core::errc::invalid,
                              context.shown + ": the picture its tiles are drawn into would be " +
                                  std::to_string((picture.size() + mib - 1) / mib) +
                                  " MiB, and at most " +
                                  std::to_string(options.most_drawn_bytes / mib) +
                                  " MiB are accepted (a technical ceiling of the import): make the "
                                  "room smaller, for example 1920 by 1080 pixels; nothing is "
                                  "written");
        }
    }

    // (Written whole or not at all: each into a file of its own beside its place, then put in its
    // place; the files there before stay as they were where that fails.)
    {
        written_together files;
        if (room->drawn)
            if (auto ok = files.add(picture_path, picture); !ok)
                return std::unexpected(ok.error());
        if (auto ok = files.add(into, room->text); !ok)
            return std::unexpected(ok.error());
        if (auto ok = files.put(); !ok)
            return std::unexpected(ok.error());
    }
    const std::string written = shown(into, context.pack);
    const auto set = rm::read_set(room->text, written);
    const auto count = [](std::size_t n, const std::string& one, const std::string& more) {
        return std::to_string(n) + " " + (n == 1 ? one : more);
    };
    std::size_t holes = 0;
    if (set && set->walks)
        for (const auto& a : set->walks->areas())
            holes += a.holes.size();
    std::string out = "wrote " + written + " (format " + std::to_string(set ? set->format : 0) +
                      "): " + count(set ? set->objects.size() : 0, "object", "objects") + ", " +
                      count(set ? set->actors.size() : 0, "actor", "actors") + ", " +
                      count(set ? set->entries.size() : 0, "entry", "entries") + ", " +
                      count(set && set->walks ? set->walks->areas().size() : 0, "walkable area",
                            "walkable areas") +
                      " (" + count(holes, "hole", "holes") + "), " +
                      count(set ? set->walk_behinds.size() : 0, "walk-behind", "walk-behinds") +
                      ", from " + context.shown;
    const bool full_colour = !context.paletted && !room->asks_paletted;
    if (!room->backdrop_from.empty())
        out += " (backdrop " + room->backdrop_from +
               (room->backdrop_in_full_colour ? std::string(", in full colour")
                : context.palette             ? ", on the game's palette, " + context.palette_from
                                              : std::string(", a palette picture")) +
               ")";
    const std::string drawn_as = room->drawn ? shown(picture_path, context.pack) : std::string();
    if (room->drawn)
        out += "\nwrote " + drawn_as + ": " + std::to_string(room->drawn->width) + " by " +
               std::to_string(room->drawn->height) +
               " pixels, the backdrop, drawn from the map's " + "tiles" +
               (full_colour       ? std::string(" in full colour")
                : context.palette ? " on the game's palette, " + context.palette_from
                                  : std::string());
    out += "\n";
    if (was_paletted)
        out +=
            "note: " + drawn_as +
            " was a palette picture before, and is now in full colour. To have a palette picture "
            "again, give the map the property paletted, a bool set to true, or run "
            "starspeed-pack room import with --paletted\n";
    if (taken) {
        const std::string name_of = shown(set_path, context.pack);
        out += name_of +
               " was left as it is, because it is marked as an improved version of what " +
               "was imported from " + held.value("improved_from", std::string("the map")) +
               ". What the map imports to now was written to " + written +
               ": copy what you want from it into " + name_of + ".\n";
        if (const auto told = games::room::generated_moved_on(name_of, mine, base, room->text))
            out += "warning: " + *told + "\n";
    }
    for (const auto& note : room->notes)
        out += note + "\n";
    if (!room->kept.empty()) {
        out += "kept from the set file there before:";
        for (const auto& k : room->kept)
            out += " " + k + (&k == &room->kept.back() ? "" : ";");
        out += "\n";
    }
    // (What is written beside an improved room is not a file of the pack.)
    if (options.ledger && !taken) {
        const std::vector<std::uint8_t> bytes(room->text.begin(), room->text.end());
        const std::string command =
            "starspeed-pack room import " + context.shown +
            (options.out.empty() ? std::string() : " --out " + utf8_of_path(options.out)) +
            (options.palette.empty() ? std::string()
                                     : " --palette " + utf8_of_path(options.palette)) +
            (options.paletted ? " --paletted" : "");
        const auto entry = [&](const std::string& path, const std::string& inputs,
                               const std::vector<std::uint8_t>& of) {
            return "\n[[file]]\npath = " + toml_string(path) +
                   "\ngenerator = \"starspeed-pack room import\"\ncommand = " +
                   toml_string(command) + "\ninputs = [" + inputs + "]\nsha256 = \"" +
                   core::sha256_hex(of) + "\"\nlicence = " + toml_string(options.licence) + "\n";
        };
        out += entry(written, toml_string(context.shown), bytes);
        if (room->drawn) {
            std::string inputs = toml_string(context.shown);
            for (const auto& from : room->drawn_from)
                inputs += ", " + toml_string(shown(from, context.pack));
            out +=
                entry(drawn_as, inputs, std::vector<std::uint8_t>(picture.begin(), picture.end()));
        }
    }
    return out;
}

} // namespace

core::result<std::string> import_room(const fs::path& tiled, const room_import_options& options) {
    try {
        return import_map(tiled, options);
    } catch (const std::system_error& e) {
        return core::fail(core::errc::io, utf8_of_path(tiled) +
                                              ": cannot be imported, as a file or folder of it "
                                              "cannot be reached (" +
                                              e.what() + ")");
    }
}

} // namespace starspeed::tools::pack
