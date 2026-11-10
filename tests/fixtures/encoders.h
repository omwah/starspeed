#pragma once

// Test-only encoders for the original compression formats. The engine only
// needs decoders; these let tests build synthetic files (containing no game
// data) and round-trip them through the real decoders.

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace starspeed::fixtures {

using bytes = std::vector<std::uint8_t>;

/// RLE with the 0x90 escape (see formats/original/lzw.h). Runs of 4 or more
/// become `byte 90 n`; a literal 0x90 becomes `90 00`.
inline bytes rle_encode(const bytes& in) {
    bytes out;
    for (std::size_t i = 0; i < in.size();) {
        const std::uint8_t b = in[i];
        std::size_t run = 1;
        while (i + run < in.size() && in[i + run] == b && run < 255)
            ++run;
        if (b == 0x90) {
            for (std::size_t k = 0; k < run; ++k)
                out.insert(out.end(), {0x90, 0x00});
        } else if (run >= 4) {
            out.insert(out.end(), {b, 0x90, static_cast<std::uint8_t>(run)});
        } else {
            out.insert(out.end(), run, b);
        }
        i += run;
    }
    return out;
}

/// Packs variable-width codes least significant bit first.
class bit_writer {
public:
    void put(std::uint32_t value, int width) {
        acc_ |= static_cast<std::uint64_t>(value) << n_;
        n_ += width;
        while (n_ >= 8) {
            out_.push_back(static_cast<std::uint8_t>(acc_));
            acc_ >>= 8;
            n_ -= 8;
        }
    }
    bytes finish() {
        if (n_ > 0)
            out_.push_back(static_cast<std::uint8_t>(acc_));
        n_ = 0;
        acc_ = 0;
        return std::move(out_);
    }

private:
    bytes out_;
    std::uint64_t acc_ = 0;
    int n_ = 0;
};

/// LZW as the decoder expects: literals 0..255, entries from 257, a block
/// of `(1 << max_bits) - 256` codes then a reset, code width 9 growing to
/// `max_bits` with the count of codes sent.
inline bytes lzw_encode(const bytes& in, int max_bits) {
    const std::size_t dict_size = std::size_t{1} << max_bits;
    const std::size_t codes_per_block = dict_size - 256;
    bit_writer w;
    int width = 9;
    std::uint32_t count = 0, threshold = 256;
    auto send = [&](std::uint32_t code) {
        w.put(code, width);
        if (++count == threshold) {
            count = 0;
            threshold <<= 1;
            if (++width > max_bits) {
                width = 9;
                threshold = 256;
            }
        }
    };

    std::size_t i = 0;
    while (i < in.size()) {
        std::map<std::pair<std::uint32_t, std::uint8_t>, std::uint32_t> dict;
        std::uint32_t next = 257;
        for (std::size_t emitted = 0; emitted < codes_per_block && i < in.size(); ++emitted) {
            std::uint32_t code = in[i];
            std::size_t len = 1;
            while (i + len < in.size()) {
                auto it = dict.find({code, in[i + len]});
                if (it == dict.end())
                    break;
                code = it->second;
                ++len;
            }
            send(code);
            if (i + len < in.size() && next < dict_size)
                dict[{code, in[i + len]}] = next++;
            i += len;
        }
    }
    return w.finish();
}

/// Full image stream: RLE then LZW.
inline bytes image_stream_encode(const bytes& pixels, int max_bits) {
    return lzw_encode(rle_encode(pixels), max_bits);
}

/// An LZEXE-style stream (see formats/original/packed.h), ending with the end
/// marker. Uses literals, short matches and long matches so tests cover each.
inline bytes lzexe_encode(const bytes& in) {
    bytes out;
    std::size_t word_at = 0;
    int used = 0;
    auto reserve_word = [&] {
        word_at = out.size();
        out.push_back(0);
        out.push_back(0);
        used = 0;
    };
    auto bit = [&](int b) {
        if (b)
            out[word_at + used / 8] =
                static_cast<std::uint8_t>(out[word_at + used / 8] | 1 << (used % 8));
        if (++used == 16)
            reserve_word(); // the decoder fetches the next word right after bit 16
    };
    reserve_word();

    for (std::size_t i = 0; i < in.size();) {
        std::size_t best_len = 0, best_dist = 0;
        for (std::size_t d = 1; d <= i && d <= 0x2000; ++d) {
            std::size_t l = 0;
            while (i + l < in.size() && l < 256 && in[i + l] == in[i + l - d])
                ++l;
            if (l > best_len)
                best_len = l, best_dist = d;
        }
        if (best_len >= 2 && best_dist <= 256 && best_len <= 5) { // short match
            bit(0), bit(0);
            bit(((best_len - 2) >> 1) & 1), bit((best_len - 2) & 1);
            out.push_back(static_cast<std::uint8_t>(256 - best_dist));
            i += best_len;
        } else if (best_len >= 3) { // long match
            const std::size_t len = best_len;
            const std::uint32_t field = static_cast<std::uint32_t>(0x2000 - best_dist);
            bit(0), bit(1);
            out.push_back(static_cast<std::uint8_t>(field & 0xFF));
            const bool short_len = len <= 9;
            out.push_back(static_cast<std::uint8_t>((field >> 8) << 3 | (short_len ? len - 2 : 0)));
            if (!short_len)
                out.push_back(static_cast<std::uint8_t>(len - 1));
            i += len;
        } else {
            bit(1);
            out.push_back(in[i++]);
        }
    }
    bit(0), bit(1); // end marker: a long match with a zero count byte
    out.insert(out.end(), {0x00, 0x00, 0x00});
    return out;
}

} // namespace starspeed::fixtures
