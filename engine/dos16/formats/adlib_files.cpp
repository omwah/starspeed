#include "dos16/formats/adlib_files.h"

#include "core/words.h"

#include <bit>

namespace starspeed::formats {

using core::errc;
using core::fail;

core::result<instrument_bank> parse_instrument_bank(core::byte_view file) {
    constexpr std::size_t name_record = 12, data_record = 30;
    core::byte_reader r(file);
    instrument_bank bank;
    bank.major = r.u8();
    bank.minor = r.u8();
    if (r.text(6) != "ADLIB-")
        return fail(errc::bad_format, core::tr("adlib_files.instrument_bank_no_adlib_signature"));
    r.skip(2); // how many are used
    const std::size_t count = r.u16();
    const std::size_t names = r.u32();
    const std::size_t data = r.u32();
    for (std::size_t i = 0; i < count && r.ok(); ++i) {
        r.seek(names + i * name_record);
        bank_instrument ins;
        ins.index = r.u16();
        ins.used = r.u8() != 0;
        ins.name = std::string(r.text(9));
        r.seek(data + ins.index * data_record);
        ins.percussive = r.u8();
        ins.voice = r.u8();
        for (auto* op : {&ins.modulator, &ins.carrier})
            for (auto& v : op->values)
                v = r.u8();
        ins.modulator.waveform = r.u8();
        ins.carrier.waveform = r.u8();
        bank.instruments.push_back(std::move(ins));
    }
    if (!r.ok())
        return fail(errc::bad_format, core::tr("adlib_files.instrument_bank_record_lies_outside"));
    return bank;
}

core::result<song> parse_song(core::byte_view file) {
    constexpr std::size_t header = 182, track_name = 15, voice_count = 11;
    core::byte_reader r(file);
    const auto major = r.u16(), minor = r.u16();
    if (major != 0 || minor != 4)
        return fail(errc::bad_format, core::tr("adlib_files.song_not_version_0_4"));
    r.skip(40); // a signature
    song s;
    s.ticks_per_beat = r.u16();
    s.beats_per_measure = r.u16();
    r.skip(5); // the editor's scales and a spare byte
    s.mode = r.u8();
    r.seek(header);

    auto number = [&] { return std::bit_cast<float>(r.u32()); };
    auto changes = [&] {
        std::vector<song_change> out;
        const std::size_t n = r.u16();
        for (std::size_t i = 0; i < n && r.ok(); ++i) {
            const auto tick = r.u16();
            out.push_back({tick, number()});
        }
        return out;
    };
    r.skip(track_name);
    s.tempo = number();
    s.tempo_changes = changes();
    for (std::size_t v = 0; v < voice_count && r.ok(); ++v) {
        song_voice voice;
        r.skip(track_name);
        const std::size_t length = r.u16();
        for (std::size_t t = 0; t < length && r.ok();) {
            const auto note = r.u16(), ticks = r.u16();
            voice.notes.push_back({note, ticks});
            t += ticks;
        }
        r.skip(track_name);
        const std::size_t n = r.u16();
        for (std::size_t i = 0; i < n && r.ok(); ++i) {
            song_instrument ins;
            ins.tick = r.u16();
            ins.name = std::string(r.text(9));
            r.skip(3);
            voice.instruments.push_back(std::move(ins));
        }
        r.skip(track_name);
        voice.volumes = changes();
        r.skip(track_name);
        voice.pitches = changes();
        s.voices.push_back(std::move(voice));
    }
    if (!r.ok() || r.remaining() != 0)
        return fail(errc::bad_format, core::tr("adlib_files.song_tracks_do_not_end"));
    return s;
}

} // namespace starspeed::formats
