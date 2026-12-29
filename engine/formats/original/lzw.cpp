#include "formats/original/lzw.h"

#include "core/words.h"

#include <cstdint>

namespace starspeed::formats {

using core::byte_vector;
using core::byte_view;
using core::errc;
using core::fail;

namespace {

/// Splits the packed bits into codes (see the header for the width rule).
std::vector<std::uint16_t> read_codes(byte_view data, int max_bits) {
    std::vector<std::uint16_t> codes;
    codes.reserve(data.size());
    std::uint32_t bits = 0;
    int nbits = 0;
    int width = 9;
    std::uint32_t count = 0, threshold = 256;
    std::size_t pos = 0;
    for (;;) {
        while (nbits < width) {
            if (pos >= data.size())
                return codes; // trailing partial code is padding
            bits |= static_cast<std::uint32_t>(data[pos++]) << nbits;
            nbits += 8;
        }
        codes.push_back(static_cast<std::uint16_t>(bits & ((1u << width) - 1)));
        bits >>= width;
        nbits -= width;
        if (++count == threshold) {
            count = 0;
            threshold <<= 1;
            ++width;
            if (width > max_bits) {
                width = 9;
                threshold = 256;
            }
        }
    }
}

} // namespace

core::result<byte_vector> decode_lzw(byte_view data, int max_bits) {
    if (max_bits < 9 || max_bits > 16)
        return fail(errc::bad_format, core::tr("lzw.lzw_bad_code_width"));
    const auto codes = read_codes(data, max_bits);
    const std::size_t dict_size = std::size_t{1} << max_bits;

    // Each dictionary string is (previous string, last byte); we also keep its
    // first byte and length so a string can be written out back to front.
    constexpr std::uint16_t none = 0xFFFF;
    std::vector<std::uint16_t> prefix(dict_size, none), length(dict_size, 1);
    std::vector<std::uint8_t> suffix(dict_size), first(dict_size);
    for (int i = 0; i < 256; ++i)
        suffix[i] = first[i] = static_cast<std::uint8_t>(i);

    byte_vector out;
    out.reserve(data.size() * 4);
    auto emit = [&](std::uint16_t code) {
        const std::size_t at = out.size();
        out.resize(at + length[code]);
        std::size_t p = out.size();
        for (; code != none; code = prefix[code])
            out[--p] = suffix[code];
    };

    std::size_t i = 0;
    while (i < codes.size()) {
        // A fresh dictionary: the first code is a literal.
        std::size_t next = 257;
        std::uint16_t w = codes[i] & 0xFF;
        emit(w);
        while (next < dict_size && i + 1 < codes.size()) {
            const std::uint16_t k = codes[++i];
            std::uint8_t head;
            if (k < next && k != 256)
                head = first[k];
            else if (k == next)
                head = first[w]; // the string being defined right now
            else
                return fail(errc::bad_format, core::tr("lzw.lzw_invalid_code_stream"));
            prefix[next] = w;
            suffix[next] = head;
            first[next] = first[w];
            length[next] = static_cast<std::uint16_t>(length[w] + 1);
            ++next;
            emit(k);
            w = k;
        }
        ++i;
    }
    return out;
}

byte_vector expand_rle(byte_view data) {
    if (data.empty())
        return {};
    byte_vector out(1, data[0]); // the first byte is always literal
    out.reserve(data.size() * 2);
    for (std::size_t p = 1; p < data.size(); ++p) {
        if (data[p] != 0x90) {
            out.push_back(data[p]);
        } else if (p + 1 < data.size()) {
            const std::uint8_t n = data[++p];
            if (n == 0)
                out.push_back(0x90);
            else
                out.insert(out.end(), n - 1, out.back());
        }
    }
    return out;
}

core::result<byte_vector> decode_lzw_rle(byte_view data, int max_bits) {
    auto lz = decode_lzw(data, max_bits);
    if (!lz)
        return lz;
    return expand_rle(*lz);
}

} // namespace starspeed::formats
