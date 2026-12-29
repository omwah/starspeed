#include "dos16/audio/adlib_data.h"

#include "core/words.h"

#include <algorithm>

namespace starspeed::audio {

std::vector<std::uint8_t> driver_data(std::span<const std::uint8_t> file,
                                      const sequencer_layout& layout, std::string& error) {
    return driver_image(file, layout.data_paragraph, error);
}

std::vector<std::uint8_t> driver_image(std::span<const std::uint8_t> file,
                                       std::uint16_t data_paragraph, std::string& error) {
    if (file.size() < 0x20 || file[0] != 'M' || file[1] != 'Z') {
        error = core::tr("adlib_data.sound_driver_not_program_file");
        return {};
    }
    const std::size_t header = static_cast<std::size_t>(file[8] | file[9] << 8) * 16;
    if (file.size() < header + 0x30) {
        error = core::tr("adlib_data.sound_driver_too_short");
        return {};
    }
    const auto paragraph =
        static_cast<std::uint16_t>(file[header + 0x2A] | file[header + 0x2B] << 8);
    if (paragraph != data_paragraph) {
        error = core::tr("adlib_data.not_sound_driver_game_expects");
        return {};
    }
    std::vector<std::uint8_t> image(0x10000);
    const std::size_t data = header + static_cast<std::size_t>(data_paragraph) * 16u;
    if (file.size() > data)
        std::copy(file.begin() + static_cast<std::ptrdiff_t>(data),
                  file.begin() + static_cast<std::ptrdiff_t>(std::min(file.size(), data + 0x10000)),
                  image.begin());
    return image;
}

std::vector<sequence_step> read_sequence_steps(std::span<const std::uint8_t> data,
                                               std::uint16_t offset) {
    using kind = sequence_step::kind;
    constexpr std::size_t most_steps = 4000;
    std::vector<sequence_step> out;
    std::size_t at = offset;
    auto byte = [&](std::size_t i) { return static_cast<int>(data[i]); };
    auto signed_byte = [&](std::size_t i) {
        return static_cast<int>(static_cast<std::int8_t>(data[i]));
    };
    while (out.size() < most_steps && at + 1 < data.size()) {
        sequence_step step;
        step.at = static_cast<std::uint16_t>(at);
        const int op = data[at];
        std::size_t length = 2;
        if (op < 0xF5) {
            step.values = {op, byte(at + 1)};
        } else {
            step.what = static_cast<kind>(static_cast<int>(kind::volume_offset) + op - 0xF5);
            switch (step.what) {
            case kind::end:
                length = 1;
                break;
            case kind::volume_slide:
                length = 3;
                if (at + 2 < data.size())
                    step.values = {byte(at + 1), signed_byte(at + 2)};
                break;
            case kind::random_choice: {
                const int n = byte(at + 1);
                length = static_cast<std::size_t>(n) + 3;
                if (at + length > data.size())
                    break;
                for (int i = 0; i < n; ++i)
                    step.values.push_back(byte(at + 2 + static_cast<std::size_t>(i)));
                // Where the value drawn is put: counted from the byte after this command.
                step.values.push_back(signed_byte(at + length - 1));
                break;
            }
            case kind::volume:
            case kind::release_gap:
            case kind::instrument:
                step.values = {byte(at + 1)};
                break;
            default:
                step.values = {signed_byte(at + 1)};
                break;
            }
        }
        if (at + length > data.size())
            break;
        // A note of no ticks stops the voice, so nothing after it is played.
        const bool ends =
            step.what == kind::end || (step.what == kind::note && step.values[1] == 0);
        out.push_back(std::move(step));
        if (ends)
            break;
        at += length;
    }
    return out;
}

} // namespace starspeed::audio
