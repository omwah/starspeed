#include "wide/formats/png_rows.h"

#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <lodepng.h>
#include <string_view>
#include <utility>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define STARSPEED_PNG_SSE2 1
#endif

namespace starspeed::formats {

namespace {

/// A code of deflate's, as it is looked up by the bits that come next.
struct code {
    std::uint16_t value = 0; ///< a byte, a length's or distance's least, or a further table's place
    std::uint8_t bits = 0;   ///< how many bits it takes
    std::uint8_t kind = 0;   ///< how many bits more it is followed by (0 to 13), or one of these:
    static constexpr std::uint8_t literal = 32, end = 64, further = 96, none = 255;
};

constexpr int most_bits = 15;

/// The codes by their first `Bits` bits; the longer ones are in further tables after those.
template <int Bits, int Symbols> struct code_table {
    std::array<code, (std::size_t{1} << Bits) + Symbols*(std::size_t{1} << (most_bits - Bits))>
        codes;

    /// Makes the table of the codes whose lengths are given, `of(symbol)` telling what each
    /// stands for. False: the lengths make no whole set of codes (one code alone may).
    template <typename Of> bool make(std::span<const std::uint8_t> lengths, Of&& of) {
        std::array<unsigned, most_bits + 1> count{}, next{};
        for (const auto n : lengths)
            ++count[n];
        const auto used = lengths.size() - count[0];
        count[0] = 0;
        unsigned at = 0;
        for (std::size_t n = 1; n <= most_bits; ++n) {
            at = (at + count[n - 1]) << 1;
            next[n] = at;
            if (at + count[n] > (1u << n))
                return false;
        }
        if (at + count[most_bits] != (1u << most_bits) && used > 1)
            return false;
        constexpr std::size_t first = std::size_t{1} << Bits;
        std::fill_n(codes.begin(), first, code{0, 1, code::none});
        std::size_t end = first;
        for (std::size_t symbol = 0; symbol < lengths.size(); ++symbol) {
            const unsigned n = lengths[symbol];
            if (n == 0)
                continue;
            // (The first bit of a code is the lowest of those read.)
            unsigned turned = 0;
            for (unsigned i = 0, c = next[n]++; i < n; ++i, c >>= 1)
                turned = turned << 1 | (c & 1);
            code made = of(symbol);
            made.bits = static_cast<std::uint8_t>(n);
            if (n <= Bits) {
                for (std::size_t i = turned; i < first; i += std::size_t{1} << n)
                    codes[i] = made;
                continue;
            }
            auto& through = codes[turned & (first - 1)];
            constexpr std::size_t size = std::size_t{1} << (most_bits - Bits);
            if (through.kind != code::further) {
                through = {static_cast<std::uint16_t>(end), 0, code::further};
                std::fill_n(codes.begin() + static_cast<std::ptrdiff_t>(end), size,
                            code{0, 1, code::none});
                end += size;
            }
            for (std::size_t i = turned >> Bits; i < size; i += std::size_t{1} << (n - Bits))
                codes[through.value + i] = made;
        }
        return true;
    }
    code find(std::uint64_t bits) const {
        const auto c = codes[bits & ((1u << Bits) - 1)];
        if (c.kind != code::further) [[likely]]
            return c;
        return codes[c.value + ((bits >> Bits) & ((1u << (most_bits - Bits)) - 1))];
    }
};

code byte_or_length(std::size_t symbol) {
    static constexpr std::array<std::uint16_t, 29> least{
        3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
        31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr std::array<std::uint8_t, 29> more{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                       2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    if (symbol < 256)
        return {static_cast<std::uint16_t>(symbol), 0, code::literal};
    if (symbol == 256)
        return {0, 0, code::end};
    symbol -= 257;
    return symbol < least.size() ? code{least[symbol], 0, more[symbol]} : code{0, 0, code::none};
}

code distance(std::size_t symbol) {
    if (symbol >= 30)
        return {0, 0, code::none};
    const unsigned more = symbol < 4 ? 0 : static_cast<unsigned>(symbol / 2 - 1);
    const unsigned least = symbol < 4 ? static_cast<unsigned>(symbol + 1)
                                      : ((2 + static_cast<unsigned>(symbol & 1)) << more) + 1;
    return {static_cast<std::uint16_t>(least), 0, static_cast<std::uint8_t>(more)};
}

/// Puts back what a row's filter took from it, `pixel` bytes to a pixel; `above` is the row over
/// it (zeros for the first). False: there is no such filter.
template <std::size_t Pixel>
bool unfilter(unsigned kind, std::uint8_t* row, const std::uint8_t* above, std::size_t size) {
    switch (kind) {
    case 0:
        return true;
    case 1:
        for (std::size_t i = Pixel; i < size; ++i)
            row[i] = static_cast<std::uint8_t>(row[i] + row[i - Pixel]);
        return true;
    case 2:
        for (std::size_t i = 0; i < size; ++i)
            row[i] = static_cast<std::uint8_t>(row[i] + above[i]);
        return true;
    case 3:
        for (std::size_t i = 0; i < size; ++i)
            row[i] = static_cast<std::uint8_t>(row[i] +
                                               ((i >= Pixel ? row[i - Pixel] : 0) + above[i]) / 2);
        return true;
    case 4:
        break;
    default:
        return false;
    }
#ifdef STARSPEED_PNG_SSE2
    if constexpr (Pixel == 4) {
        // (The four bytes of a pixel at once.)
        const auto load = [](const std::uint8_t* p) {
            std::int32_t four;
            std::memcpy(&four, p, 4);
            return _mm_unpacklo_epi8(_mm_cvtsi32_si128(four), _mm_setzero_si128());
        };
        const auto size_of = [](__m128i v) {
            return _mm_max_epi16(v, _mm_sub_epi16(_mm_setzero_si128(), v));
        };
        const auto either = [](__m128i which, __m128i a, __m128i b) {
            return _mm_or_si128(_mm_and_si128(which, a), _mm_andnot_si128(which, b));
        };
        __m128i left = _mm_setzero_si128(), corner = left;
        for (std::size_t i = 0; i < size; i += 4) {
            const __m128i up = load(above + i);
            const __m128i to_left = _mm_sub_epi16(up, corner), to_up = _mm_sub_epi16(left, corner);
            const __m128i a = size_of(to_left), b = size_of(to_up),
                          c = size_of(_mm_add_epi16(to_left, to_up));
            const __m128i least = _mm_min_epi16(c, _mm_min_epi16(a, b));
            const __m128i add = either(_mm_cmpeq_epi16(least, a), left,
                                       either(_mm_cmpeq_epi16(least, b), up, corner));
            left = _mm_and_si128(_mm_add_epi16(load(row + i), add), _mm_set1_epi16(255));
            corner = up;
            const std::int32_t four = _mm_cvtsi128_si32(_mm_packus_epi16(left, left));
            std::memcpy(row + i, &four, 4);
        }
        return true;
    }
#endif
    for (std::size_t i = 0; i < size; ++i) {
        const int left = i >= Pixel ? row[i - Pixel] : 0, up = above[i];
        const int corner = i >= Pixel ? above[i - Pixel] : 0;
        const int a = std::abs(up - corner), b = std::abs(left - corner),
                  c = std::abs(left + up - 2 * corner);
        row[i] = static_cast<std::uint8_t>(row[i] + (a <= b && a <= c ? left
                                                     : b <= c         ? up
                                                                      : corner));
    }
    return true;
}

} // namespace

/// Unpacks a zlib stream that lies in pieces (a PNG file's IDAT chunks), as much as is asked for.
class png_rows::inflater {
public:
    explicit inflater(std::vector<std::span<const std::uint8_t>> pieces)
        : pieces_(std::move(pieces)), made_(room + slack) {
        if (!pieces_.empty())
            at_ = pieces_.front().data(), end_ = at_ + pieces_.front().size();
        need(16);
        const auto method = take(8), flags = take(8);
        if ((method & 15) != 8 || (method >> 4) > 7 || (method * 256 + flags) % 31 != 0 ||
            (flags & 32) != 0)
            state_ = state::bad;
    }

    /// Puts the next `size` bytes at `to`. False: the stream is bad, or ends before.
    bool read(std::uint8_t* to, std::size_t size) {
        while (size > 0) {
            if (given_ == filled_ && !fill())
                return false;
            const auto n = std::min(size, filled_ - given_);
            std::memcpy(to, made_.data() + given_, n);
            add_to_sum(to, n);
            to += n, size -= n, given_ += n;
        }
        return true;
    }

    /// Whether the stream ends here, with the checksum of all that was read.
    bool ends_well() {
        while (state_ != state::done)
            if (given_ != filled_ || !fill())
                break;
        if (state_ != state::done || given_ != filled_)
            return false;
        drop(count_ & 7);
        std::uint32_t told = 0;
        for (int i = 0; i < 4; ++i) {
            need(8);
            told = told << 8 | static_cast<std::uint32_t>(take(8));
        }
        return !beyond() && told == (high_ << 16 | low_);
    }

private:
    enum class state : std::uint8_t { block, stored, coded, done, bad };
    static constexpr std::size_t window = 32768, room = 5 * window, slack = 300;

    /// Has at least `n` (56 at the most) bits at hand; past the end of the stream they are zeros.
    void need(int n) {
        if (count_ >= n)
            return;
        if constexpr (std::endian::native == std::endian::little)
            if (end_ - at_ >= 8) [[likely]] {
                std::uint64_t eight;
                std::memcpy(&eight, at_, 8);
                bits_ |= eight << count_;
                const int bytes = (63 - count_) >> 3;
                at_ += bytes, count_ += bytes * 8;
                return;
            }
        while (count_ <= 56) {
            while (at_ == end_ && piece_ + 1 < pieces_.size()) {
                ++piece_;
                at_ = pieces_[piece_].data(), end_ = at_ + pieces_[piece_].size();
            }
            if (at_ == end_)
                zeros_ += 8;
            else
                bits_ |= std::uint64_t{*at_++} << count_;
            count_ += 8;
        }
    }
    /// Whether bits past the end of the stream were taken.
    bool beyond() const { return zeros_ > count_; }
    void drop(int n) { bits_ >>= n, count_ -= n; }
    std::size_t take(int n) {
        const auto out = static_cast<std::size_t>(bits_ & ((std::uint64_t{1} << n) - 1));
        drop(n);
        return out;
    }

    bool fail() {
        state_ = state::bad;
        return false;
    }

    /// Unpacks some more, all that was unpacked before being given. False: there is no more.
    bool fill() {
        if (filled_ > room - 2 * window) {
            // (What a later copy may reach back to is kept.)
            std::memmove(made_.data(), made_.data() + filled_ - window, window);
            given_ = filled_ = window;
        }
        const auto before = filled_;
        while (filled_ == before) {
            if (state_ == state::done || state_ == state::bad)
                return false;
            if (state_ == state::block ? !begin_block()
                                       : !(state_ == state::stored ? copy_stored() : decode()))
                return fail();
            if (beyond())
                return fail();
        }
        return true;
    }

    bool begin_block() {
        if (last_) {
            state_ = state::done;
            return true;
        }
        need(3);
        last_ = take(1) != 0;
        switch (take(2)) {
        case 0: {
            drop(count_ & 7);
            need(32);
            stored_ = take(16);
            state_ = state::stored;
            return (stored_ ^ take(16)) == 0xFFFF;
        }
        case 1: {
            std::array<std::uint8_t, 288> lengths;
            for (std::size_t i = 0; i < lengths.size(); ++i)
                lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            std::array<std::uint8_t, 32> five;
            five.fill(5);
            state_ = state::coded;
            return codes_.make(lengths, byte_or_length) && distances_.make(five, distance);
        }
        case 2:
            state_ = state::coded;
            return read_codes();
        default:
            return false;
        }
    }

    bool read_codes() {
        static constexpr std::array<std::uint8_t, 19> order{16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                                            11, 4,  12, 3, 13, 2, 14, 1, 15};
        need(14);
        const auto codes = take(5) + 257, distances = take(5) + 1, kinds = take(4) + 4;
        if (codes > 286 || distances > 30)
            return false;
        std::array<std::uint8_t, 19> small{};
        for (std::size_t i = 0; i < kinds; ++i) {
            need(3);
            small[order[i]] = static_cast<std::uint8_t>(take(3));
        }
        code_table<7, 19> table;
        if (!table.make(small, [](std::size_t symbol) {
                return code{static_cast<std::uint16_t>(symbol), 0, 0};
            }))
            return false;
        std::array<std::uint8_t, 286 + 30> lengths{};
        for (std::size_t i = 0; i < codes + distances;) {
            need(7 + 7);
            const auto c = table.find(bits_);
            if (c.kind == code::none || beyond())
                return false;
            drop(c.bits);
            if (c.value < 16) {
                lengths[i++] = static_cast<std::uint8_t>(c.value);
                continue;
            }
            if (c.value == 16 && i == 0)
                return false;
            const std::uint8_t again = c.value == 16 ? lengths[i - 1] : std::uint8_t{0};
            const auto times = c.value == 16   ? 3 + take(2)
                               : c.value == 17 ? 3 + take(3)
                                               : 11 + take(7);
            if (times > codes + distances - i)
                return false;
            std::fill_n(lengths.begin() + static_cast<std::ptrdiff_t>(i), times, again);
            i += times;
        }
        const std::span all(lengths);
        return lengths[256] != 0 && codes_.make(all.first(codes), byte_or_length) &&
               distances_.make(all.subspan(codes, distances), distance);
    }

    bool copy_stored() {
        while (stored_ > 0 && filled_ < room) {
            need(8);
            if (beyond())
                return false;
            made_[filled_++] = static_cast<std::uint8_t>(take(8));
            --stored_;
        }
        if (stored_ == 0)
            state_ = state::block;
        return true;
    }

    bool decode() {
        auto* const start = made_.data();
        auto* to = start + filled_;
        const auto* const full = start + room;
        bool good = true;
        while (to < full) {
            need(56);
            auto c = codes_.find(bits_);
            for (int i = 0; i < 2 && c.kind == code::literal; ++i) {
                drop(c.bits);
                *to++ = static_cast<std::uint8_t>(c.value);
                c = codes_.find(bits_);
            }
            // (At least 26 bits are at hand here, and a code with its further ones takes 20.)
            drop(c.bits);
            if (c.kind == code::literal) {
                *to++ = static_cast<std::uint8_t>(c.value);
                continue;
            }
            if (c.kind > 13) {
                good = c.kind == code::end;
                state_ = state::block;
                break;
            }
            const auto length = c.value + take(c.kind);
            need(28);
            const auto d = distances_.find(bits_);
            drop(d.bits);
            if (d.kind > 13) {
                good = false;
                break;
            }
            const auto back = d.value + take(d.kind);
            if (back > static_cast<std::size_t>(to - start) || beyond()) {
                good = false;
                break;
            }
            const auto* from = to - back;
            if (back >= 8) {
                // (Eight at once, some past its end: `slack` is there for them.)
                for (std::size_t i = 0; i < length; i += 8)
                    std::memcpy(to + i, from + i, 8);
            } else {
                for (std::size_t i = 0; i < length; ++i)
                    to[i] = from[i];
            }
            to += length;
        }
        filled_ = static_cast<std::size_t>(to - start);
        return good;
    }

    void add_to_sum(const std::uint8_t* from, std::size_t size) {
        while (size > 0) {
            // (As many as the sums hold without running over.)
            auto n = std::min<std::size_t>(size, 5552);
            size -= n;
            for (; n >= 16; n -= 16, from += 16) {
                std::uint32_t sum = 0, by_place = 0;
                for (std::uint32_t i = 0; i < 16; ++i)
                    sum += from[i], by_place += (16 - i) * from[i];
                high_ += low_ * 16 + by_place;
                low_ += sum;
            }
            for (; n > 0; --n)
                low_ += *from++, high_ += low_;
            low_ %= 65521, high_ %= 65521;
        }
    }

    std::vector<std::span<const std::uint8_t>> pieces_;
    std::size_t piece_ = 0;
    const std::uint8_t *at_ = nullptr, *end_ = nullptr;
    std::uint64_t bits_ = 0;
    int count_ = 0, zeros_ = 0;
    std::vector<std::uint8_t> made_;
    std::size_t given_ = 0, filled_ = 0, stored_ = 0;
    std::uint32_t low_ = 1, high_ = 0;
    bool last_ = false;
    state state_ = state::block;
    code_table<11, 288> codes_;
    code_table<8, 32> distances_;
};

png_rows::png_rows() = default;
png_rows::~png_rows() = default;

std::unique_ptr<png_rows> png_rows::open(std::span<const std::uint8_t> file) {
    lodepng::State state;
    unsigned width = 0, height = 0;
    if (lodepng_inspect(&width, &height, &state, file.data(), file.size()) != 0 || width == 0 ||
        height == 0 || width > 16384 || height > 16384 ||
        std::uint64_t{width} * height > most_png_pixels)
        return nullptr;
    const auto& mode = state.info_png.color;
    const std::size_t pixel = mode.colortype == LCT_PALETTE ? 1
                              : mode.colortype == LCT_RGB   ? 3
                              : mode.colortype == LCT_RGBA  ? 4
                                                            : 0;
    if (pixel == 0 || mode.bitdepth != 8 || state.info_png.interlace_method != 0)
        return nullptr;
    std::unique_ptr<png_rows> out(new png_rows);
    out->width_ = static_cast<int>(width), out->height_ = static_cast<int>(height);
    out->pixel_ = pixel, out->line_ = pixel * width;
    out->format_ = pixel == 1 ? content::pixel_format::indexed8 : content::pixel_format::rgba8;
    std::vector<std::span<const std::uint8_t>> pieces;
    // (The chunks come after the eight bytes a PNG file starts with: a length, a name, as many
    // bytes and a check of them.)
    for (std::size_t at = 8; file.size() - at >= 12;) {
        const std::size_t size = (std::size_t{file[at]} << 24) | (std::size_t{file[at + 1]} << 16) |
                                 (std::size_t{file[at + 2]} << 8) | file[at + 3];
        if (size > file.size() - at - 12)
            return nullptr;
        const std::string_view name(reinterpret_cast<const char*>(file.data()) + at + 4, 4);
        const auto body = file.subspan(at + 8, size);
        // (A chunk that is damaged, or must be known to read the picture and is not, is for
        // `decode_png`. The pixels have one more checksum, but that is known with the last row
        // alone, and wrong rows would be given before it.)
        const bool needed = (file[at + 4] & 0x20) == 0;
        if (lodepng_chunk_check_crc(file.data() + at) != 0 ||
            (needed && name != "IHDR" && name != "PLTE" && name != "IDAT" && name != "IEND"))
            return nullptr;
        if (name == "PLTE" && (size == 0 || size % 3 != 0 || size > 768))
            return nullptr;
        if (name == "PLTE" && pixel == 1) {
            auto& colours = out->palette_.emplace().colors;
            for (std::size_t i = 0; i < size / 3; ++i)
                colours[i] = {body[i * 3], body[i * 3 + 1], body[i * 3 + 2]};
        } else if (name == "tRNS" && pixel == 3) {
            return nullptr; // (one colour of it is clear)
        } else if (name == "IDAT") {
            pieces.push_back(body);
        } else if (name == "IEND") {
            if (pixel == 1 && !out->palette_)
                return nullptr;
            out->packed_ = std::make_unique<inflater>(std::move(pieces));
            out->above_.assign(out->line_ + 1, 0);
            out->now_.assign(out->line_ + 1, 0);
            if (pixel == 3)
                out->wide_.assign(std::size_t{width} * 4, 255);
            return out;
        }
        at += size + 12;
    }
    return nullptr;
}

const std::uint8_t* png_rows::next() {
    if (bad_ || row_ >= height_)
        return nullptr;
    std::swap(above_, now_);
    auto* const row = now_.data() + 1;
    const auto* const above = above_.data() + 1;
    bad_ = !packed_->read(now_.data(), line_ + 1) ||
           !(pixel_ == 4   ? unfilter<4>(now_[0], row, above, line_)
             : pixel_ == 3 ? unfilter<3>(now_[0], row, above, line_)
                           : unfilter<1>(now_[0], row, above, line_)) ||
           (++row_ == height_ && !packed_->ends_well());
    if (bad_)
        return nullptr;
    if (pixel_ != 3)
        return row;
    for (std::size_t x = 0, n = static_cast<std::size_t>(width_); x < n; ++x)
        std::memcpy(&wide_[x * 4], row + x * 3, 3);
    return wide_.data();
}

} // namespace starspeed::formats
