#include "formats/original/model.h"

#include <algorithm>
#include <string>

namespace starspeed::formats {

using core::errc;
using core::fail;

namespace {

/// A bounds-checked little-endian reader over the catalog that tracks a position.
class cursor {
public:
    explicit cursor(core::byte_view data, std::size_t at = 0) : data_(data), at_(at) {}
    std::size_t position() const { return at_; }
    void seek(std::size_t at) { at_ = at; }
    bool ok() const { return !failed_; }
    std::uint8_t u8() {
        if (at_ >= data_.size()) {
            failed_ = true;
            return 0;
        }
        return data_[at_++];
    }
    std::uint16_t u16() {
        const auto lo = u8();
        return static_cast<std::uint16_t>(lo | u8() << 8);
    }
    std::int16_t i16() { return static_cast<std::int16_t>(u16()); }
    std::int32_t i32() {
        const std::uint32_t lo = u16();
        return static_cast<std::int32_t>(lo | std::uint32_t{u16()} << 16);
    }
    std::uint16_t peek16() const {
        if (at_ + 1 >= data_.size())
            return 0;
        return static_cast<std::uint16_t>(data_[at_] | data_[at_ + 1] << 8);
    }

private:
    core::byte_view data_;
    std::size_t at_;
    bool failed_ = false;
};

core::result<std::vector<model_command>> parse_list(core::byte_view data, std::size_t offset) {
    cursor c(data, offset);
    std::vector<model_command> out;
    for (int guard = 0; guard < 100000; ++guard) {
        const std::uint8_t op = c.u8();
        if (!c.ok())
            return fail(errc::bad_format, "model: a drawing list runs off the end of the file");
        model_command cmd;
        if (op == 0xFF) {
            cmd.what = model_command::kind::end;
            out.push_back(cmd);
            return out;
        }
        if (op & 0x80) {
            cmd.what = model_command::kind::condition;
            cmd.condition.slot = op & 0x7F;
            cmd.condition.want = static_cast<std::int8_t>(c.u8());
        } else if (op & 0x20) {
            cmd.what = model_command::kind::points;
            cmd.color = c.u8();
            for (int i = 0; i < (op & 0x1F); ++i)
                cmd.items.push_back(c.u8());
        } else if (op & 0x40) {
            cmd.what = model_command::kind::lines;
            cmd.color = c.u8();
            for (int i = 0; i < (op & 0x1F); ++i)
                cmd.items.push_back(c.u8());
        } else {
            cmd.what = model_command::kind::polygon;
            for (int i = 0; i < op; ++i)
                cmd.items.push_back(c.u8());
            cmd.color = c.u8();
        }
        out.push_back(std::move(cmd));
    }
    return fail(errc::bad_format, "model: a drawing list does not end");
}

core::result<model> parse_model(core::byte_view data, std::size_t offset) {
    cursor c(data, offset);
    model m;
    m.data.assign(data.begin(), data.end());
    m.radius = c.u16();
    m.part_count = c.u16();
    if (m.part_count == 0 || m.part_count > 16)
        return fail(errc::bad_format, "model: implausible part count");
    for (int i = 1; i < m.part_count; ++i) {
        model::part_link p;
        p.angle_slot = c.u8();
        p.axis = c.u8();
        m.parts.push_back(p);
    }
    for (auto& p : m.parts)
        for (auto& v : p.pivot)
            v = c.i16();
    m.vertex_count = c.i16();
    m.face_count = c.i16();
    const int faces = std::abs(m.face_count);
    for (int f = 0; f < faces; ++f) {
        model_face face;
        for (;;) {
            const std::uint16_t w = c.peek16();
            if ((w >> 8) == 0x80) {
                c.u16();
                model_face_prefix p;
                p.what = model_face_prefix::kind::part;
                p.part = w & 0xFF;
                face.prefix.push_back(p);
                continue;
            }
            if (w == 0x8100) {
                c.u16();
                model_face_prefix p;
                p.what = model_face_prefix::kind::condition;
                p.condition.slot = c.u8() & 0x1F;
                p.condition.want = static_cast<std::int8_t>(c.u8());
                face.prefix.push_back(p);
                continue;
            }
            break;
        }
        face.nx = c.i16();
        face.ny = c.i16();
        face.nz = c.i16();
        face.distance = c.i32();
        m.faces.push_back(std::move(face));
        if (!c.ok())
            return fail(errc::bad_format, "model: face records run off the end of the file");
    }
    for (auto& face : m.faces) {
        const int n = c.u8();
        for (int i = 0; i < n; ++i)
            face.vertices.push_back(c.u8());
    }
    if (m.face_count < 0) {
        // The root node, then two child bytes for each of the faces.
        const std::size_t length = static_cast<std::size_t>(faces) * 2 + 1;
        for (std::size_t i = 0; i < length; ++i)
            m.bsp.push_back(c.u8());
    }
    if (m.vertex_count < 0) {
        for (int i = 0; i < -m.vertex_count; ++i)
            m.vertex_refs.push_back(c.u8());
    } else {
        std::uint8_t part = 0;
        for (int i = 0; i < m.vertex_count; ++i) {
            while (c.peek16() >= 0x8000 && c.peek16() < 0x8010)
                part = static_cast<std::uint8_t>(c.u16() & 0xFF);
            model_vertex v;
            v.x = c.i16();
            v.y = c.i16();
            v.z = c.i16();
            v.part = part;
            m.vertices.push_back(v);
        }
    }
    const int edges = c.u16();
    for (int i = 0; i < edges; ++i) {
        const std::uint16_t w = c.u16();
        m.edges.push_back({static_cast<std::uint8_t>(w & 0xFF), static_cast<std::uint8_t>(w >> 8)});
    }
    if (!c.ok())
        return fail(errc::bad_format, "model: the model runs off the end of the file");
    if (m.face_count != 0) {
        std::vector<std::uint16_t> lists;
        for (int f = 0; f < faces; ++f)
            lists.push_back(c.u16());
        if (!c.ok())
            return fail(errc::bad_format, "model: the face table runs off the end of the file");
        for (int f = 0; f < faces; ++f) {
            m.faces[static_cast<std::size_t>(f)].list = lists[static_cast<std::size_t>(f)];
            auto list = parse_list(data, lists[static_cast<std::size_t>(f)]);
            if (!list)
                return std::unexpected(list.error());
            m.lists.push_back(std::move(*list));
        }
    } else {
        auto list = parse_list(data, c.position());
        if (!list)
            return std::unexpected(list.error());
        m.lists.push_back(std::move(*list));
    }
    return m;
}

} // namespace

core::result<model_catalog> parse_model_catalog(core::byte_view unpacked) {
    cursor head(unpacked);
    const std::uint16_t count = head.u16();
    if (!head.ok() || count == 0 || count > 256)
        return fail(errc::bad_format, "model catalog: implausible object count");
    model_catalog catalog;
    for (int i = 0; i < count; ++i) {
        const std::uint16_t table = head.u16();
        if (!head.ok())
            return fail(errc::bad_format,
                        "model catalog: the object table runs off the end of the file");
        cursor t(unpacked, table);
        model_object object;
        for (int guard = 0; guard < 16; ++guard) {
            model_lod lod;
            lod.limit = t.u16();
            lod.offset = t.u16();
            if (!t.ok())
                return fail(errc::bad_format,
                            "model catalog: a detail table runs off the end of the file");
            auto body = parse_model(unpacked, lod.offset);
            if (!body)
                return fail(body.error().code, "model catalog: object " + std::to_string(i) + ": " +
                                                   body.error().message);
            lod.body = std::move(*body);
            const bool last = lod.limit >= 0x8000;
            object.detail.push_back(std::move(lod));
            if (last)
                break;
        }
        catalog.objects.push_back(std::move(object));
    }
    return catalog;
}

const model_lod& model_lod_for(const model_object& object, std::uint16_t distance) {
    for (const auto& lod : object.detail) {
        if (!(distance > lod.limit))
            return lod;
    }
    return object.detail.back();
}

const model_lod& plain_model_lod_for(const model_object& object, std::uint16_t distance) {
    if (object.detail.size() >= 2 && object.detail[1].limit == plain_lod_limit &&
        object.detail[0].limit != plain_lod_limit)
        return object.detail[1];
    return model_lod_for(object, distance);
}

} // namespace starspeed::formats
