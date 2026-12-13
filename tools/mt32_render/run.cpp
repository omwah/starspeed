#include "mt32_render/mt32_render.h"

#include "audio/mt32_music.h"
#include "audio/mt32_roms.h"
#include "audio/mt32_synth.h"
#include "formats/modern/midi_read.h"
#include "settings/settings.h"
#include "settings/settings_file.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <memory>
#include <ostream>

namespace starspeed::tools::mt32_render {

namespace fs = std::filesystem;

namespace {

/// The largest MIDI file read, in bytes (as the game reads).
constexpr std::uintmax_t largest_file = 256u * 1024u * 1024u;

/// How long the render goes on after the song ends, for the notes that ring on.
constexpr std::int64_t tail_ns = 3'000'000'000;

/// What a piece of the render is, in nanoseconds: the synthesiser is stepped by it, and the frames
/// it was stepped by are taken out a piece later (it needs the next frame to blend towards).
constexpr std::int64_t piece_ns = 10'000'000;

constexpr const char* usage_text =
    "usage: starspeed-mt32-render [--roms <dir>] <in.mid> <out.wav> [--seconds N] [--rate 44100]\n"
    "  Renders a Standard MIDI File through the emulated Roland MT-32 into a 16-bit stereo WAV file.\n"
    "  The MT-32's ROMs are the player's own and are not shipped with starspeed. They are looked for in\n"
    "  --roms, else in $STARSPEED_MT32_ROMS, the settings file's [audio] mt32_roms, and the game's\n"
    "  mt32-roms folder.\n"
    "  --seconds N   render N seconds (1 to 900); without it, the song and what rings on after it\n"
    "  --rate R      frames a second (8000 to 96000, 44100 if not given)\n";

/// The number in `text` whole, or none.
std::optional<double> number_of(const std::string& text) {
    if (text.empty())
        return std::nullopt;
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text.c_str(), &end);
    if (errno != 0 || end != text.c_str() + text.size() || !std::isfinite(value))
        return std::nullopt;
    return value;
}

/// The folder of ROMs the settings file names, if it names one.
std::string settings_roms() {
    const auto file = settings::default_settings_file();
    if (file.empty())
        return {};
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return {};
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto read = settings::parse_settings(text);
    return read ? read->audio.mt32_roms : std::string();
}

void little(core::byte_vector& out, std::uint32_t v, int bytes) {
    for (int i = 0; i < bytes; ++i)
        out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

/// A line telling what to do about ROMs that are not there.
std::string no_roms(const std::vector<fs::path>& folders) {
    std::string out = "no complete set of MT-32 ROMs found";
    if (!folders.empty()) {
        out += " in";
        for (const auto& f : folders)
            out += " " + f.string();
    }
    out += ". The ROMs are the player's own and are not shipped with starspeed: give the folder "
           "that holds them with --roms, or set STARSPEED_MT32_ROMS";
    return out;
}

} // namespace

core::result<options> parse_args(std::span<const std::string> args) {
    options out;
    std::vector<std::string> files;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        const auto value = [&]() -> const std::string* {
            return i + 1 < args.size() ? &args[++i] : nullptr;
        };
        if (a == "--roms" || a == "--seconds" || a == "--rate") {
            const auto* v = value();
            if (!v)
                return core::fail(core::errc::invalid, a + " needs a value");
            if (a == "--roms") {
                if (v->empty())
                    return core::fail(core::errc::invalid, "--roms needs a folder");
                out.roms = fs::path(*v);
            } else if (a == "--seconds") {
                const auto n = number_of(*v);
                if (!n || *n < 1 || *n > most_seconds)
                    return core::fail(core::errc::invalid,
                                      "--seconds must be a number from 1 to " +
                                          std::to_string(static_cast<int>(most_seconds)));
                out.seconds = *n;
            } else {
                const auto n = number_of(*v);
                if (!n || *n != std::floor(*n) || *n < slowest_rate || *n > fastest_rate)
                    return core::fail(core::errc::invalid,
                                      "--rate must be a whole number from " +
                                          std::to_string(slowest_rate) + " to " +
                                          std::to_string(fastest_rate));
                out.rate = static_cast<int>(*n);
            }
        } else if (a.size() > 1 && a[0] == '-') {
            return core::fail(core::errc::invalid, "there is no option " + a);
        } else {
            files.push_back(a);
        }
    }
    if (files.size() != 2)
        return core::fail(core::errc::invalid,
                          files.size() < 2 ? "it needs a MIDI file to read and a WAV file to write"
                                           : "it takes one MIDI file and one WAV file");
    out.input = files[0];
    out.output = files[1];
    return out;
}

std::vector<fs::path> rom_folders(const options& asked, const std::string& from_environment,
                                  const std::string& from_settings, const fs::path& data_dir) {
    if (asked.roms)
        return {*asked.roms};
    // (After the variable's folder, the game's own lookup: the settings', then its data folder's.)
    std::vector<fs::path> out;
    if (!from_environment.empty())
        out.push_back(from_environment);
    for (auto& folder : audio::mt32_search_folders(from_settings, data_dir, {}))
        out.push_back(std::move(folder));
    return out;
}

core::byte_vector stereo_wav(std::span<const std::int16_t> frames, std::uint32_t rate) {
    core::byte_vector out{'R', 'I', 'F', 'F'};
    const auto data = static_cast<std::uint32_t>(frames.size() * 2);
    little(out, 36 + data, 4);
    out.insert(out.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    little(out, 16, 4);
    little(out, 1, 2);        // (PCM)
    little(out, 2, 2);        // (two channels)
    little(out, rate, 4);
    little(out, rate * 4, 4); // (bytes a second)
    little(out, 4, 2);        // (bytes a frame)
    little(out, 16, 2);
    out.insert(out.end(), {'d', 'a', 't', 'a'});
    little(out, data, 4);
    for (const auto s : frames)
        little(out, static_cast<std::uint16_t>(s), 2);
    return out;
}

int run(std::span<const std::string> args, std::ostream& out, std::ostream& err) {
    if (std::any_of(args.begin(), args.end(),
                    [](const std::string& a) { return a == "--help" || a == "-h"; })) {
        out << usage_text;
        return 0;
    }
    const auto asked = parse_args(args);
    if (!asked) {
        err << "starspeed-mt32-render: " << asked.error().message << "\n" << usage_text;
        return 2;
    }

    // (The WAV never takes the place of the MIDI file.)
    std::error_code ignored;
    if (asked->input.lexically_normal() == asked->output.lexically_normal() ||
        fs::equivalent(asked->input, asked->output, ignored)) {
        err << "starspeed-mt32-render: the output " << asked->output.string()
            << " is the input file; give another name\n";
        return 2;
    }
    // (Nor the name it is written under before it is renamed.)
    fs::path partial_name = asked->output;
    partial_name += ".part";
    if (asked->input.lexically_normal() == partial_name.lexically_normal() ||
        fs::equivalent(asked->input, partial_name, ignored)) {
        err << "starspeed-mt32-render: the input " << asked->input.string()
            << " has the name the output is written under (" << partial_name.string()
            << "); give another output name\n";
        return 2;
    }

    // The song: read, and made ready as the game makes it.
    const auto size = fs::file_size(asked->input, ignored);
    if (ignored || size > largest_file) {
        err << "starspeed-mt32-render: " << asked->input.string()
            << (ignored ? " cannot be read" : " is larger than the game reads") << "\n";
        return 2;
    }
    std::ifstream in(asked->input, std::ios::binary);
    if (!in) {
        err << "starspeed-mt32-render: " << asked->input.string() << " cannot be read\n";
        return 2;
    }
    const core::byte_vector bytes((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
    const auto file = formats::decode_midi(bytes);
    if (!file) {
        err << "starspeed-mt32-render: " << asked->input.string() << ": " << file.error().message
            << "\n";
        return 2;
    }
    auto made = audio::mt32_song::make(*file);
    if (!made) {
        err << "starspeed-mt32-render: " << asked->input.string() << ": " << made.error().message
            << "\n";
        return 2;
    }
    const auto song = std::make_shared<const audio::mt32_song>(std::move(*made));

    // The synthesiser, on the player's ROMs.
    const char* variable = std::getenv("STARSPEED_MT32_ROMS");
    const auto folders = rom_folders(*asked, variable ? variable : "", settings_roms(),
                                     settings::default_data_dir());
    const auto roms = audio::find_mt32_roms(folders);
    if (!roms) {
        err << "starspeed-mt32-render: " << no_roms(folders)
            << (audio::mt32_available() ? "" : " (this build has no MT-32 synthesiser either)")
            << "\n";
        return 2;
    }
    std::string error;
    const auto synth = audio::mt32_synth::create(*roms, asked->rate, error);
    if (!synth) {
        err << "starspeed-mt32-render: " << error << "\n";
        return 2;
    }
    synth->count_partials(true);
    synth->set_immediate_midi(true); // (as the game plays pack music: each message at its own time)

    // The render: the song is played into the synthesiser a piece of time at a time, and the
    // frames of a piece are taken out when the next has been played.
    const std::int64_t total_ns =
        asked->seconds ? static_cast<std::int64_t>(std::llround(*asked->seconds * 1e9))
                       : static_cast<std::int64_t>(song->length()) + tail_ns;
    const std::int64_t pieces = (total_ns + piece_ns - 1) / piece_ns;
    const auto frames_until = [&](std::int64_t piece) {
        return std::min(total_ns, piece * piece_ns) * asked->rate / 1'000'000'000;
    };
    audio::mt32_tune tune;
    tune.start(*synth, song, false, 1.0);
    std::vector<std::int16_t> samples(static_cast<std::size_t>(frames_until(pieces)) * 2);
    for (std::int64_t piece = 1; piece <= pieces + 1; ++piece) {
        tune.run(*synth, std::chrono::nanoseconds(piece_ns));
        if (piece < 2)
            continue;
        const auto first = static_cast<std::size_t>(frames_until(piece - 2));
        const auto count = static_cast<std::size_t>(frames_until(piece - 1)) - first;
        synth->render(std::span<std::int16_t>(samples).subspan(first * 2, count * 2), asked->rate);
    }
    int peak = 0;
    for (const auto s : samples)
        peak = std::max(peak, std::abs(static_cast<int>(s)));

    // Written under another name and renamed when it is whole, so that a failed write leaves no
    // half a file (or the file that was there before) in the output's place.
    const auto wav = stereo_wav(samples, static_cast<std::uint32_t>(asked->rate));
    const fs::path& partial = partial_name;
    bool written = false;
    {
        std::ofstream write(partial, std::ios::binary);
        if (write && write.write(reinterpret_cast<const char*>(wav.data()),
                                 static_cast<std::streamsize>(wav.size()))) {
            write.close();
            written = !write.fail();
        }
    }
    if (written) {
        fs::rename(partial, asked->output, ignored);
        written = !ignored;
    }
    if (!written) {
        fs::remove(partial, ignored);
        err << "starspeed-mt32-render: " << asked->output.string() << " cannot be written\n";
        return 2;
    }

    const double seconds = static_cast<double>(samples.size() / 2) / asked->rate;
    out << "ROMs: " << roms->name << "\n"
        << "wrote " << asked->output.string() << ": " << std::fixed << std::setprecision(2)
        << seconds << " seconds, " << asked->rate << " Hz, 16-bit stereo\n"
        << "song: " << static_cast<double>(song->length()) / 1e9 << " seconds, "
        << song->facts().events << " events\n"
        << "peak level: " << peak << " of 32767";
    if (peak > 0)
        out << " (" << std::setprecision(1) << 20.0 * std::log10(peak / 32767.0) << " dB)";
    out << "\nmost partials sounding at once: " << synth->peak_partials()
        << " (an MT-32 has 32; notes beyond them take the place of others)\n";
    if (peak == 0)
        out << "warning: nothing is heard; the notes may be on channel 1 (which no part plays by "
               "default), or on no channel a part is set to\n";
    else if (peak >= 32767)
        out << "warning: the level reaches full scale, so the sound may be clipped\n";
    return 0;
}

} // namespace starspeed::tools::mt32_render
