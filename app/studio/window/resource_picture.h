#pragma once
// Pictures of a pack's resources (core/resources.h), drawn by the game's own engine: a model on
// its own, a star system, a moment of a scene or of a movement, a room, a conversation, an
// encounter; a picture or a sprite from its file. And their sound, as the game would play it.

#include "audio/mixer.h"
#include "content/content.h"
#include "core/error.h"
#include "engine/render/gpu_surface.h"
#include "studio/core/project.h"
#include "studio/core/resources.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::studio {

/// Draws resources of one pack, as it was when the viewer was made or last renewed. The game is
/// loaded when a picture first needs it, and kept.
class resource_viewer {
public:
    /// `gpu` draws the pictures (null: software).
    resource_viewer(const project& pack, std::shared_ptr<render::gpu_surface> gpu);
    ~resource_viewer();
    resource_viewer(const resource_viewer&) = delete;
    resource_viewer& operator=(const resource_viewer&) = delete;

    /// The picture of `what`, at most `look.size` pixels wide and tall.
    core::result<content::image> picture(const resource& what, const resource_look& look);
    /// The pack may be another: the game is loaded again when a picture next needs it. (What the
    /// movements are shown with is a large copy of the pack: only what changed of it is made anew.)
    void renew();
    /// Whether the scene or movement drawn last had ended by its tick.
    bool ended() const;

private:
    struct state;
    std::unique_ptr<state> state_;
};

/// The picture `read` from a file in red, green, blue and alpha: one of palette entries in its
/// palette's colours (entry 0 clear), or in greys where it has none.
content::image in_full_colour(content::image read);

/// `from` made smaller, so that neither side is more than `size` (as it is, where neither is). With
/// `square`, only the middle of it, as wide as it is tall.
content::image smaller(const content::image& from, int size, bool square = false);

/// The sound or tune `what`, whole and once through, as loud as the game plays it. (An error where
/// it can only be heard through a device of the player's, as the MT-32.)
core::result<audio::sample_clip> resource_sound(const project& pack, const resource& what);

/// A sound file of the pack as it is, whole and once through: a recording, or a MIDI file played on
/// the instruments of the pack's soundfont.
core::result<audio::sample_clip> sound_of_file(const project& pack, const std::string& file);

/// How loud each of `count` parts of `clip` is at its loudest, 0 to 1.
std::vector<float> loudness(const audio::sample_clip& clip, std::size_t count);

/// Takes the oldest .png files of `folder` away, so that no more than `most` are left.
void keep_newest(const std::filesystem::path& folder, std::size_t most);

/// Draws `what` into the .png file `out`, in software (`studio_session::draw_resource`).
core::result<void> draw_resource(const project& pack, const resource& what,
                                 const resource_look& look, const std::filesystem::path& out);

/// The pack's .png file `file` in full colour, with entry 0 of a palette clear.
core::result<content::image> picture_in(const project& pack, const std::string& file);

/// Writes `picture` as the .png file `out`.
core::result<void> write_picture(const content::image& picture, const std::filesystem::path& out);

} // namespace starspeed::studio
