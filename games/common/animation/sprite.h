#pragma once
// Sprites: frames cut from a picture (a palette picture, or one in full colour), each shown for its
// own number of ticks of the game's clock, gathered into named runs ("tags") that play forward,
// backward or to and fro, with names fired as frames come up, points that move with the frames
// (where a mouth is), and layers (a mouth drawn over a body at such a point). A `sprite_player`
// plays one tag a tick at a time in whole numbers only, so that a sprite plays the same on every
// machine and in every replay.
//
// What the files say is in docs/modding/experimental/sprites.md; the reader is
// games/wide/supply/sprite_json.h.

#include "content/content.h"
#include "games/common/animation/packed_picture.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::screens {
class live_speaker;
}

namespace starspeed::games::animation {

/// The bounds of a sprite, in one place.
namespace sprite_limits {
constexpr int frames = 4096;  ///< frames a sprite is cut into
constexpr int tags = 256;     ///< tags of a sprite (mirrored ones counted)
constexpr int side = 4096;    ///< the widest and tallest a sheet may be
constexpr int ticks = 7000;   ///< ticks a frame may be shown for (100 seconds)
constexpr int repeat = 65535; ///< passes a tag may be played for before it ends
constexpr int events = 256;   ///< events of one tag
constexpr int points = 32;    ///< points of a sprite
constexpr int layers = 8;     ///< layers of a sprite
constexpr int name = 32;      ///< letters of a tag's, an event's, a point's or a layer's name
constexpr int place = 4096;   ///< a point or an origin lies within this of the frame's corner
/// Pixels all the frames' cuts of a sprite may come to, told (64 MPx; each frame is cut once).
constexpr long long pixels = 64LL * 1024 * 1024;
} // namespace sprite_limits

/// Which way a tag goes through its frames: from its first to its last, from its last to its first,
/// or to and fro (starting at the first or at the last; the end frames are not shown twice).
enum class sprite_direction : std::uint8_t { forward, reverse, pingpong, pingpong_reverse };

/// What of a frame a pointer hits: its whole cut, or only its pixels that are not clear.
enum class sprite_hit : std::uint8_t { box, pixels };

/// A frame: the part of the sheet it is (`picture`, cut once as the sprite is read), the point of
/// it that is put where the sprite is placed (its feet, say), and how many ticks it is shown for.
///
/// Of a sprite in full colour only the part of the cut that is not clear is held, as a pixel takes
/// four bytes there and most of a figure's cut is empty: `picture` then lies at (`part_x`,
/// `part_y`) of the cut, and is empty where the whole cut is clear.
struct sprite_frame {
    int x = 0, y = 0, w = 0, h = 0; ///< where it is cut from the sheet
    int origin_x = 0, origin_y = 0; ///< from the cut's top left corner
    int ticks = 1;
    content::image picture;
    int part_x = 0, part_y = 0; ///< where `picture` lies in the cut (0, 0 for a palette picture)
    /// For a frame in full colour whose sprite has a dye mask: of each pixel of `picture`, the
    /// palette entry it is dyed as (0: it keeps its colour), or, of a mask in plain colours, the
    /// colour that says which cloth it is of (a grey one is of its greys). Empty without one.
    content::image dye_mask;
};

/// A name fired as a tag's frame `frame` (a frame of the sheet) comes up.
struct sprite_event {
    int frame = 0;
    std::string name;
};

/// A named run of frames.
struct sprite_tag {
    std::string name;
    int from = 0, to = 0; ///< frames of the sheet, `from` <= `to`
    sprite_direction direction = sprite_direction::forward;
    /// How many passes along the frames it plays before it ends (0: it plays on for ever). A pass
    /// is once from one end to the other: to and fro is two passes.
    int repeat = 0;
    /// The tag played when this one ends (none: it holds its last frame): a tag of the file's or
    /// one a `mirror_as` makes.
    std::string next;
    bool mirrored = false;            ///< drawn flipped left to right (a tag made by `mirror_as`)
    std::vector<sprite_event> events; ///< by frame
};

/// Where a point is on the frames from `from` to `to`: from the frame's cut's top left corner.
struct sprite_point_run {
    int from = 0, to = 0;
    int x = 0, y = 0;
};

struct sprite_point {
    std::string name;
    std::vector<sprite_point_run> runs; ///< in order, not overlapping
};

struct sprite_sheet;

/// Makes the pictures of a sprite's frames, some at a time.
class frame_source {
public:
    /// Takes `made`, cut from the sheet, as the picture of each frame of `frames` (more than one
    /// where they are cut from the same place).
    using taker = std::function<void(const std::vector<int>& frames, const sprite_frame& made)>;
    virtual ~frame_source() = default;
    /// Makes the pictures of one frame or more. False: there are no more after these.
    virtual bool step(const taker& take) = 0;
};

/// The frames of a sprite with their pictures, made the first time one is asked for: a sheet in
/// full colour takes long to unpack, and a figure may never be drawn. Whoever asks for a frame
/// waits until that one is made, so that what is seen does not hang on when that was done.
///
/// The pictures are held packed, and those shown lately unpacked as well: a figure has hundreds of
/// frames. A frame is asked for by one thread alone, the one that draws.
class late_frames {
public:
    using opener = std::function<std::unique_ptr<frame_source>()>;
    /// `frames` have no pictures yet; those `open`'s source does not make stay without.
    late_frames(std::vector<sprite_frame> frames, opener open);
    ~late_frames();
    late_frames(const late_frames&) = delete;
    late_frames& operator=(const late_frames&) = delete;

    /// Frame `frame` (one there is), its picture made now if it is not yet. The frame stays where
    /// it is; its pictures are there until `kept_for` more frames were asked for without it, or
    /// twice as many as one picture of the game asked for, where many figures share the sprite.
    const sprite_frame& get(int frame) const;
    static constexpr std::uint64_t kept_for = 64;
    /// Has them made on a thread of its own, if they are not and that was not asked before. Asked
    /// for by the thread that draws, before each picture of the game: it also tells how many frames
    /// the picture before asked for.
    void begin() const;
    /// The bytes the pictures take that are held unpacked.
    std::size_t shown_bytes() const;

private:
    struct packed_frame {
        bool made = false;
        sprite_frame about; ///< (its places; no pictures)
        std::shared_ptr<const packed_picture> picture, dye_mask;
    };
    struct shown_frame {
        int frame = 0;
        std::uint64_t asked = 0;
    };
    /// Drops the unpacked pictures of the frames not asked for lately (by the thread that draws).
    void let_go() const;
    /// Makes some more (`making_` held). False: all are made.
    bool more() const;

    // (What the drawing thread alone uses.)
    mutable std::vector<sprite_frame> frames_;
    mutable std::vector<shown_frame> shown_;
    mutable std::uint64_t asked_ = 0;
    mutable std::uint64_t picture_from_ = 0; ///< `asked_` as this picture of the game was begun
    mutable std::uint64_t in_picture_ = 0;   ///< how many the one before it asked for

    mutable std::mutex making_; ///< for what follows
    mutable std::vector<packed_frame> packed_;
    mutable opener open_; ///< (none once all are made, and with it goes the file it holds)
    mutable std::unique_ptr<frame_source> source_;

    mutable std::atomic<int> wanted_ = 0; ///< one is waited for: the thread beside lets it go first
    mutable std::atomic<bool> begun_ = false, dropped_ = false;
    mutable std::future<void> beside_; ///< (last, so that it has ended before the rest goes)
};

/// A sprite drawn over this one: its origin at the point `at_point` of the frame shown (on a frame
/// without that point it is not drawn). As the sprite plays a tag, the layer plays the tag `tags`
/// names for it, or one of the same name; it shows its first frame where it has neither.
struct sprite_layer {
    std::string name;
    std::string sprite;
    std::string at_point;
    std::map<std::string, std::string> tags;
    std::shared_ptr<const sprite_sheet> sheet;
};

/// A sprite as it is read.
struct sprite_sheet {
    /// (Where `late` is set, without their pictures: `drawn` gives a frame with its own.)
    std::vector<sprite_frame> frames;
    std::vector<sprite_tag> tags;     ///< by name
    std::vector<sprite_point> points; ///< by name
    std::vector<sprite_layer> layers; ///< by name: drawn in that order, over the sprite
    sprite_hit hit = sprite_hit::box;
    /// The sheet's colours (the pack's palette), where its picture has them; of a sheet in full
    /// colour, those of its dye mask, where it has one that is a palette picture.
    std::optional<content::palette> palette;
    /// A sheet in full colour that has a dye mask, of either kind.
    bool masked = false;
    int pal_first = 0, pal_last = 255;
    std::shared_ptr<const late_frames> late; ///< the frames with their pictures, if not in `frames`

    /// Frame `frame` (one there is) with its picture, which is made now if it is not yet.
    const sprite_frame& drawn(int frame) const;
    /// Has the pictures of the sprite and its layers made on threads of their own, where they are
    /// not yet: for a figure that is about to be drawn, or may soon be.
    void begin_pictures() const;
    /// The tag called `name`'s place in `tags`, or -1.
    int tag_index(std::string_view name) const;
    /// Where the point `name` is on frame `frame` (from the frame's top left corner), or none.
    std::optional<std::pair<int, int>> point(std::string_view name, int frame) const;
};

/// Holds as `f`'s picture what is not clear of its cut in `sheet`, a picture in full colour, and
/// the same part of `mask`, a picture of the sheet's size (null: no dye mask).
void take_full_colour(sprite_frame& f, const content::image& sheet, const content::image* mask);
/// The same from rows: `sheet` and `mask` (empty: none) give the pixels of a row of theirs, the
/// mask's being of `mask_format`.
using row_of_pixels = std::function<const std::uint8_t*(int y)>;
void take_full_colour(sprite_frame& f, const row_of_pixels& sheet, const row_of_pixels& mask,
                      content::pixel_format mask_format = content::pixel_format::indexed8);

/// The whole of the cut of a frame in full colour: its picture, and the clear pixels about it.
content::image whole_cut(const sprite_frame& f);

/// Whether (`x`, `y`), from the origin of frame `frame` placed as drawn (flipped where `flipped`),
/// hits the frame: inside its cut, and, for a sprite whose hit is `pixels`, on a pixel that is not
/// clear (in full colour: one at least half opaque, so that a soft shadow is not hit).
bool sprite_hits(const sprite_sheet& sheet, int frame, bool flipped, int x, int y);

/// Plays a sprite's tags, one tick at a time.
class sprite_player {
public:
    sprite_player() = default;
    explicit sprite_player(std::shared_ptr<const sprite_sheet> sheet) : sheet_(std::move(sheet)) {}

    /// Starts the tag `name` from its first frame (the events of that frame are fired). False,
    /// and nothing changes, where the sprite has no such tag.
    bool play(std::string_view name);
    /// Starts the tag at place `index` of the sprite's tags.
    bool play(int index);
    /// Goes on in the tag at place `index` where it is, with nothing fired: false, and nothing
    /// changes, where that tag does not go through the same frames in the same way.
    bool go_on_as(int index);
    /// One tick: the frame shown is held a tick longer, or the next comes up.
    void step();

    /// The frame of the sheet shown (0 before any tag is played).
    int frame() const { return frame_; }
    /// The tag played (-1 for none).
    int tag() const { return tag_; }
    /// Whether the frame is drawn flipped left to right.
    bool flipped() const;
    /// Whether the tag has ended (it holds its last frame).
    bool finished() const { return finished_; }
    /// The passes the tag has made since it was started.
    int passes() const { return passes_; }
    /// How long the frame has been shown, in ticks.
    int ticks_in_frame() const { return tick_in_frame_; }
    /// How far into the tag's frames it is, in ticks from the first of them: all of them where the
    /// tag has ended (0 before any tag is played).
    int ticks_in_tag() const;

    /// What the last `step` (and any `play` after it) fired: the names of the frames that came up,
    /// in order; whether a pass ended and the tag went round again; whether a tag ended.
    const std::vector<std::string>& events() const { return events_; }
    bool looped() const { return looped_; }
    bool ended() const { return ended_; }

    const sprite_sheet* sheet() const { return sheet_.get(); }

private:
    void enter(int frame);
    void advance();
    std::shared_ptr<const sprite_sheet> sheet_;
    int tag_ = -1, frame_ = 0, way_ = 1, tick_in_frame_ = 0, passes_ = 0;
    bool finished_ = false, looped_ = false, ended_ = false;
    std::vector<std::string> events_;
};

/// A sprite that plays one tag at a place of a picture (a fire or water in a talk's terrain): its
/// origin at (`at_x`, `at_y`) of the picture.
struct placed_sprite {
    std::shared_ptr<const sprite_sheet> sheet;
    std::string sprite;
    std::string tag = "idle";
    int at_x = 0, at_y = 0;
};

/// A talk's speaker that is a sprite (`scenes/2d/<name>.json` of kind "sprite"): the sprite, where
/// its origin is put on the scene, the tags it plays while it speaks and while it does not, and how
/// long it speaks for a node's words: `least` ticks and `per_letter` for each letter, at most
/// `most`.
struct sprite_speaker {
    std::shared_ptr<const sprite_sheet> sheet;
    std::string sprite;
    int at_x = 0, at_y = 0;
    std::string idle = "idle", talk = "talk";
    int least = 70, per_letter = 4, most = 1400;
    /// The size of the scene the speaker is placed in (0 by 0: not given). The plain talk page
    /// fits this to its frame for the speaker; without it, what the speaker's first frame covers.
    int space_w = 0, space_h = 0;
    /// What draws it, where it is a 3D model (none: it is a sprite, whose frames are drawn): the
    /// sheet then has the model's tags, in frames with no pictures. Made for each who shows it.
    std::function<std::unique_ptr<screens::live_speaker>()> live;
    /// It sets its head and shoulders into whatever it is drawn on, and has no place of its own.
    bool framed = false;
    /// The ticks the speaker talks for words of `letters` letters.
    int talk_ticks(int letters) const;
};

} // namespace starspeed::games::animation
