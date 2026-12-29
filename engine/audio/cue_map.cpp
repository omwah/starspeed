#include "audio/cue_map.h"

#include "audio/midi_render.h"
#include "audio/mixer.h"
#include "formats/modern/audio_read.h"
#include "formats/modern/midi_read.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace starspeed::audio {

namespace {

using nlohmann::json;

/// Throws unless `entry` is an object with no field but these.
void only(const json& entry, const std::string& what,
          std::initializer_list<std::string_view> fields) {
    if (!entry.is_object())
        throw std::runtime_error(what + " must be an object");
    for (const auto& [key, value] : entry.items())
        if (std::find(fields.begin(), fields.end(), key) == fields.end())
            throw std::runtime_error(what + ": the field \"" + key + "\" is not read");
}

/// `<class>.<area>.<what>`, or `<class>.<what>`: at least two parts of lower-case letters, digits
/// and `_`.
cue_class class_of(const std::string& name) {
    const auto dot = name.find('.');
    const bool parts =
        dot != std::string::npos && name.back() != '.' && name.find("..") == std::string::npos &&
        std::all_of(name.begin(), name.end(), [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        });
    const auto first = std::string_view(name).substr(0, parts ? dot : 0);
    if (first == "music")
        return cue_class::music;
    if (first == "effect")
        return cue_class::effect;
    if (first == "control")
        return cue_class::control;
    if (first == "ambience")
        return cue_class::ambience;
    throw std::runtime_error("\"" + name +
                             "\" is no cue's name: it must be music, effect, control or ambience, "
                             "a dot, and lower-case words");
}

/// The file's extension, in lower case, with its dot.
std::string extension_of(const std::string& file) {
    const auto dot = file.rfind('.');
    if (dot == std::string::npos || file.find('/', dot) != std::string::npos)
        return {};
    std::string out = file.substr(dot);
    for (auto& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

/// A path among the game's files: relative, not climbing out.
std::string path_of(const json& value, const std::string& what) {
    if (!value.is_string() || value.get<std::string>().empty())
        throw std::runtime_error(what + " must be a path among the game's files");
    const auto path = value.get<std::string>();
    if (path.front() == '/' || path.front() == '\\' || path.find(':') != std::string::npos ||
        path == ".." || path.starts_with("../") || path.find("/../") != std::string::npos ||
        path.ends_with("/.."))
        throw std::runtime_error(what + ": \"" + path + "\" must be a path among the game's files");
    return path;
}

/// A whole number from 0 to `most`.
std::uint32_t whole(const json& value, const std::string& what, std::uint32_t most) {
    if (!value.is_number_integer() || value.get<long long>() < 0 ||
        value.get<long long>() > static_cast<long long>(most))
        throw std::runtime_error(what + " must be a number from 0 to " + std::to_string(most));
    return static_cast<std::uint32_t>(value.get<long long>());
}

/// true or false.
bool flag(const json& value, const std::string& what) {
    if (!value.is_boolean())
        throw std::runtime_error(what + " must be true or false");
    return value.get<bool>();
}

/// One of a cue's sources; a looping MP3 is told of in `warnings`, if given.
cue_source read_source(const std::string& name, const json& source,
                       std::vector<std::string>* warnings) {
    if (!source.is_object())
        throw std::runtime_error(name + ": a source must be an object");
    const int kinds = static_cast<int>(source.contains("driver")) +
                      static_cast<int>(source.contains("recording")) +
                      static_cast<int>(source.contains("midi")) +
                      static_cast<int>(source.contains("mt32"));
    if (kinds != 1)
        throw std::runtime_error(
            name + ": a source must give one of \"driver\", \"recording\", \"midi\" or \"mt32\"");
    const auto ticks = [&](std::optional<std::uint32_t>& into) {
        if (source.contains("length_ticks"))
            into = whole(source.at("length_ticks"), name + ": \"length_ticks\"", 70u * 60u * 60u);
    };
    if (source.contains("driver")) {
        only(source, name, {"driver", "effect", "argument"});
        driver_source d;
        const auto& device = source.at("driver");
        if (device != "any" && device != "adlib" && device != "mt32")
            throw std::runtime_error(
                name + ": the source's \"driver\" must be \"any\", \"adlib\" or \"mt32\"");
        d.device = device.get<std::string>();
        if (!source.contains("effect"))
            throw std::runtime_error(name + ": the source needs an \"effect\"");
        d.effect = static_cast<int>(whole(source.at("effect"), name + ": \"effect\"", 255));
        if (source.contains("argument"))
            d.argument =
                static_cast<int>(whole(source.at("argument"), name + ": \"argument\"", 255));
        return d;
    }
    if (source.contains("recording")) {
        only(source, name, {"recording", "loop", "loop_start_ms", "length_ticks"});
        recording_source r;
        r.file = path_of(source.at("recording"), name + ": \"recording\"");
        const auto kind = extension_of(r.file);
        if (kind != ".wav" && kind != ".ogg" && kind != ".flac" && kind != ".mp3")
            throw std::runtime_error(
                name + ": \"" + r.file +
                "\" is not a recording the game reads (WAV, OGG, FLAC or MP3)");
        if (source.contains("loop"))
            r.loop = flag(source.at("loop"), name + ": \"loop\"");
        if (source.contains("loop_start_ms"))
            r.loop_start_ms =
                whole(source.at("loop_start_ms"), name + ": \"loop_start_ms\"", 10u * 60u * 1000u);
        ticks(r.length_ticks);
        if (r.loop && kind == ".mp3" && warnings)
            warnings->push_back(
                name + ": \"" + r.file +
                "\" loops, and an MP3 cannot loop without a gap; OGG, FLAC or WAV can");
        return r;
    }
    if (source.contains("mt32")) {
        only(source, name, {"mt32", "loop", "length_ticks"});
        mt32_source t;
        t.file = path_of(source.at("mt32"), name + ": \"mt32\"");
        if (const auto kind = extension_of(t.file); kind != ".mid" && kind != ".midi")
            throw std::runtime_error(name + ": \"" + t.file + "\" is not a MIDI file (.mid)");
        if (source.contains("loop"))
            t.loop = flag(source.at("loop"), name + ": \"loop\"");
        ticks(t.length_ticks);
        return t;
    }
    only(source, name, {"midi", "loop", "length_ticks"});
    midi_source m;
    m.file = path_of(source.at("midi"), name + ": \"midi\"");
    if (const auto kind = extension_of(m.file); kind != ".mid" && kind != ".midi")
        throw std::runtime_error(name + ": \"" + m.file + "\" is not a MIDI file (.mid)");
    if (source.contains("loop"))
        m.loop = flag(source.at("loop"), name + ": \"loop\"");
    ticks(m.length_ticks);
    return m;
}

/// An entry as a file gives it, before it is put over a lower one.
struct entry_read {
    cue c;
    bool is_new = false;
    bool keep_lower = true;
};

/// A cue's entry; `layer` says whether it is in a layer over another file (which may say `new` and
/// `keep_lower`).
entry_read read_cue(const std::string& name, const json& entry, bool layer,
                    std::vector<std::string>* warnings) {
    entry_read out;
    cue& c = out.c;
    c.name = name;
    c.kind = class_of(name);
    if (layer)
        only(entry, name,
             {"class", "sources", "priority", "volume", "when_recorded", "closing", "new",
              "keep_lower"});
    else
        only(entry, name, {"class", "sources", "priority", "volume", "when_recorded", "closing"});
    if (entry.contains("class")) {
        const auto& given = entry.at("class");
        if (given == "music")
            c.kind = cue_class::music;
        else if (given == "effect")
            c.kind = cue_class::effect;
        else if (given == "control")
            c.kind = cue_class::control;
        else if (given == "ambience")
            c.kind = cue_class::ambience;
        else
            throw std::runtime_error(name + ": there is no such class");
    }
    if (!entry.contains("sources") || !entry.at("sources").is_array() ||
        entry.at("sources").empty())
        throw std::runtime_error(name + " needs \"sources\", a list of at least one source");
    for (const auto& source : entry.at("sources"))
        c.sources.push_back(read_source(name, source, warnings));
    if (entry.contains("priority"))
        c.priority = static_cast<int>(whole(entry.at("priority"), name + ": \"priority\"", 100));
    if (entry.contains("volume")) {
        const auto& v = entry.at("volume");
        if (!v.is_number() || v.get<double>() < 0 || v.get<double>() > 1)
            throw std::runtime_error(name + ": \"volume\" must be a number from 0 to 1");
        c.volume = v.get<double>();
    }
    if (entry.contains("when_recorded")) {
        const auto& w = entry.at("when_recorded");
        if (w == "none")
            c.when_recorded = cue::follow::none;
        else if (w == "stop_music")
            c.when_recorded = cue::follow::stop_music;
        else if (w == "fade_out")
            c.when_recorded = cue::follow::fade_out;
        else
            throw std::runtime_error(
                name + ": \"when_recorded\" must be \"none\", \"stop_music\" or \"fade_out\"");
    }
    if (entry.contains("closing"))
        c.closing = flag(entry.at("closing"), name + ": \"closing\"");
    if (entry.contains("new"))
        out.is_new = flag(entry.at("new"), name + ": \"new\"");
    if (entry.contains("keep_lower"))
        out.keep_lower = flag(entry.at("keep_lower"), name + ": \"keep_lower\"");
    return out;
}

/// Sets what follows from a cue's sources, and checks what must hold of all of them.
void settle(cue& c) {
    c.effect = 0, c.argument = 0;
    if (c.kind == cue_class::effect)
        for (const auto& source : c.sources)
            if (std::holds_alternative<mt32_source>(source))
                throw std::runtime_error(
                    c.name + ": a source of \"mt32\" plays a tune, and this cue is an effect");
    if (c.kind == cue_class::ambience)
        for (const auto& source : c.sources)
            if (const auto* r = std::get_if<recording_source>(&source); !r || !r->loop)
                throw std::runtime_error(
                    c.name + ": this is a background sound, so each of its sources must be a "
                             "recording that loops, for example {\"recording\": "
                             "\"audio/hall.flac\", \"loop\": true}.");
    for (const auto& source : c.sources)
        if (const auto* d = std::get_if<driver_source>(&source)) {
            c.effect = d->effect, c.argument = d->argument;
            break;
        }
    if (c.closing)
        for (const auto& source : c.sources) {
            const bool counted = std::visit(
                [](const auto& s) -> bool {
                    if constexpr (std::is_same_v<std::decay_t<decltype(s)>, driver_source>)
                        return true;
                    else
                        return s.length_ticks.has_value();
                },
                source);
            if (!counted)
                throw std::runtime_error(
                    c.name + ": the game waits for this tune, so each recording and MIDI "
                             "source needs \"length_ticks\"");
        }
}

/// A screen's name as `"places"` may give it: lower-case letters, digits, `_` and dots between
/// them, or such a name followed by `.*`.
bool is_screen_name(std::string_view name) {
    if (name.ends_with(".*"))
        name.remove_suffix(2);
    return !name.empty() && name.front() != '.' && name.back() != '.' &&
           name.find("..") == std::string_view::npos &&
           std::all_of(name.begin(), name.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
           });
}

/// Reads `"places"` over those already in `into`.
void read_places(const json& parsed, std::map<std::string, std::string, std::less<>>& into) {
    if (!parsed.contains("places"))
        return;
    const auto& places = parsed.at("places");
    if (!places.is_object())
        throw std::runtime_error("\"places\" must be an object that gives screens their "
                                 "background sounds, for example {\"cockpit\": "
                                 "\"ambience.cabin\"}.");
    for (const auto& [screen, value] : places.items()) {
        if (!is_screen_name(screen))
            throw std::runtime_error("\"places\": \"" + screen +
                                     "\" is not a screen's name. A screen's name is lower-case "
                                     "words with dots between them, for example \"cockpit\" or "
                                     "\"room.hall\", and may end in \".*\", for example "
                                     "\"scene3d.*\".");
        if (!value.is_null() &&
            (!value.is_string() || value.get_ref<const std::string&>().empty()))
            throw std::runtime_error("\"places\": \"" + screen +
                                     "\" must be the name of an ambience cue, for example "
                                     "\"ambience.cabin\", or null for a screen that is quiet.");
        into.insert_or_assign(screen, value.is_null() ? std::string() : value.get<std::string>());
    }
}

/// Throws unless every place names a background sound there is, or none.
void check_places(const std::map<std::string, std::string, std::less<>>& places,
                  const std::map<std::string, cue, std::less<>>& cues) {
    for (const auto& [screen, name] : places) {
        if (name.empty())
            continue;
        const auto at = cues.find(name);
        if (at == cues.end() || at->second.kind != cue_class::ambience)
            throw std::runtime_error("\"places\": \"" + screen + "\" names \"" + name +
                                     "\", which is not an ambience cue of \"cues\". Give a cue "
                                     "whose name begins with \"ambience.\", or null for a screen "
                                     "that is quiet.");
    }
}

/// How many single-letter changes make `a` into `b`.
std::size_t name_distance(std::string_view a, std::string_view b) {
    std::vector<std::size_t> row(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j)
        row[j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        std::size_t diagonal = row[0];
        row[0] = i;
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t above = row[j];
            row[j] =
                std::min({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] != b[j - 1] ? 1u : 0u)});
            diagonal = above;
        }
    }
    return row[b.size()];
}

} // namespace

core::result<cue_map> cue_map::parse(std::string_view json_text,
                                     std::vector<std::string>* warnings) {
    try {
        const json parsed = json::parse(json_text);
        only(parsed, "the file", {"cues", "numbers", "soundfont", "places"});
        cue_map out;
        if (!parsed.contains("cues") || !parsed.at("cues").is_object())
            throw std::runtime_error("the file needs \"cues\", an object");
        for (const auto& [name, entry] : parsed.at("cues").items()) {
            auto read = read_cue(name, entry, false, warnings);
            settle(read.c);
            out.cues_.emplace(name, std::move(read.c));
        }
        read_places(parsed, out.places_);
        check_places(out.places_, out.cues_);
        if (parsed.contains("soundfont"))
            out.soundfont_ = path_of(parsed.at("soundfont"), "\"soundfont\"");
        if (parsed.contains("numbers")) {
            if (!parsed.at("numbers").is_object())
                throw std::runtime_error("\"numbers\" must be an object");
            for (const auto& [key, value] : parsed.at("numbers").items()) {
                int n = -1;
                const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), n);
                if (error != std::errc{} || end != key.data() + key.size() || n < 0 || n > 255)
                    throw std::runtime_error("\"" + key + "\" is no effect number");
                if (!value.is_string() || !out.find(value.get<std::string>()))
                    throw std::runtime_error("number " + key + " names no cue");
                out.numbers_[n] = value.get<std::string>();
            }
        }
        return out;
    } catch (const std::exception& e) {
        return core::fail(core::errc::invalid, e.what());
    }
}

core::result<void> cue_map::add_layer(std::string_view owner, std::string_view json_text,
                                      std::vector<std::string>& warnings) {
    const std::string who =
        owner.empty() ? std::string("cues.json") : std::string(owner) + ": cues.json";
    try {
        const json parsed = json::parse(json_text);
        only(parsed, "the file", {"cues", "numbers", "soundfont", "places"});
        if (!parsed.contains("cues") || !parsed.at("cues").is_object())
            throw std::runtime_error("the file needs \"cues\", an object");
        cue_map out = *this;
        std::vector<std::string> told;
        for (const auto& [name, entry] : parsed.at("cues").items()) {
            auto read = read_cue(name, entry, true, &told);
            const auto lower = out.cues_.find(name);
            if (lower == out.cues_.end() && !read.is_new) {
                std::vector<std::pair<std::size_t, std::string>> near;
                for (const auto& [known, c] : out.cues_)
                    near.emplace_back(name_distance(name, known), known);
                std::sort(near.begin(), near.end());
                std::string nearest;
                for (std::size_t i = 0; i < near.size() && i < 3; ++i)
                    nearest += (i ? ", " : "") + near[i].second;
                told.push_back(
                    name + ": the game has no cue of this name, so it never plays" +
                    (nearest.empty() ? std::string() : " (the nearest: " + nearest + ")") +
                    "; say \"new\": true to add one");
                continue;
            }
            if (lower != out.cues_.end()) {
                // (What the entry does not name, it keeps of the lower cue.)
                const cue& under = lower->second;
                if (!entry.contains("class"))
                    read.c.kind = under.kind;
                if (!entry.contains("priority"))
                    read.c.priority = under.priority;
                if (!entry.contains("volume"))
                    read.c.volume = under.volume;
                if (!entry.contains("when_recorded"))
                    read.c.when_recorded = under.when_recorded;
                if (!entry.contains("closing"))
                    read.c.closing = under.closing;
                if (read.keep_lower)
                    read.c.sources.insert(read.c.sources.end(), under.sources.begin(),
                                          under.sources.end());
            }
            settle(read.c);
            out.cues_.insert_or_assign(name, std::move(read.c));
        }
        read_places(parsed, out.places_);
        check_places(out.places_, out.cues_);
        if (parsed.contains("soundfont"))
            out.soundfont_ = path_of(parsed.at("soundfont"), "\"soundfont\"");
        if (parsed.contains("numbers")) {
            if (!parsed.at("numbers").is_object())
                throw std::runtime_error("\"numbers\" must be an object");
            for (const auto& [key, value] : parsed.at("numbers").items()) {
                int n = -1;
                const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), n);
                if (error != std::errc{} || end != key.data() + key.size() || n < 0 || n > 255)
                    throw std::runtime_error("\"" + key + "\" is no effect number");
                if (!value.is_string() || !out.find(value.get<std::string>()))
                    throw std::runtime_error("number " + key + " names no cue");
                out.numbers_[n] = value.get<std::string>();
            }
        }
        *this = std::move(out);
        for (const auto& line : told)
            warnings.push_back(who + ": " + line);
        return {};
    } catch (const std::exception& e) {
        return core::fail(core::errc::invalid, who + ": " + e.what());
    }
}

bool cue_map::has_mt32_music() const {
    for (const auto& [name, c] : cues_)
        for (const auto& source : c.sources)
            if (std::holds_alternative<mt32_source>(source))
                return true;
    return false;
}

const cue* cue_map::find(std::string_view name) const {
    const auto at = cues_.find(name);
    return at == cues_.end() ? nullptr : &at->second;
}

const cue* cue_map::by_number(int effect) const {
    const auto at = numbers_.find(effect);
    return at == numbers_.end() ? nullptr : find(at->second);
}

std::optional<std::string_view> cue_map::bed_of(std::string_view screen) const {
    if (const auto at = places_.find(screen); at != places_.end())
        return at->second;
    for (auto dot = screen.rfind('.'); dot != std::string_view::npos && dot > 0;
         dot = screen.rfind('.', dot - 1))
        if (const auto at = places_.find(std::string(screen.substr(0, dot)) + ".*");
            at != places_.end())
            return at->second;
    return std::nullopt;
}

std::vector<std::string> cue_map::names() const {
    std::vector<std::string> out;
    for (const auto& [name, c] : cues_)
        out.push_back(name);
    return out;
}

cue_player::cue_player(const cue_map& map, sound_driver& driver) : map_(map), driver_(driver) {}

cue_player::~cue_player() {
    if (mixer_) {
        mixer_->stop_all(); // (so that it holds no clip of ours)
        mixer_->stop_ambience(0);
    }
}

void cue_player::play_recordings(mixer& out, file_reader read) {
    mixer_ = &out;
    read_ = std::move(read);
}

void cue_player::tell(std::string_view what) {
    if (told_.insert(std::string(what)).second && report_)
        report_(what);
}

void cue_player::trouble(const std::string& what) {
    if (told_.insert("\n" + what).second && trouble_)
        trouble_(what);
}

void cue_player::play_mt32(file_reader read) {
    mt32_read_ = std::move(read);
}

mt32_music_player* cue_player::mt32_player() {
    return tune_player_ && driver_.mt32_music() == tune_player_ ? tune_player_ : nullptr;
}

void cue_player::stop_mt32_tune() {
    if (auto* player = mt32_player())
        player->stop();
    tune_player_ = nullptr; // (a device that was changed has taken its tune with it)
}

void cue_player::fade_mt32_tune() {
    if (auto* player = mt32_player())
        player->fade(std::chrono::seconds(1));
}

void cue_player::stop_recordings_for(std::string_view name) {
    if (!stop_.empty() && name == stop_) {
        stop_mt32_tune();
        if (mixer_)
            mixer_->stop_all();
        closing_left_.reset();
        waiting_.reset();
        tune_.clear();
    } else if (!music_off_.empty() && name == music_off_) {
        // (A music-off cue that says to fade fades the tune over a second, on the MT-32 as from a
        // recording or MIDI file; any other cuts it at once.)
        const auto* off = map_.find(music_off_);
        if (off && off->kind == cue_class::control && off->when_recorded == cue::follow::fade_out) {
            fade_mt32_tune();
            if (mixer_)
                mixer_->fade_music(1.0);
        } else {
            stop_mt32_tune();
            if (mixer_)
                mixer_->stop_music();
        }
        closing_left_.reset();
        waiting_.reset();
        tune_.clear();
    }
}

void cue_player::play(std::string_view name, double fade_in) {
    stop_recordings_for(name);
    if (const auto* c = map_.find(name))
        send(*c, nullptr, fade_in);
    else
        tell(name);
}

void cue_player::play_number(int effect) {
    if (const auto* c = map_.by_number(effect)) {
        stop_recordings_for(c->name);
        send(*c);
    } else
        driver_.play(effect);
}

void cue_player::fade_out_music(double seconds) {
    fade_mt32_tune();
    if (mixer_)
        mixer_->fade_music(seconds);
    closing_left_.reset();
    waiting_.reset();
    tune_.clear();
}

void cue_player::prepare(std::string_view name) {
    if (const auto* const c = map_.find(name); c && music_on_)
        ready(*c);
}

bool cue_player::ready(const cue& c) {
    for (const auto& source : c.sources) {
        if (const auto* t = std::get_if<mt32_source>(&source)) {
            if (driver_.mt32_music() && mt32_read_ && mt32_music_of(t->file))
                return true;
            continue;
        }
        if (const auto* d = std::get_if<driver_source>(&source)) {
            if (d->device == "any" || d->device == driver_.device())
                return true; // (the driver has its tunes already)
            continue;
        }
        if (!mixer_)
            continue;
        const auto* const r = std::get_if<recording_source>(&source);
        const std::string& file = r ? r->file : std::get<midi_source>(source).file;
        if (!background_) {
            if (clip_of(source))
                return true;
            continue;
        }
        if (const auto* k = find_kept(file)) {
            if (k->clip)
                return true;
            continue; // (it cannot be played: the next source is)
        }
        if (std::any_of(jobs_.begin(), jobs_.end(), [&](const job& j) { return j.file == file; }))
            return false;
        // (The file is read here, as every other of the game's is; only the decoding is long.)
        if (auto work = r ? read_recording(file) : read_music(file)) {
            jobs_.push_back({file, std::move(work), {}});
            begin_job();
            return false;
        }
        keep(file, nullptr);
    }
    return true; // (nothing to wait for: no source can play)
}

void cue_player::begin_job() {
    if (jobs_.empty() || jobs_.front().result.valid())
        return;
    auto& first = jobs_.front();
    first.result = std::async(std::launch::async, [work = std::move(first.work)]() -> decoded {
        try {
            return work();
        } catch (const std::exception& e) {
            return {nullptr, e.what()};
        }
    });
}

bool cue_player::collect_decoded() {
    if (jobs_.empty() ||
        jobs_.front().result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;
    auto done = std::move(jobs_.front());
    jobs_.pop_front();
    begin_job();
    take(done.file, done.result.get());
    return true;
}

voice_id cue_player::play_voice(std::string_view name, double fade_in) {
    stop_recordings_for(name);
    voice_id voice = 0;
    if (const auto* c = map_.find(name))
        send(*c, &voice, fade_in);
    else
        tell(name);
    return voice;
}

void cue_player::stop_voice(voice_id id, double fade_seconds) {
    if (mixer_ && id != 0)
        mixer_->stop_effect(id, fade_seconds);
}

bool cue_player::voice_playing(voice_id id) const {
    return mixer_ && mixer_->effect_playing(id);
}

void cue_player::set_ambience(std::string_view name) {
    if (!mixer_)
        return;
    if (name == ambience_ && (name.empty() || mixer_->ambience_playing()))
        return;
    constexpr double cross_seconds = 1.0;
    if (name != ambience_) {
        mixer_->stop_ambience(cross_seconds);
        ambience_ = name;
    }
    if (!effects_on_)
        return; // (nothing is read for it: it starts as it is next said with the effects on)
    const auto* const c = name.empty() ? nullptr : map_.find(name);
    if (!c || c->kind != cue_class::ambience)
        return;
    for (const auto& source : c->sources) {
        const auto* const r = std::get_if<recording_source>(&source);
        if (!r)
            continue;
        auto clip = clip_of(source);
        if (!clip || clip->frames() == 0)
            continue;
        voice_settings how;
        how.volume = c->volume;
        how.loop = true;
        const auto start = static_cast<std::size_t>(static_cast<std::uint64_t>(r->loop_start_ms) *
                                                    static_cast<std::uint64_t>(clip->rate) / 1000u);
        how.loop_start = start < clip->frames() ? start : 0;
        how.fade_in = cross_seconds;
        mixer_->play_ambience(std::move(clip), how);
        return;
    }
}

void cue_player::send(const cue& c, voice_id* voice, double fade_in) {
    if (c.kind == cue_class::ambience) {
        trouble(c.name + ": this is a background sound, which only \"places\" in cues.json plays, "
                         "so a request for it by name plays nothing.");
        return;
    }
    if (c.kind == cue_class::music) {
        tune_ = c.name;
        waiting_.reset();
        if (background_ && !c.closing && !ready(c)) {
            waiting_ = {c.name, fade_in}; // (`tick` starts it)
            closing_left_.reset();
            return;
        }
    }
    for (const auto& source : c.sources)
        if (start(c, source, voice, fade_in))
            return;
}

bool cue_player::start(const cue& c, const cue_source& source, voice_id* voice, double fade_in) {
    if (const auto* d = std::get_if<driver_source>(&source)) {
        if (d->device != "any" && d->device != driver_.device())
            return false;
        if (c.kind == cue_class::music)
            stop_mt32_tune();
        if (c.kind == cue_class::control && c.when_recorded != cue::follow::none)
            waiting_.reset();
        if (c.kind == cue_class::control && c.when_recorded == cue::follow::stop_music)
            stop_mt32_tune();
        if (c.kind == cue_class::control && c.when_recorded == cue::follow::fade_out)
            fade_mt32_tune();
        if (mixer_ && c.kind == cue_class::music)
            mixer_->stop_music(), driver_tune_ = true;
        if (mixer_ && c.kind == cue_class::control && c.when_recorded == cue::follow::stop_music)
            mixer_->stop_music();
        if (mixer_ && c.kind == cue_class::control && c.when_recorded == cue::follow::fade_out)
            mixer_->fade_music(1.0);
        if (c.kind == cue_class::music)
            closing_left_.reset();
        driver_.play(d->effect, d->argument);
        return true;
    }
    if (const auto* t = std::get_if<mt32_source>(&source))
        return start_on_mt32(c, *t);
    if (!mixer_)
        return false;
    std::shared_ptr<const sample_clip> clip;
    voice_settings how;
    how.volume = c.volume;
    how.priority = c.priority;
    how.fade_in = fade_in;
    std::optional<std::uint32_t> length;
    clip = clip_of(source);
    if (!clip)
        return false;
    if (const auto* r = std::get_if<recording_source>(&source)) {
        how.loop = r->loop;
        how.loop_start = static_cast<std::size_t>(static_cast<std::uint64_t>(r->loop_start_ms) *
                                                  static_cast<std::uint64_t>(clip->rate) / 1000u);
        if (how.loop && how.loop_start >= clip->frames()) {
            // (Only the decoded file says how long it is, so this is told of when it first plays.)
            trouble(c.name + ": \"loop_start_ms\" is past the end of " + r->file +
                    ", so it loops from its start");
            how.loop_start = 0;
        }
        length = r->length_ticks;
    } else {
        const auto& m = std::get<midi_source>(source);
        how.loop = m.loop;
        length = m.length_ticks;
    }
    if (c.kind == cue_class::effect) {
        const auto id = mixer_->play_effect_voice(std::move(clip), how);
        if (voice)
            *voice = id;
        return true;
    }
    // A tune (or a control given a recording, which plays as one).
    waiting_.reset();
    if (driver_tune_ && !music_off_.empty())
        if (const auto* off = map_.find(music_off_))
            for (const auto& s : off->sources)
                if (const auto* d = std::get_if<driver_source>(&s);
                    d && (d->device == "any" || d->device == driver_.device())) {
                    driver_.play(d->effect, d->argument);
                    break;
                }
    driver_tune_ = false;
    // (A control cue that fades the tunes out fades the one on the MT-32 too, whatever it plays.)
    if (c.kind == cue_class::control && c.when_recorded == cue::follow::fade_out)
        fade_mt32_tune();
    else
        stop_mt32_tune();
    mixer_->play_music(std::move(clip), how);
    closing_left_.reset();
    if (c.closing && length)
        closing_left_ = *length;
    return true;
}

const cue_player::kept* cue_player::find_kept(std::string_view file) {
    const auto at = clips_.find(file);
    if (at == clips_.end())
        return nullptr;
    at->second.used = ++uses_;
    return &at->second;
}

std::size_t cue_player::clip_bytes() const {
    std::size_t total = 0;
    for (const auto& [file, k] : clips_)
        if (k.clip)
            total += k.clip->samples.size() * sizeof(std::int16_t);
    return total;
}

std::shared_ptr<const sample_clip> cue_player::keep(const std::string& file,
                                                    std::shared_ptr<const sample_clip> clip) {
    clips_[file] = {clip, ++uses_};
    while (clip_bytes() > clip_budget_) {
        // (A clip the mixer holds is playing: the mixer's copy and ours make two.)
        auto oldest = clips_.end();
        for (auto at = clips_.begin(); at != clips_.end(); ++at)
            if (at->second.clip && at->first != file && at->second.clip.use_count() == 1 &&
                (oldest == clips_.end() || at->second.used < oldest->second.used))
                oldest = at;
        if (oldest == clips_.end())
            break;
        clips_.erase(oldest); // (read again if it is asked for again)
    }
    return clip;
}

namespace {

/// A file read for a recording, or why it cannot be.
core::result<core::byte_vector> read_bounded(const cue_player::file_reader& read,
                                             const std::string& file, std::size_t most) {
    if (!read)
        return core::fail(core::errc::not_found, "there are no files to read it from");
    auto bytes = read(file);
    if (bytes && bytes->size() > most)
        return core::fail(core::errc::invalid, "the file is larger than the game reads");
    return bytes;
}

} // namespace

std::shared_ptr<const sample_clip> cue_player::take(const std::string& file, decoded made) {
    if (!made.trouble.empty())
        trouble(file + ": " + made.trouble);
    return keep(file, std::move(made.clip)); // (one that cannot be played is not tried again)
}

std::shared_ptr<const sample_clip> cue_player::clip_of(const cue_source& source) {
    const auto* const r = std::get_if<recording_source>(&source);
    const std::string& file = r ? r->file : std::get<midi_source>(source).file;
    if (const auto* k = find_kept(file))
        return k->clip;
    const auto at =
        std::find_if(jobs_.begin(), jobs_.end(), [&](const job& j) { return j.file == file; });
    if (at != jobs_.end()) {
        auto wanted = std::move(*at);
        jobs_.erase(at);
        auto made = wanted.result.valid() ? wanted.result.get() : wanted.work();
        begin_job();
        return take(file, std::move(made));
    }
    const auto work = r ? read_recording(file) : read_music(file);
    return work ? take(file, work()) : keep(file, nullptr);
}

cue_player::decoding cue_player::read_recording(const std::string& file) {
    auto bytes = read_bounded(read_, file, largest_file);
    if (!bytes) {
        trouble(file + ": " + bytes.error().message);
        return {};
    }
    return [held = std::move(*bytes)]() -> decoded {
        auto clip = formats::decode_audio(held);
        if (!clip)
            return {nullptr, clip.error().message};
        if (clip->channels > 2)
            return {nullptr, "it has " + std::to_string(clip->channels) +
                                 " channels, and the game plays one or two"};
        auto out = std::make_shared<sample_clip>();
        out->rate = clip->rate;
        out->channels = clip->channels;
        out->samples = std::move(clip->samples);
        return {std::move(out), {}};
    };
}

cue_player::decoding cue_player::read_music(const std::string& file) {
    if (!soundfont_) {
        soundfont_.emplace();
        if (map_.soundfont().empty())
            trouble("MIDI files cannot play: cues.json names no \"soundfont\"");
        else if (auto bank = read_bounded(read_, map_.soundfont(), largest_soundfont); !bank)
            trouble(map_.soundfont() + ": " + bank.error().message);
        else
            *soundfont_ = std::move(*bank);
    }
    if (soundfont_->empty())
        return {}; // (told above)
    auto bytes = read_bounded(read_, file, largest_file);
    if (!bytes) {
        trouble(file + ": " + bytes.error().message);
        return {};
    }
    // (The SoundFont is read once and never changed, so another thread may read it.)
    return [held = std::move(*bytes), &bank = *soundfont_]() -> decoded {
        const auto song = formats::decode_midi(held);
        if (!song)
            return {nullptr, song.error().message};
        auto clip = render_midi(*song, bank, midi_render_rate);
        if (!clip)
            return {nullptr, clip.error().message};
        return {std::make_shared<const sample_clip>(std::move(*clip)), {}};
    };
}

bool cue_player::start_on_mt32(const cue& c, const mt32_source& source) {
    // (A device without an MT-32, or a game that reads no files for it, goes on to the next source
    // without a word: the player chose that device.)
    mt32_music_player* const player = driver_.mt32_music();
    if (!player || !mt32_read_)
        return false;
    const auto song = mt32_music_of(source.file);
    if (!song)
        return false;
    if (source.loop && song->length() < static_cast<std::uint64_t>(
                           std::chrono::duration_cast<std::chrono::nanoseconds>(
                               shortest_mt32_loop).count())) {
        // (A loop that short would start again many times in a tick.)
        trouble(c.name + ": " + source.file + " loops but lasts only " +
                std::to_string(song->length() / 1'000'000) + " ms, and a loop must last at least " +
                std::to_string(shortest_mt32_loop.count()) + " ms");
        return false;
    }
    stop_mt32_tune();
    waiting_.reset();
    if (mixer_)
        mixer_->stop_music();
    if (driver_tune_ && !music_off_.empty())
        if (const auto* off = map_.find(music_off_))
            for (const auto& s : off->sources)
                if (const auto* d = std::get_if<driver_source>(&s);
                    d && (d->device == "any" || d->device == driver_.device())) {
                    driver_.play(d->effect, d->argument);
                    break;
                }
    driver_tune_ = false;
    closing_left_.reset();
    if (music_on_) {
        player->start(song, source.loop, c.volume);
        tune_player_ = player;
    }
    if (c.closing && source.length_ticks)
        closing_left_ = *source.length_ticks;
    return true;
}

std::shared_ptr<const mt32_song> cue_player::mt32_music_of(const std::string& file) {
    if (const auto at = songs_.find(file); at != songs_.end())
        return at->second;
    std::shared_ptr<const mt32_song> made;
    if (auto bytes = read_bounded(mt32_read_, file, largest_file); !bytes)
        trouble(file + ": " + bytes.error().message);
    else if (auto read = formats::decode_midi(*bytes); !read)
        trouble(file + ": " + read.error().message);
    else if (auto song = mt32_song::make(*read); !song)
        trouble(file + ": " + song.error().message);
    else
        made = std::make_shared<const mt32_song>(std::move(*song));
    songs_[file] = made; // (one that cannot be read is not tried again)
    // (Songs are small, but a pack may name any number: those not playing go when they are many.)
    std::size_t total = 0;
    for (const auto& [name, song] : songs_)
        total += song ? song->memory() : 0;
    for (auto at = songs_.begin(); total > song_budget && at != songs_.end();)
        if (at->first != file && at->second && at->second.use_count() == 1) {
            total -= at->second->memory();
            at = songs_.erase(at);
        } else {
            ++at;
        }
    return made;
}

void cue_player::stop() {
    driver_.stop();
    stop_mt32_tune();
    if (mixer_)
        mixer_->stop_all(), mixer_->stop_ambience(0);
    driver_tune_ = false;
    closing_left_.reset();
    waiting_.reset();
    tune_.clear();
}

void cue_player::tick() {
    if (collect_decoded() && waiting_) {
        const auto wanted = std::move(*waiting_);
        if (const auto* c = map_.find(wanted.name))
            send(*c, nullptr, wanted.fade_in); // (it waits on if its own file is not done)
    }
    driver_.tick();
    if (closing_left_ && *closing_left_ > 0)
        --*closing_left_;
}

bool cue_player::closing_tune_done() const {
    if (closing_left_)
        return *closing_left_ == 0;
    return driver_.closing_tune_done();
}

void cue_player::set_enabled(bool music, bool effects) {
    if (music != music_on_) {
        tune_.clear(); // (stopped by the switch, or never heard for it)
        waiting_.reset();
    }
    music_on_ = music, effects_on_ = effects;
    if (!music)
        stop_mt32_tune();
    if (mixer_)
        mixer_->set_enabled(music, effects);
}

} // namespace starspeed::audio
