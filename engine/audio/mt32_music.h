#pragma once
/// @file
/// A Standard MIDI File played note for note on the emulated Roland MT-32, as a pack's music: the
/// song made ready (`mt32_song`), and a tune playing it into a MIDI sink (`mt32_tune`). The
/// emulator is the same one the original games' drivers play on, and the player's own ROMs are
/// what make it sound.
#include "audio/midi_sink.h"
#include "audio/sound_driver.h"
#include "core/error.h"
#include "formats/modern/midi_read.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace starspeed::audio {

/// The longest song played on the MT-32, in seconds, and the most events it may have: as for a MIDI
/// file played on a SoundFont.
inline constexpr int longest_mt32_seconds = 10 * 60;
inline constexpr std::size_t most_mt32_events = 500'000;

/// The longest system-exclusive message the emulator takes, in bytes from its F0 to its F7.
inline constexpr std::size_t longest_mt32_message = 32768;

/// What a real MT-32's input buffer holds of one system-exclusive message, in bytes: a longer one
/// plays on the emulator but not on the hardware.
inline constexpr std::size_t longest_mt32_hardware_message = 1000;

/// What a song is, as a pack's checks and the tool that renders one report it.
struct mt32_song_facts {
    std::size_t events = 0;          ///< every event of every track, as the file has them
    std::size_t system_messages = 0; ///< system-exclusive messages sent
    std::size_t longest_system = 0;  ///< the longest, in bytes from its F0 (or F7) on
    std::size_t foreign_system = 0;  ///< system-exclusive messages that are not Roland MT-32's
    bool sets_part_channels = false; ///< sends the system area's channel assignment
    std::vector<int> melodic;        ///< the channels (1 to 16) that strike notes, but the tenth
    bool rhythm = false;             ///< the tenth channel strikes notes
    double seconds = 0;              ///< how long it plays once
};

/// A song as an MT-32 is played it: its events from all tracks in time, each with the time it is
/// sent at in nanoseconds (tempo changes are in them), and the bytes to send.
class mt32_song {
public:
    /// One thing to send.
    struct item {
        std::uint64_t at = 0;    ///< nanoseconds from the start
        std::uint32_t first = 0; ///< where its bytes are in the song's bytes
        std::uint32_t size = 0;
    };

    /// Merges the tracks' events in time (events at one time keep the tracks' order), turning
    /// tempo changes into times and leaving out the other meta events. Refuses a song of more than
    /// `most_mt32_events` events, or longer than `longest_mt32_seconds`, or one with a
    /// system-exclusive message longer than `longest_mt32_message`.
    static core::result<mt32_song> make(const formats::midi_file& file);

    std::span<const item> items() const { return items_; }
    std::span<const std::uint8_t> bytes_of(const item& i) const {
        return std::span<const std::uint8_t>(bytes_).subspan(i.first, i.size);
    }
    /// How long it plays once, in nanoseconds: to its last event, or the end of its longest track.
    std::uint64_t length() const { return length_; }
    const mt32_song_facts& facts() const { return facts_; }
    /// About how many bytes it takes up.
    std::size_t memory() const { return items_.size() * sizeof(item) + bytes_.size(); }

private:
    std::vector<item> items_;
    std::vector<std::uint8_t> bytes_;
    std::uint64_t length_ = 0;
    mt32_song_facts facts_;
};

/// A song being played into a sink, `run` by the time that passes.
class mt32_tune {
public:
    /// Starts `song` from its beginning, with the synthesiser reset (as a player of files would
    /// power it on) and what it has rendered ahead dropped; `volume` (0 to 1) is how loud it is.
    /// Nothing else is sent until `run`.
    void start(midi_sink& sink, std::shared_ptr<const mt32_song> song, bool loop, double volume);
    /// Whether a song is playing: it has not reached its end (a looping one never does) or been
    /// stopped.
    bool playing() const { return song_ != nullptr; }
    /// Lets `time` go by: sends what is due, in order, advancing the sink between so that each
    /// message comes at its own time, and the sink by `time` in all (also when nothing plays). At
    /// the end a song that loops starts again from its first event at once; one that does not has
    /// its notes released and ends.
    void run(midi_sink& sink, std::chrono::nanoseconds time);
    /// Stops it at once: the notes are released and what has been rendered ahead is dropped, and no
    /// time passes for it. A song that has ended has stopped already.
    void stop(midi_sink& sink);
    /// Lowers it to nothing over `time` (counted in what `run` is given), then stops it. Another
    /// fade while one is under way changes nothing.
    void fade(std::chrono::nanoseconds time);
    /// Whether a fade is under way.
    bool fading() const { return fade_total_ > 0; }
    /// Forgets the song without sending anything: the sink it played on is gone.
    void drop() { song_.reset(), fade_total_ = fade_left_ = 0; }

private:
    /// Releases the notes of every channel.
    static void release(midi_sink& sink);
    std::shared_ptr<const mt32_song> song_;
    bool loop_ = false;
    double volume_ = 1.0;
    std::uint64_t position_ = 0; ///< nanoseconds from the start of the pass it is in
    std::size_t next_ = 0;
    std::int64_t fade_total_ = 0, fade_left_ = 0; ///< nanoseconds
};

/// What a game with no original sound driver (a pack's) puts in the place of one when the player
/// chooses the MT-32: it plays no effect itself, and says that it is the MT-32 and where a cue's
/// `mt32` source plays.
class mt32_music_driver final : public sound_driver {
public:
    explicit mt32_music_driver(midi_sink& synth) : synth_(synth) {}
    void play(int, int) override {}
    void stop() override {}
    void tick() override {}
    std::string_view device() const override { return "mt32"; }
    midi_sink* music_sink() override { return &synth_; }

private:
    midi_sink& synth_;
};

} // namespace starspeed::audio
