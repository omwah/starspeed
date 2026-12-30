#pragma once
/// @file
/// The named cues: every sound a game makes, addressed by a name, and the player that sends a name
/// to the sound driver in use, or plays it from a recording or a MIDI file. The format is
/// experimental.
#include "audio/mixer.h"
#include "audio/mt32_music.h"
#include "audio/sound_driver.h"
#include "core/bytes.h"
#include "core/error.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace starspeed::audio {

struct sample_clip;

/// What a cue is: a tune, a sound effect, a control (silencing and the like), or the background
/// sound of a place, which the screens shown choose (see `cue_map::bed_of`).
enum class cue_class { music, effect, control, ambience };

/// Play a cue through an original driver.
struct driver_source {
    std::string device = "any"; ///< `"adlib"`, `"mt32"`, or `"any"` for whichever is in use
    int effect = 0;             ///< the driver's effect number
    int argument = 0;           ///< what the driver is given with it
};

/// Play a cue from a recording: WAV, Ogg Vorbis, FLAC or MP3.
struct recording_source {
    std::string file;                          ///< a path among the game's files
    bool loop = false;                         ///< plays until stopped or replaced
    std::uint32_t loop_start_ms = 0;           ///< where a loop starts again
    std::optional<std::uint32_t> length_ticks; ///< how long the game counts it as playing, in ticks
};

/// Play a cue from a Standard MIDI File, on the game's SoundFont.
struct midi_source {
    std::string file;                          ///< a path among the game's files
    bool loop = false;                         ///< plays until stopped or replaced
    std::optional<std::uint32_t> length_ticks; ///< how long the game counts it as playing, in ticks
};

/// Play a cue from a Standard MIDI File on the emulated Roland MT-32, note for note, when that is
/// the sound device in use and its ROMs loaded; otherwise the next source is tried.
struct mt32_source {
    std::string file;                          ///< a path among the game's files
    bool loop = false;                         ///< plays from its start again at its end
    std::optional<std::uint32_t> length_ticks; ///< how long the game counts it as playing, in ticks
};

/// One way to play a cue.
using cue_source = std::variant<driver_source, recording_source, midi_source, mt32_source>;

/// A named sound.
struct cue {
    std::string name; ///< `<class>.<area>.<what>`: lower case, words joined by `_`
    cue_class kind = cue_class::effect; ///< by the name's first part, unless the file says
    std::vector<cue_source> sources;    ///< tried in order: the first that can play now is used
    int effect = 0;                     ///< the effect number of the first driver source (0: none)
    int argument = 0;                   ///< what the driver is given with it
    int priority = 1; ///< a recorded effect with every voice busy replaces one of a lower priority
    double volume = 1.0; ///< 0 to 1, times its bus's
    /// What a control cue does to a tune playing from a recording or MIDI.
    enum class follow { none, stop_music, fade_out };
    follow when_recorded = follow::none;
    bool closing = false; ///< the game waits for this tune to end
};

/// A game's cues, as its `cues.json` and the layers over it have them. The form is
/// `{"cues": {name: {"sources": [...], ...}}, "numbers": {"n": name}, "soundfont": path}`; see
/// docs/modding/experimental/sound.md. `numbers` says which cue an effect number means, for code
/// that has a number.
class cue_map {
public:
    /// Reads a game's own file, which is the whole list of its cues. Fails, with the cue named, on
    /// anything not of that form and on a number that names no cue. A looping MP3 is told of in
    /// `warnings`, if given.
    static core::result<cue_map> parse(std::string_view json_text,
                                       std::vector<std::string>* warnings = nullptr);

    /// Adds a layer over what is here: an entry replaces the cue of its name, with the lower one's
    /// sources after its own unless it says `"keep_lower": false`. An entry for a name that is not
    /// here, without `"new": true`, is left out and told of in `warnings` (naming `owner`, the cue
    /// and the nearest names there are), as is a looping MP3. Fails, changing nothing, on what is
    /// not of the form.
    core::result<void> add_layer(std::string_view owner, std::string_view json_text,
                                 std::vector<std::string>& warnings);

    /// Whether layers other than the game's own may be added (a pack's game): a game of an
    /// original's takes none yet.
    bool takes_layers() const { return takes_layers_; }
    /// Lets layers be added.
    void allow_layers() { takes_layers_ = true; }

    /// The cue of this name, or null.
    const cue* find(std::string_view name) const;
    /// The cue the effect number means, or null.
    const cue* by_number(int effect) const;
    /// The background sound of the screen of this name, as `"places"` says: the ambience cue's
    /// name, or empty where the screen is to be quiet. None where `"places"` does not name the
    /// screen, which then changes nothing (the screen under it says). An exact name is taken
    /// before a name ending in `.*`, which names every screen beginning as it does.
    std::optional<std::string_view> bed_of(std::string_view screen) const;
    /// Whether any screen has a say about the background sound.
    bool has_places() const { return !places_.empty(); }
    /// Every name, sorted.
    std::vector<std::string> names() const;
    /// Whether no file was read into it.
    bool empty() const { return cues_.empty(); }
    /// The SoundFont MIDI sources play on (empty: none).
    const std::string& soundfont() const { return soundfont_; }
    /// Whether any cue has a source that plays on the MT-32 (the device is then worth offering to
    /// the player, as the original games' drivers make it).
    bool has_mt32_music() const;
    /// Whether any cue has a source that plays with no sound device of the original games': a
    /// recording, or a MIDI file on the game's SoundFont.
    bool has_files() const;

private:
    std::map<std::string, cue, std::less<>> cues_;
    std::map<int, std::string> numbers_;
    std::map<std::string, std::string, std::less<>> places_; ///< screen to ambience cue (or none)
    std::string soundfont_;
    bool takes_layers_ = false;
};

/// Plays cues on a sound driver, and, given a mixer, from recordings and MIDI files, and, when the
/// driver has an MT-32 for it (`sound_driver::mt32_music`), tunes from MIDI files note for note on
/// the MT-32. A name the map
/// lacks plays nothing and is reported once. (The player does not own the map, the driver or the
/// mixer: they must outlive it.)
///
/// Without a mixer only driver sources play, as a game of an original's always has. With one, each
/// cue plays from its first source that can play now: a driver source for `any` device, or for the
/// one in use; a recording that can be read; a MIDI file when there is a SoundFont; an MT-32 source
/// when the driver has an MT-32 and the file can be read. Music plays one tune at a time, wherever
/// it plays; recorded effects share the mixer's voices by priority.
///
/// A tune on the MT-32 keeps its own time by the audio that is rendered (see `mt32_music_player`),
/// not by the game's ticks, so a stall of the game does not make it late. When the device in use
/// changes it stops with the old device, and the cue is chosen again the next time it is asked for,
/// not at once. An `mt32` source is played only by a device that has an MT-32 for it: a mod on an
/// original game never has one played, as the original drivers have none.
class cue_player {
public:
    /// Reads a file among the game's.
    using file_reader = std::function<core::result<core::byte_vector>(std::string_view)>;

    /// Makes a player of `map`'s cues on `driver` (both must outlive it).
    cue_player(const cue_map& map, sound_driver& driver);
    /// Stops what it plays in the mixer, which holds clips it owns.
    ~cue_player();
    cue_player(const cue_player&) = delete;
    cue_player& operator=(const cue_player&) = delete;

    /// How many bytes of decoded recordings are kept at most, unless they are playing.
    static constexpr std::size_t default_clip_budget = 128u * 1024u * 1024u;
    /// How many bytes of MIDI files made ready for the MT-32 are kept at most, unless they play.
    static constexpr std::size_t song_budget = 32u * 1024u * 1024u;
    /// The largest recording or MIDI file read, in bytes.
    static constexpr std::size_t largest_file = 256u * 1024u * 1024u;

    /// Sets how many bytes of decoded recordings are kept (for tests).
    void set_clip_budget(std::size_t bytes) { clip_budget_ = bytes; }
    /// How many bytes of decoded recordings are kept now.
    std::size_t clip_bytes() const;

    /// Lets recordings and MIDI play into `out`, reading their files with `read`. (Done once.)
    void play_recordings(mixer& out, file_reader read);
    /// Lets tunes of MIDI files play on the MT-32, reading their files with `read`. (Without a
    /// mixer too. The tunes keep their time by the audio rendered, not by `tick`.)
    void play_mt32(file_reader read);

    /// Whether tunes from recordings and MIDI files are decoded on a thread of their own (off at
    /// first), so that a long one does not hold the game up. `prepare` then only has the decoding
    /// begun, and a tune asked for before it is decoded starts at the `tick` that finds it done, a
    /// moment late; what played before it plays until then. `tune` tells of it at once either way,
    /// and closing tunes, whose end the game waits for, are decoded as they are asked for, so no
    /// answer of the player's depends on how long the decoding takes. For a game played in a
    /// window: a video, whose sound must come out the same each time, leaves it off.
    void decode_in_background(bool on) { background_ = on; }
    bool decodes_in_background() const { return background_; }

    /// Plays the cue of this name, a recording or a MIDI file rising over `fade_in` seconds (the
    /// driver's and the MT-32's start at once).
    void play(std::string_view name, double fade_in = 0);
    /// Whether the map has a cue of this name.
    bool has_cue(std::string_view name) const { return map_.find(name) != nullptr; }
    /// Plays the cue of this name and says which voice of the mixer it is, so that it can be
    /// stopped later (a looping effect is stopped by nothing else but a stop of everything). 0
    /// when no voice was started: the name has no cue, the cue plays from a driver, the effects
    /// are switched off or there is no room for it among the voices.
    voice_id play_voice(std::string_view name, double fade_in = 0);
    /// Fades the tune playing out over `seconds` (the MT-32's own tunes over one second).
    void fade_out_music(double seconds);
    /// The `music` cue asked for last, until something stops or fades it or the music's switch is
    /// turned (empty: none). It is told whether or not anything could be heard of it, so that who
    /// keeps a tune playing asks again only after something has ended it.
    std::string_view tune() const { return tune_; }
    /// Reads and decodes what `play` would play for this cue now (or has that begun: see
    /// `decode_in_background`), so that starting it later does not hold the game up. Nothing for a
    /// name with no cue or with the music switched off.
    void prepare(std::string_view name);
    /// Fades the voice `play_voice` returned out over `fade_seconds` (20 to 40 ms keeps it from
    /// clicking) and stops it; at once for 0 or less. A voice that has ended is left alone.
    void stop_voice(voice_id id, double fade_seconds);
    /// Whether the voice `play_voice` returned is still sounding.
    bool voice_playing(voice_id id) const;
    /// Plays what an effect number means in this game; a number with no name goes to the driver as
    /// it is.
    void play_number(int effect);
    /// Stops everything, the background sound too (the sound switched off).
    void stop();
    /// The background sound to be heard from now on (empty: none), to be said every tick. The same
    /// name again changes nothing while it plays; another one crosses over in a second. It plays
    /// from its own place in the mixer, with the effects' switch, and `control.stop` leaves it be.
    /// It is started again here if it was lost (the effects switched off and on, say). Without a
    /// mixer nothing is heard.
    void set_ambience(std::string_view name);
    /// The background sound asked for last (empty: none).
    std::string_view ambience() const { return ambience_; }
    /// One simulation tick: a tune decoded meanwhile starts if it is waited for, the driver steps,
    /// a tune on the MT-32 plays on by one tick, and the ticks of a closing tune from a recording
    /// or MIDI are counted.
    void tick();
    /// Whether the closing tune that was started has played to its end.
    bool closing_tune_done() const;
    /// The player's music and effects switches, for recordings and MIDI (the driver has its own).
    void set_enabled(bool music, bool effects);
    /// The cue that silences the driver's tunes, sent when a recorded tune takes over from one.
    /// Asking for it also stops a recorded tune, whether the map has it or not; one the map gives
    /// as a control cue with `"when_recorded": "fade_out"` fades the tune out over a second instead
    /// (from a recording or MIDI file, and on the MT-32).
    void set_music_off(std::string name) { music_off_ = std::move(name); }
    /// What asking for the music-off cue does to a tune from a recording, a MIDI file or on the
    /// MT-32 (stopped, or faded as the cue says), sending nothing to the driver: for the screens
    /// starting afresh (a game loaded, say), so that a tune of the screens left does not play on.
    /// Nothing where no music-off cue is set or the map has none.
    void silence_recorded_music() {
        if (!music_off_.empty() && map_.find(music_off_))
            stop_recordings_for(music_off_);
    }
    /// The cue that stops everything: asking for it also stops every recording, whether the map
    /// has it or not.
    void set_stop(std::string name) { stop_ = std::move(name); }
    /// Whom to tell of a name that has no cue (once a name).
    void on_unknown(std::function<void(std::string_view)> report) { report_ = std::move(report); }
    /// Whom to tell of a recording or MIDI file that cannot be played (once each), in words.
    void on_trouble(std::function<void(std::string_view)> report) { trouble_ = std::move(report); }
    const cue_map& map() const { return map_; }

private:
    /// Plays a cue from its first source that can play now; `voice`, if given, is the effect voice
    /// that started (0 if none did).
    void send(const cue& c, voice_id* voice = nullptr, double fade_in = 0);
    /// Plays a cue from one source; false if it cannot play now.
    bool start(const cue& c, const cue_source& source, voice_id* voice = nullptr,
               double fade_in = 0);
    /// A clip decoded, or why it could not be.
    struct decoded {
        std::shared_ptr<const sample_clip> clip;
        std::string trouble;
    };
    /// What decodes a file whose bytes are read already. It uses nothing that changes, so it may
    /// run on another thread for as long as the player lives.
    using decoding = std::function<decoded()>;
    /// Reads a recording's file; empty, and told of, if it cannot be read.
    decoding read_recording(const std::string& file);
    /// Reads a MIDI file (and the SoundFont, once); empty, and told of, if they cannot be read.
    decoding read_music(const std::string& file);
    /// The clip of a recording or MIDI source (the file decoded once), or null if it cannot be
    /// played. One being decoded in the background is waited for.
    std::shared_ptr<const sample_clip> clip_of(const cue_source& source);
    /// Whether `play` would start this cue without decoding anything. If not, its file is decoded:
    /// here, or in the background, where false says that it is not done yet.
    bool ready(const cue& c);
    /// Keeps what was decoded of a file, telling of one that could not be.
    std::shared_ptr<const sample_clip> take(const std::string& file, decoded made);
    /// Keeps the clip decoded in the background if it is done, and has the next begun. Returns
    /// whether one was done.
    bool collect_decoded();
    /// Stops the recordings a stop or silencing cue of this name stops.
    void stop_recordings_for(std::string_view name);
    /// Tells of a name with no cue, once.
    void tell(std::string_view what);
    /// Tells of a file that cannot be played, once.
    void trouble(const std::string& what);
    /// Plays a cue from an MT-32 source; false if the device has no MT-32 or the file cannot be
    /// played.
    bool start_on_mt32(const cue& c, const mt32_source& source);
    /// A MIDI file made ready for the MT-32 (once), or null if it cannot be.
    std::shared_ptr<const mt32_song> mt32_music_of(const std::string& file);
    /// Stops the tune on the MT-32, if one plays.
    void stop_mt32_tune();
    /// Fades the tune on the MT-32 out over a second, if one plays.
    void fade_mt32_tune();
    /// The player of tunes the tune on the MT-32 plays on, if the device is still the one it began
    /// on (a device that was changed has taken the tune with it).
    mt32_music_player* mt32_player();

    /// A file to be decoded in the background: one at a time, in the order asked for, so that a
    /// machine of few cores keeps the others for the game.
    struct job {
        std::string file;
        decoding work;               ///< (until it is begun)
        std::future<decoded> result; ///< (once it is begun)
    };
    /// Begins the first job, if it is not begun.
    void begin_job();
    /// A tune asked for that is not decoded yet.
    struct waiting_tune {
        std::string name;
        double fade_in = 0;
    };

    const cue_map& map_;
    sound_driver& driver_;
    mixer* mixer_ = nullptr;
    file_reader read_, mt32_read_;
    std::function<void(std::string_view)> report_, trouble_;
    std::set<std::string, std::less<>> told_;
    /// A recording or played MIDI file kept, and when it was last asked for.
    struct kept {
        std::shared_ptr<const sample_clip> clip; ///< (null: the file cannot be played)
        std::uint64_t used = 0;
    };
    /// The clip kept for a file, marked as used now; none if there is no entry.
    const kept* find_kept(std::string_view file);
    /// Keeps a clip, letting go of the least recently used ones that are not playing while the
    /// clips kept are more than the budget.
    std::shared_ptr<const sample_clip> keep(const std::string& file,
                                            std::shared_ptr<const sample_clip> clip);
    std::map<std::string, kept, std::less<>> clips_;
    /// A MIDI file made ready for the MT-32 and kept (null: the file cannot be played).
    std::map<std::string, std::shared_ptr<const mt32_song>, std::less<>> songs_;
    mt32_music_player* tune_player_ = nullptr; ///< where the last tune on the MT-32 was started
    bool music_on_ = true;                     ///< the player's music switch
    std::uint64_t uses_ = 0;
    std::size_t clip_budget_ = default_clip_budget;
    std::optional<core::byte_vector> soundfont_; ///< read when first wanted (empty: none)
    std::string music_off_, stop_;
    std::string tune_;        ///< the tune asked for last, and not ended since
    std::string ambience_;    ///< the background sound asked for last
    bool effects_on_ = true; ///< the effects' switch, which the background sound follows
    bool driver_tune_ = false;                  ///< the last tune went to the driver
    std::optional<std::uint32_t> closing_left_; ///< ticks left of a closing tune from a recording
    bool background_ = false;                   ///< tunes are decoded in the background
    std::optional<waiting_tune> waiting_;       ///< the tune to start once it is decoded
    std::deque<job> jobs_; ///< (last, so that the one under way is waited for before the rest goes)
};

} // namespace starspeed::audio
