#include "dos16/formats/packed.h"

#include "core/words.h"

namespace starspeed::formats {

using core::byte_vector;
using core::byte_view;
using core::errc;
using core::fail;

core::result<byte_vector> lzexe_decompress(byte_view data, std::size_t max_output) {
    std::size_t pos = 0;
    bool overrun = false;
    auto byte = [&]() -> std::uint8_t {
        if (pos >= data.size()) {
            overrun = true;
            return 0;
        }
        return data[pos++];
    };
    auto word = [&]() -> std::uint16_t {
        const std::uint16_t lo = byte();
        return static_cast<std::uint16_t>(lo | byte() << 8);
    };
    std::uint16_t bits = word();
    int left = 16;
    auto bit = [&]() -> int {
        const int b = bits & 1;
        if (--left == 0) {
            bits = word();
            left = 16;
        } else {
            bits >>= 1;
        }
        return b;
    };

    byte_vector out;
    while (!overrun) {
        if (bit()) {
            out.push_back(byte());
        } else {
            int length, distance;
            if (!bit()) {
                const int hi = bit();
                const int lo = bit();
                length = (hi << 1 | lo) + 2;
                distance = 0x100 - byte();
            } else {
                const int lo = byte(), hi = byte();
                distance = 0x2000 - (lo | (hi & 0xF8) << 5);
                length = (hi & 7) + 2;
                if (length == 2) {
                    const int n = byte();
                    if (n == 0)
                        return out; // end of stream
                    if (n == 1)
                        continue; // segment marker
                    length = n + 1;
                }
            }
            if (static_cast<std::size_t>(distance) > out.size()) {
                return fail(errc::bad_format, core::tr("packed.packed_match_reaches_before_start"));
            }
            for (int i = 0; i < length; ++i)
                out.push_back(out[out.size() - distance]);
        }
        if (out.size() > max_output)
            return fail(errc::bad_format, core::tr("packed.packed_output_too_large"));
    }
    return fail(errc::bad_format, core::tr("packed.packed_stream_ends_without_end"));
}

core::result<byte_vector> unpack_data_file(byte_view file) {
    core::byte_reader r(file);
    const std::size_t unpacked = r.u16();
    const std::size_t packed = r.u16();
    const std::size_t offset = r.u16();
    if (!r.ok())
        return fail(errc::bad_format, core::tr("packed.packed_file_shorter_than_header"));
    const byte_view payload = r.bytes(packed);
    if (!r.ok())
        return fail(errc::bad_format, core::tr("packed.packed_payload_truncated"));
    if (offset == 0)
        return byte_vector(payload.begin(), payload.end());
    auto out = lzexe_decompress(payload);
    if (!out)
        return out;
    if (out->size() != unpacked) {
        return fail(errc::bad_format,
                    core::tr("packed.packed_unpacked_size_does_not",
                             {std::to_string(out->size()), std::to_string(unpacked)}));
    }
    return out;
}

} // namespace starspeed::formats
