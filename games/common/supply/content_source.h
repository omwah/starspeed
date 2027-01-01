#pragma once
// What a game is made of, asked for by what it is. The program's screens and rules ask here, and
// need not know which files an answer was read from.

#include "content/cluster.h"
#include "content/content.h"
#include "core/error.h"
#include "core/words.h"
#include "formats/original/dialog_bin.h"
#include "formats/original/model.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"
#include "games/common/animation/sprite.h"
#include "games/common/screens/chart_layout.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/pilot.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/screens/window_layout.h"
#include "games/common/supply/body_layout.h"
#include "games/common/supply/cockpit_content.h"
#include "games/common/supply/ending_content.h"
#include "games/common/supply/fight_words.h"
#include "games/common/supply/lighting.h"
#include "games/common/supply/model_moves.h"
#include "games/common/supply/opening_content.h"
#include "games/common/supply/place_encounter.h"
#include "games/common/supply/ports.h"
#include "games/common/supply/room_content.h"
#include "games/common/supply/screen_words.h"
#include "games/common/supply/ship_tables.h"
#include "games/common/supply/stand_ins.h"
#include "games/common/supply/star_map_look.h"
#include "games/common/supply/trade_content.h"
#include "games/common/supply/world_names.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/talk_boxes.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::supply {

/// (A pack's decoded meshes are the wide side's: mesh_content.h.)
struct mesh_set;
struct mesh_alone;

class content_source {
public:
    virtual ~content_source() = default;
    virtual const content::string_table& strings() const = 0; ///< the game's words, by name
    virtual const cockpit_content& cockpit() const = 0;
    virtual const fight_words& fight() const = 0;
    virtual const world_names& names() const = 0;
    virtual const screen_words& screens() const = 0;
    virtual const opening_content& opening() const = 0;
    virtual const ending_content& ending() const = 0;
    virtual const ship_tables& ships() const = 0;
    /// The encounters met on arriving at a place, by name (`encounters/<name>.json`).
    virtual const std::vector<place_encounter>& place_encounters() const {
        static const std::vector<place_encounter> none;
        return none;
    }
    /// The systems whose bodies the game puts elsewhere than its scenery would
    /// (`bodies/<name>.json`).
    virtual const std::vector<system_body_layout>& body_layouts() const {
        static const std::vector<system_body_layout> none;
        return none;
    }
    virtual const trade_content& trading() const = 0;
    virtual const std::optional<engine_room_content>& engine_room() const = 0;
    virtual const translator_content& translator() const = 0;
    /// What the game shows in place of its pictures, terrains and models as it goes on (none unless
    /// it gives some).
    virtual const stand_ins& stood_in() const {
        static const stand_ins none;
        return none;
    }
    /// Where the star chart puts what it shows (the original games' layout unless the game gives
    /// its own).
    virtual const screens::chart_layout& chart_layout() const {
        return screens::original_chart_layout();
    }
    /// Whether the content gives its own chart layout, system view layout and trading page's record
    /// (a game that gives none is shown the default pages of a pack, where it asks for them).
    virtual bool gives_chart_layout() const { return true; }
    virtual bool gives_system_view() const { return true; }
    /// Where everything of the cockpit is (the layout record); none if the game gives no record.
    /// The original games' is their own cockpit's.
    virtual std::optional<screens::cockpit_layout> cockpit_layout() const {
        return screens::original_cockpit_layout();
    }

    // The game's larger pieces, by name. Each request reads and decodes afresh. The engine asks
    // for these by what they are for: the pictures "talk.buttons" and "title.logo"; the scenes
    // "title.scene", "title.doors", "title.credits", "bay" and "ending"; the models and colours
    // "ships", the models "title", the colours "chart", and a species' own as "fleet.<name>"; the
    // fonts "body" and "talk". Other names are those the game's own content gives.

    /// A picture with its own colours; null if the game has none or it cannot be read.
    virtual std::shared_ptr<const content::image> picture(std::string_view name) const = 0;
    /// The text of `pictures/<name>.cuts.json`, which says where the parts of a picture are (the
    /// sprites of a blow); none if the game has none.
    virtual std::optional<std::string> picture_cuts(std::string_view name) const {
        (void)name;
        return std::nullopt;
    }
    /// An animated scene; null likewise.
    virtual std::shared_ptr<const formats::pan_file> animation(std::string_view name) const = 0;
    /// Why `animation(name)` is null when the game has a scene of that name that cannot be read,
    /// in the words of its reader (which name the file); empty if there is no such scene, or the
    /// game cannot say.
    virtual std::string animation_fault(std::string_view name) const {
        (void)name;
        return {};
    }
    /// A scene the ending plays.
    virtual std::shared_ptr<const formats::pan_file> ending_scene(std::string_view name) const {
        return animation(name);
    }
    /// Why `ending_scene(name)` is null, as `animation_fault` says it of a scene.
    virtual std::string ending_scene_fault(std::string_view name) const {
        return animation_fault(name);
    }
    /// The colours the game's numbers mean on a screen that shows no palette picture, or why they
    /// cannot be read; none if the game has only palette pictures.
    virtual core::result<std::optional<content::palette>> game_colours() const {
        return std::optional<content::palette>{};
    }
    /// The palette entry the colour `own` (`ui::own_colour`) is drawn in wherever the cockpit or a
    /// fight is: the same one each time it is asked for. What is an entry
    /// already is itself.
    virtual int fight_entry(int own) const { return own; }
    /// The entries those colours have taken (`cockpit_layout::own`).
    virtual std::vector<screens::cockpit_layout::own_entry> fight_colours() const { return {}; }
    /// The colours no entry was left for, which are drawn in the nearest there is.
    virtual std::vector<content::rgb> fight_colours_left_out() const { return {}; }
    /// A talk's speaker that is a sprite (`scenes/2d/<name>.json` of kind "sprite", with the
    /// sprites of `sprites/` it names); null if the game has none of that name (a flip-book of
    /// that name is not one) or it cannot be read. The original games have none.
    virtual std::shared_ptr<const animation::sprite_speaker>
    sprite_speaker(std::string_view name) const {
        (void)name;
        return nullptr;
    }
    /// The sprite `sprites/<name>.json` (or else `sprites/<name>.ase`), with the sprites its layers
    /// name, as a room's objects take it; or why not, in the words of its reader (which name the
    /// file). The original games have none.
    virtual core::result<std::shared_ptr<const animation::sprite_sheet>>
    sprite(std::string_view name) const {
        return core::fail(core::errc::not_found,
                          core::tr("content_source.sprites_json_game_has_no", {std::string(name)}));
    }
    /// Why `sprite_speaker(name)` is null, as `animation_fault` says it of a scene.
    virtual std::string sprite_speaker_fault(std::string_view name) const {
        (void)name;
        return {};
    }
    /// The terrain picture a conversation names in its entry of the game's list of conversations
    /// (a palette picture, or one in full colour whose `pal` is what the words and the buttons are
    /// drawn in, which the species' scene is drawn over); null if the game has none of that name or
    /// it cannot be read. The original games name theirs by a table of
    /// strings instead and give none here.
    virtual std::shared_ptr<const content::image> terrain(std::string_view name) const {
        (void)name;
        return nullptr;
    }
    /// The sprites that play over that terrain, under the speaker, in the order they are drawn in.
    virtual std::vector<animation::placed_sprite> terrain_sprites(std::string_view name) const {
        (void)name;
        return {};
    }
    /// Why `terrain(name)` is null, as `animation_fault` says it of a scene.
    virtual std::string terrain_fault(std::string_view name) const {
        (void)name;
        return {};
    }
    /// A catalogue of models, named as asked for; null likewise.
    virtual std::shared_ptr<const formats::model_catalog>
    model_set(std::string_view name) const = 0;
    virtual bool has_models(std::string_view name) const = 0;
    /// What of the mesh `mesh` (its name, or its number from 0) of the set can be moved, or why its
    /// file cannot be read.
    virtual core::result<std::shared_ptr<const model_moves>>
    moves_of_model(std::string_view set, std::string_view mesh) const {
        (void)set, (void)mesh;
        return std::make_shared<const model_moves>();
    }
    /// The mesh `mesh` of the set alone, decoded (null: the set has none of that name), or why its
    /// list or its file cannot be read.
    virtual core::result<std::shared_ptr<const mesh_alone>> mesh_of(std::string_view set,
                                                                    std::string_view mesh) const {
        (void)set, (void)mesh;
        return std::shared_ptr<const mesh_alone>();
    }
    /// Whether the set gives the mesh something to do in flight (`model_moves::flight`), which is
    /// known without reading the mesh's file.
    virtual bool moves_in_flight(std::string_view set, std::string_view mesh) const {
        (void)set, (void)mesh;
        return false;
    }
    /// Why `model_set(name)` is null where the game has such a set, as `animation_fault` says it of
    /// a scene (empty: nothing is wrong with it, or the game has none).
    virtual std::string model_set_fault(std::string_view name) const {
        (void)name;
        return {};
    }
    /// The meshes (glTF models) a game gives for the set `name`, decoded, in the order of the
    /// set's list; null if it gives none, an error if its files are bad. Where it does, the set's
    /// `model_set` is the stand-in catalogue (`stand_in_catalog`): the presentation draws the
    /// mesh found by that catalogue's name and the object's number.
    virtual core::result<std::shared_ptr<const mesh_set>> meshes(std::string_view name) const {
        (void)name;
        return std::shared_ptr<const mesh_set>{};
    }
    /// The name and radius of each mesh of the set's list, in the list's order, read from the list
    /// alone (no model is decoded); empty if the game has no such set or its list is bad.
    virtual std::vector<std::pair<std::string, int>> mesh_names(std::string_view name) const {
        (void)name;
        return {};
    }
    /// A named set of colours (the name's letters may be of either case).
    virtual std::optional<formats::palette_range> colours(std::string_view name) const = 0;
    /// The fonts kept under one name, or why they cannot be had.
    virtual core::result<std::vector<content::font>> fonts(std::string_view name) const = 0;
    /// A cluster's systems: nothing if the game has no such cluster, an error if it is bad.
    virtual std::optional<core::result<content::cluster>> cluster(int number) const = 0;
    virtual bool has_cluster(int number) const = 0;
    /// What a species says: nothing if the game has no such file, an error if it is bad.
    virtual std::optional<core::result<formats::dialog_bin>>
    dialogue(std::string_view name) const = 0;
    /// The pages of a text kept under one name.
    virtual std::optional<std::vector<std::string>> text_pages(std::string_view name) const = 0;
    /// The words of the endings that are kept apart from the others.
    virtual std::optional<std::vector<std::string>> ending_words() const = 0;

    /// The system view's layout record: the original games' unless the content gives its own.
    virtual const screens::system_view_layout& system_view() const {
        static const auto original = screens::original_system_view_layout();
        return original;
    }
    /// The cinematic views of the game's fights (`layouts/cinematic.json`); none if the game gives
    /// none (the original games', and every pack's without the file).
    virtual std::optional<screens::cinematic_layout> cinematic_layout() const {
        return std::nullopt;
    }
    /// The lighting the game asks for (`content/lighting.json`); none if it asks for none.
    virtual std::optional<supply::pack_lighting> lighting() const { return std::nullopt; }
    /// How the star map in three dimensions looks (`content/star_map.json`); null where the game
    /// gives no file (the original games', and every pack's without it).
    virtual std::shared_ptr<const star_map_look> star_map() const { return nullptr; }
    /// Whether the game has textures for its models (`textures/textures.json`).
    virtual bool textured() const { return false; }
    /// Whether any of its models has a part of glass (`glass` in `content/model_looks.json`).
    virtual bool glazed() const { return false; }
    /// The docking ports' rules (`rules/ports.json`); null where the game gives no file (the
    /// original games', and every pack's without it).
    virtual const port_rules* ports() const { return nullptr; }
    /// Where the pages drawn in the cockpit's window (the menus, Pause, Settings, the file dialog,
    /// the status page, mods' pages) and the quit question put what they show: the original
    /// games' own record unless the game gives its own.
    virtual screens::window_pages_layout window_pages() const { return {}; }
    /// The words and choice boxes a pack lays out for its 3D scenes (`layouts/boxes.json`); null
    /// where the game gives none (the original games', and every pack's without the file).
    virtual const ui::boxes_layout* boxes() const { return nullptr; }
    /// The colours the game gives names to (`colours.json`; none: empty), for what a script writes
    /// a colour in; null where it has no such names (the original games).
    virtual const ui::colour_names* colour_names() const { return nullptr; }
    /// What a new game asks of its pilot (`pilot.json`); null where the game asks nothing (the
    /// original games', and every pack's without the file).
    virtual std::shared_ptr<const screens::pilot_page> pilot() const { return nullptr; }
};

} // namespace starspeed::games::supply
