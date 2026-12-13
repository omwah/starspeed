#pragma once
/// @file
/// A Standard MIDI File played note for note on the emulated Roland MT-32, as a pack's music: the
/// song made ready (`mt32_song`), a tune playing it into a MIDI sink (`mt32_tune`), the player
/// that keeps a tune's time by the audio that is heard (`mt32_music_player`) and the audio source
/// that drives it (`mt32_music_source`). The emulator is the same one the original games' drivers
/// play on, and the player's own ROMs are what make it sound.
#include "audio/audio_source.h"
#include "audio/midi_sink.h"
#include "audio/sound_driver.h"
#include "core/error.h"
#include "formats/modern/midi_read.h"

#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string_view>
#include <vector>

namespace starspeed::audio {

class mt32_synth;

/// The longest song played on the MT-32, in seconds, and the most events it may have: as for a MIDI
/// file played on a SoundFont.
inline constexpr int longest_mt32_seconds = 10 * 60;
inline constexpr std::size_t most_mt32_events = 500'000;

/// The longest system-exclusive message the emulator takes, in bytes from its F0 to its F7.
inline constexpr std::size_t longest_mt32_message = formats::longest_system_message;

/// What a real MT-32's input buffer holds of one system-exclusive message, in bytes: a longer one
/// plays on the emulator but not on the hardware.
inline constexpr std::size_t longest_mt32_hardware_message = 1000;

/// The shortest a looping song may be: a loop of less is refused where the game reads it (it would
/// start again many times in a tick, and is no music), and the checker says so.
inline constexpr std::chrono::milliseconds shortest_mt32_loop{250};

/// How many short messages a second a real MT-32's MIDI input takes at most, sustained (about
/// 1300 at the serial speed of MIDI; the checker warns of a file that asks for more).
inline constexpr int most_mt32_messages_a_second = 1300;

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
    int peak_messages = 0; ///< the most short messages in any quarter of a second, times four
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
        bool system = false; ///< a system-exclusive message (its bytes are not a channel message)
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
    /// What a loop's seam restores: the channels that strike notes (bit 0 is channel 1), and the
    /// items (indices into `items()`) that set them up: the program changes, controllers and pitch
    /// bends sent after the start (not at 0) and before the channel's first note.
    std::uint16_t note_channels() const { return note_channels_; }
    std::span<const std::uint32_t> setup() const { return setup_; }
    /// How long it plays once, in nanoseconds: to its last event, or the end of its longest track.
    std::uint64_t length() const { return length_; }
    const mt32_song_facts& facts() const { return facts_; }
    /// About how many bytes it takes up.
    std::size_t memory() const { return items_.size() * sizeof(item) + bytes_.size(); }

private:
    std::vector<item> items_;
    std::vector<std::uint8_t> bytes_;
    std::vector<std::uint32_t> setup_;
    std::uint16_t note_channels_ = 0;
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
    /// the end a song that loops starts again from its first event at once, after the notes still
    /// sounding are released (only those: a message sent at the seam would delay the first notes
    /// of the next pass on a synthesiser that delays messages); one that does not loop has the
    /// notes of every channel released and ends. However short a looping song is, no more than two
    /// passes begin in one call: the whole passes of a long `time` are skipped.
    void run(midi_sink& sink, std::chrono::nanoseconds time);
    /// Stops it at once: the notes are released and what has been rendered ahead is dropped, and no
    /// time passes for it. A song that has ended has stopped already.
    void stop(midi_sink& sink);
    /// Lowers it to nothing over `time` (counted in what `run` is given), then stops it. Another
    /// fade while one is under way changes nothing.
    void fade(std::chrono::nanoseconds time);
    /// Whether a fade is under way.
    bool fading() const { return fade_total_ > 0; }

private:
    /// Releases the notes of every channel.
    void release(midi_sink& sink);
    /// Releases the notes of the channels that have any sounding, or a hold pedal down.
    void release_sounding(midi_sink& sink);
    /// At a loop's seam: puts the controllers and pitch bend of the channels that strike notes
    /// back (reset all controllers, bend centred), and sends again what the file sets them up
    /// with after its start, as the first pass had them. System-exclusive messages are not sent
    /// again, and a volume or pan the file changes later but never sets before its first note
    /// stays as it was left.
    void restore(midi_sink& sink);
    /// Sends one item, noting what it starts and ends.
    void send(midi_sink& sink, const mt32_song::item& item);
    std::shared_ptr<const mt32_song> song_;
    bool loop_ = false;
    double volume_ = 1.0;
    std::uint64_t position_ = 0; ///< nanoseconds from the start of the pass it is in
    std::size_t next_ = 0;
    std::int64_t fade_total_ = 0, fade_left_ = 0; ///< nanoseconds
    std::bitset<128> held_[16];                   ///< the notes struck and not yet ended, by channel
    std::bitset<16> pedal_;                       ///< the channels whose hold pedal is down
};

/// The tune of a game's music on one MT-32 synthesiser, which keeps its own time by the audio that
/// is heard: `run` is told how much audio is rendered (by the audio side), so the music keeps its
/// tempo whatever the game's ticks do, and a stall of the game leaves no gap. A tune is sent a
/// little ahead (`look_ahead`) of what is heard, each message at its exact time on the synthesiser's
/// own clock. Every member may be called from any thread.
class mt32_music_player {
public:
    /// How far ahead of what is heard the synthesiser is kept.
    static constexpr std::chrono::milliseconds look_ahead{30};
    /// How long the synthesiser goes on after a tune ends of itself, for the notes that ring on.
    static constexpr std::chrono::seconds tail_time{3};

    explicit mt32_music_player(midi_sink& sink) : sink_(sink) {}
    /// Starts a tune, in the place of the one playing. Nothing is rendered here (the audio side
    /// does it, so that this never holds up the audio): what the song sends at its start is queued
    /// on the synthesiser, and the first `run_frames` brings it `look_ahead` ahead.
    void start(std::shared_ptr<const mt32_song> song, bool loop, double volume);
    /// Stops the tune at once (nothing, if none plays).
    void stop();
    /// Fades the tune out over `time` of audio, then stops it.
    void fade(std::chrono::nanoseconds time);
    /// Whether a tune is playing.
    bool playing() const;
    /// Audio of this long is rendered: the tune goes on by it.
    void run(std::chrono::nanoseconds time);
    /// Audio of this many frames at this rate is about to be pulled (the remainders of a frame are
    /// carried, so the time is exact over any number of calls): the tune goes on by their time, and
    /// by the time more it takes to bring the synthesiser `look_ahead` ahead of what is heard (as
    /// it is after a `start`), all under one lock.
    void run_frames(std::size_t frames, int rate);

private:
    /// `run`, with the lock held.
    void step(std::chrono::nanoseconds time);
    midi_sink& sink_;
    mutable std::mutex mutex_;
    mt32_tune tune_;
    std::int64_t tail_left_ = 0; ///< nanoseconds the synthesiser still plays on after a tune ended
    std::int64_t carry_ = 0;     ///< of `run_frames`: nanoseconds times the rate, not yet whole
    std::int64_t lead_ = 0;      ///< nanoseconds the synthesiser is ahead of what is heard (as `run_frames` keeps it)
};

/// The sound of an MT-32 that plays pack music: the synthesiser's own, with the music player
/// stepped by every piece of audio that is pulled, so that time is the audio's. It sends its
/// messages to the synthesiser without the delay a real MT-32's serial input adds (the music is
/// written in the file's own times).
class mt32_music_source final : public audio_source {
public:
    explicit mt32_music_source(std::shared_ptr<mt32_synth> synth);
    ~mt32_music_source() override;
    mt32_music_player& player() { return *player_; }
    void render(std::span<std::int16_t> frames, int sample_rate) override;

private:
    std::shared_ptr<mt32_synth> synth_;
    std::unique_ptr<mt32_music_player> player_;
};

/// What a game with no original sound driver (a pack's) puts in the place of one when the player
/// chooses the MT-32: it plays no effect itself, and says that it is the MT-32 and where a cue's
/// `mt32` source plays.
class mt32_music_driver final : public sound_driver {
public:
    explicit mt32_music_driver(std::shared_ptr<mt32_music_source> source)
        : source_(std::move(source)) {}
    void play(int, int) override {}
    void stop() override {}
    void tick() override {}
    std::string_view device() const override { return "mt32"; }
    mt32_music_player* mt32_music() override { return &source_->player(); }

private:
    std::shared_ptr<mt32_music_source> source_;
};

} // namespace starspeed::audio
