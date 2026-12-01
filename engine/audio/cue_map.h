#pragma once
/// @file
/// The named cues: every sound a game makes, addressed by a name, and the player that sends a name
/// to the sound driver in use. The format is not settled.
#include "audio/sound_driver.h"
#include "core/error.h"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::audio {

/// What a cue is: a tune, a sound effect, or a control (silencing and the like).
enum class cue_class { music, effect, control };

/// A named sound.
struct cue {
    std::string name; ///< `<class>.<area>.<what>`: lower case, words joined by `_`
    cue_class kind = cue_class::effect; ///< by the name's first part, unless the file says
    int effect = 0;                     ///< the sound driver's effect number that plays it
    int argument = 0;                   ///< what the driver is given with it
};

/// A game's cues, as its `cues.json` has them: `{"cues": {name: {"sources": [{"driver": "any",
/// "effect": n}]}}, "numbers": {"n": name}}`. `numbers` says which cue an effect number means, for
/// code that has a number.
class cue_map {
public:
    /// Reads a file. Fails, with the cue named, on anything that is not of that form (recordings
    /// and sources for one device are not read yet) and on a number that names no cue.
    static core::result<cue_map> parse(std::string_view json_text);

    /// The cue of this name, or null.
    const cue* find(std::string_view name) const;
    /// The cue the effect number means, or null.
    const cue* by_number(int effect) const;
    /// Every name, sorted.
    std::vector<std::string> names() const;
    /// Whether no file was read into it.
    bool empty() const { return cues_.empty(); }

private:
    std::map<std::string, cue, std::less<>> cues_;
    std::map<int, std::string> numbers_;
};

/// Plays cues on a sound driver. A name the map lacks plays nothing and is reported once. (The
/// player does not own the map or the driver: both must outlive it.)
class cue_player {
public:
    cue_player(const cue_map& map, sound_driver& driver) : map_(map), driver_(driver) {}

    /// Plays the cue of this name.
    void play(std::string_view name);
    /// Plays what an effect number means in this game; a number with no name goes to the driver as
    /// it is.
    void play_number(int effect);
    /// Stops everything.
    void stop() { driver_.stop(); }
    /// Whether the closing tune that was started has played to its end.
    bool closing_tune_done() const { return driver_.closing_tune_done(); }
    /// Whom to tell of a name that has no cue (once a name).
    void on_unknown(std::function<void(std::string_view)> report) { report_ = std::move(report); }
    const cue_map& map() const { return map_; }

private:
    void send(const cue& c) { driver_.play(c.effect, c.argument); }

    const cue_map& map_;
    sound_driver& driver_;
    std::function<void(std::string_view)> report_;
    std::set<std::string, std::less<>> unknown_;
};

} // namespace starspeed::audio
