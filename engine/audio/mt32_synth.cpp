#include "audio/mt32_synth.h"

#ifdef STARSPEED_HAVE_MT32EMU

#include <mt32emu/c_interface/c_interface.h>

#include <algorithm>
#include <cstdarg>
#include <mutex>
#include <vector>

namespace starspeed::audio {

namespace {

constexpr std::chrono::milliseconds max_buffered{250};
/// Rendered at a time.
constexpr std::int64_t chunk_frames = 256;

// The library reports to the standard output unless told otherwise.
mt32emu_report_handler_version MT32EMU_C_CALL report_version(mt32emu_report_handler_i) {
    return MT32EMU_REPORT_HANDLER_VERSION_0;
}
void MT32EMU_C_CALL ignore_debug(void*, const char*, va_list) {}
void MT32EMU_C_CALL ignore_message(void*, const char*) {}

const mt32emu_report_handler_i_v0& quiet_handler() {
    static const mt32emu_report_handler_i_v0 handler = [] {
        mt32emu_report_handler_i_v0 h{};
        h.getVersionID = report_version;
        h.printDebug = ignore_debug;
        h.showLCDMessage = ignore_message;
        return h;
    }();
    return handler;
}

} // namespace

struct mt32_synth::impl {
    mt32emu_context context = nullptr;
    mutable std::mutex mutex;
    int rate = 0;
    std::vector<std::int16_t> buffer; ///< pending stereo frames
    std::size_t read_pos = 0;         ///< in frames
    double phase = 0;                 ///< fractional position between buffered frames
    std::int64_t carry = 0;           ///< remainder of `advance`, in nanoseconds times the rate

    ~impl() {
        if (context) {
            mt32emu_close_synth(context);
            mt32emu_free_context(context);
        }
    }
};

mt32_synth::mt32_synth(std::unique_ptr<impl> i) : i_(std::move(i)) {}
mt32_synth::~mt32_synth() = default;

std::unique_ptr<mt32_synth> mt32_synth::create(const mt32_rom_set& roms, int output_rate, std::string& error) {
    auto i = std::make_unique<impl>();
    mt32emu_report_handler_i handler;
    handler.v0 = &quiet_handler();
    i->context = mt32emu_create_context(handler, nullptr);
    if (!i->context) {
        error = "the MT-32 synthesiser could not be made";
        return nullptr;
    }
    for (const auto* rom : {&roms.control, &roms.pcm}) {
        mt32emu_return_code code = MT32EMU_RC_FILE_NOT_FOUND;
        if (rom->size() == 1)
            code = mt32emu_add_rom_file(i->context, (*rom)[0].string().c_str());
        else if (rom->size() == 2)
            code = mt32emu_merge_and_add_rom_files(i->context, (*rom)[0].string().c_str(),
                                                   (*rom)[1].string().c_str());
        if (code < MT32EMU_RC_OK) {
            error = "an MT-32 ROM could not be loaded" +
                    (rom->empty() ? std::string() : " (" + (*rom)[0].string() + ")");
            return nullptr;
        }
    }
    // The analogue circuit's filtering as well as the digital part, brought to the rate asked for.
    mt32emu_set_analog_output_mode(i->context, MT32EMU_AOM_ACCURATE);
    mt32emu_set_stereo_output_samplerate(i->context, output_rate);
    if (mt32emu_open_synth(i->context) != MT32EMU_RC_OK) {
        error = "the MT-32 synthesiser would not start with these ROMs (" + roms.name + ")";
        return nullptr;
    }
    i->rate = static_cast<int>(mt32emu_get_actual_stereo_output_samplerate(i->context));
    return std::unique_ptr<mt32_synth>(new mt32_synth(std::move(i)));
}

void mt32_synth::write(std::uint8_t byte) {
    std::lock_guard lock(i_->mutex);
    mt32emu_parse_stream(i_->context, &byte, 1);
}

void mt32_synth::advance(std::chrono::nanoseconds time) {
    std::lock_guard lock(i_->mutex);
    auto& d = *i_;
    constexpr std::int64_t ns_per_second = 1'000'000'000;
    d.carry += time.count() * d.rate;
    std::int64_t frames = d.carry / ns_per_second;
    d.carry -= frames * ns_per_second;

    if (d.read_pos > 0) { // (what has been heard goes)
        d.buffer.erase(d.buffer.begin(), d.buffer.begin() + static_cast<std::ptrdiff_t>(d.read_pos * 2));
        d.read_pos = 0;
    }
    const auto limit = static_cast<std::size_t>(d.rate * max_buffered.count() / 1000) * 2;
    std::int16_t chunk[chunk_frames * 2];
    while (frames > 0) {
        // The synthesiser keeps running (so its notes stay in time) even when output is dropped.
        const auto n = std::min(frames, chunk_frames);
        mt32emu_render_bit16s(d.context, chunk, static_cast<mt32emu_bit32u>(n));
        const auto room = limit - std::min(limit, d.buffer.size());
        d.buffer.insert(d.buffer.end(), chunk, chunk + std::min(room, static_cast<std::size_t>(n * 2)));
        frames -= n;
    }
}

void mt32_synth::render(std::span<std::int16_t> frames, int sample_rate) {
    std::lock_guard lock(i_->mutex);
    auto& d = *i_;
    const double step = static_cast<double>(d.rate) / static_cast<double>(sample_rate);
    for (std::size_t i = 0; i + 1 < frames.size(); i += 2) {
        std::int16_t value[2] = {0, 0};
        if ((d.read_pos + 1) * 2 < d.buffer.size()) {
            for (std::size_t side = 0; side < 2; ++side) {
                const double a = d.buffer[d.read_pos * 2 + side], b = d.buffer[d.read_pos * 2 + 2 + side];
                value[side] = static_cast<std::int16_t>(a + (b - a) * d.phase);
            }
            d.phase += step;
            const auto whole = static_cast<std::size_t>(d.phase);
            d.read_pos += whole;
            d.phase -= static_cast<double>(whole);
        }
        frames[i] = value[0];
        frames[i + 1] = value[1];
    }
    d.read_pos = std::min(d.read_pos, d.buffer.size() / 2);
}

void mt32_synth::read_memory(std::uint32_t address, std::span<std::uint8_t> out) const {
    std::lock_guard lock(i_->mutex);
    // The library counts the address's bytes as seven bits each.
    const std::uint32_t linear = (address & 0x7F0000) >> 2 | (address & 0x7F00) >> 1 | (address & 0x7F);
    mt32emu_read_memory(i_->context, linear, static_cast<mt32emu_bit32u>(out.size()), out.data());
}

std::string mt32_synth::display() const {
    std::lock_guard lock(i_->mutex);
    char text[32] = {};
    mt32emu_get_display_state(i_->context, text, MT32EMU_BOOL_FALSE);
    return text;
}

} // namespace starspeed::audio

#else // a build without the synthesiser

namespace starspeed::audio {

struct mt32_synth::impl {};

mt32_synth::mt32_synth(std::unique_ptr<impl> i) : i_(std::move(i)) {}
mt32_synth::~mt32_synth() = default;

std::unique_ptr<mt32_synth> mt32_synth::create(const mt32_rom_set&, int, std::string& error) {
    error = "this build has no MT-32 synthesiser";
    return nullptr;
}
void mt32_synth::write(std::uint8_t) {}
void mt32_synth::advance(std::chrono::nanoseconds) {}
void mt32_synth::render(std::span<std::int16_t> frames, int) {
    for (auto& s : frames)
        s = 0;
}
void mt32_synth::read_memory(std::uint32_t, std::span<std::uint8_t> out) const {
    for (auto& b : out)
        b = 0;
}
std::string mt32_synth::display() const { return {}; }

} // namespace starspeed::audio

#endif
