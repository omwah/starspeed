include(embed_text)
add_library(starspeed_game_animation STATIC common/animation/animation_system.cpp common/animation/sprite.cpp)
add_library(starspeed::game_animation ALIAS starspeed_game_animation)
target_include_directories(starspeed_game_animation PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_animation PUBLIC starspeed::core starspeed::content)

starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_world_fields.cpp "games/common/world/embedded_world_fields.h"
  starspeed::games::common::embedded_world_fields layout=${CMAKE_CURRENT_SOURCE_DIR}/common/world/world_fields.json)
add_library(starspeed_game_world STATIC common/world/components.cpp common/world/world_save.cpp common/world/world_fields.cpp common/world/system_layout.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_world_fields.cpp)
add_library(starspeed::game_world ALIAS starspeed_game_world)
target_include_directories(starspeed_game_world PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_world PUBLIC starspeed::content starspeed::save EnTT::EnTT nlohmann_json::nlohmann_json)

add_library(starspeed_game_ui STATIC common/ui/ui.cpp common/ui/screen.cpp common/ui/quit_prompt.cpp common/ui/talk_boxes.cpp)
add_library(starspeed::game_ui ALIAS starspeed_game_ui)
target_include_directories(starspeed_game_ui PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_ui PUBLIC starspeed::render starspeed::input starspeed::content starspeed::audio)

# Sequences and menus a game's files describe.
add_library(starspeed_game_sequence STATIC common/sequence/front_json.cpp common/sequence/sequence.cpp
  common/sequence/sequence_screen.cpp common/sequence/menus.cpp common/sequence/menu_screen.cpp)
add_library(starspeed::game_sequence ALIAS starspeed_game_sequence)
target_include_directories(starspeed_game_sequence PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_sequence PUBLIC starspeed::game_ui starspeed::core nlohmann_json::nlohmann_json)

include(embed_text)
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_sound.cpp "games/common/audio/embedded_sound.h"
  starspeed::games::sound_data::embedded lightspeed=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/sound.json hyperspeed=${CMAKE_CURRENT_SOURCE_DIR}/hyperspeed/sound.json
  lightspeed_mt32=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/mt32.json hyperspeed_mt32=${CMAKE_CURRENT_SOURCE_DIR}/hyperspeed/mt32.json)
add_library(starspeed_game_sound_data STATIC common/audio/sound_data.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_sound.cpp)
add_library(starspeed::game_sound_data ALIAS starspeed_game_sound_data)
target_include_directories(starspeed_game_sound_data PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_sound_data PUBLIC starspeed::core starspeed::audio nlohmann_json::nlohmann_json)
add_library(starspeed_game_dialog STATIC common/dialog/dialog.cpp)
add_library(starspeed::game_dialog ALIAS starspeed_game_dialog)
target_include_directories(starspeed_game_dialog PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dialog PUBLIC starspeed::content starspeed::core nlohmann_json::nlohmann_json)

add_library(starspeed_game_controls STATIC common/controls/original_flight_controls.cpp common/controls/quick_flight_controls.cpp
  common/controls/catalog.cpp)
add_library(starspeed::game_controls ALIAS starspeed_game_controls)
target_include_directories(starspeed_game_controls PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_controls PUBLIC starspeed::input starspeed::game_flight)

# The screens both kinds of game use (menus, pages, the cockpit's parts). The combat screen, the
# original games' fight view and opening screen, and the wide world's views are their own targets below.
add_library(starspeed_game_screens STATIC common/screens/screens.cpp common/screens/chart_view.cpp common/screens/chart_screen.cpp common/screens/default_pages.cpp common/screens/default_trade_screen.cpp common/screens/trade_lines.cpp common/screens/trade_extras.cpp common/screens/status_screen.cpp common/screens/cockpit_menu.cpp common/screens/mod_page.cpp common/screens/credits_screen.cpp common/screens/file_dialog.cpp common/screens/cockpit_panel.cpp common/screens/cockpit_instruments.cpp common/screens/fight_view_shapes.cpp
  common/screens/animated_scene.cpp common/screens/intro_screen.cpp common/screens/slide_screen.cpp common/screens/animation_screen.cpp common/screens/trade_page.cpp common/screens/trade_page_record.cpp common/screens/engine_room.cpp common/screens/translator_view.cpp common/screens/sprite_draw.cpp
  common/screens/engine_room_layout.cpp common/screens/cockpit_layout.cpp common/screens/cockpit_compositor.cpp common/screens/window_backdrop.cpp)
add_library(starspeed::game_screens ALIAS starspeed_game_screens)
target_include_directories(starspeed_game_screens PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_screens PUBLIC starspeed::game_ui starspeed::game_world starspeed::game_dialog starspeed::game_trade starspeed::game_survey starspeed::game_animation starspeed::game_present starspeed::game_space3d starspeed::game_flight starspeed::game_controls starspeed::game_combat starspeed::formats starspeed::game_sequence)

# The original games' screens of their own: the fight's view, the cockpit of their fights and the opening movie's
# screen.
add_library(starspeed_game_dos16_screens STATIC common/screens/fight_view.cpp common/screens/dos_combat_screen.cpp common/screens/opening_screen.cpp)
add_library(starspeed::game_dos16_screens ALIAS starspeed_game_dos16_screens)
target_include_directories(starspeed_game_dos16_screens PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_screens PUBLIC starspeed::game_screens starspeed::game_combat_screen starspeed::game_opening starspeed::game_dos16_combat)

# The wide world's views: its fight view and painter, the cockpit of its fights, the cinematic camera, the scenery, the
# blows' and bursts' effects.
add_library(starspeed_game_wide_view STATIC common/screens/wide_combat_screen.cpp common/screens/combat_screen_wide.cpp common/screens/wide_marks.cpp common/screens/wide_fight_parts_maker.cpp common/screens/fight_view_wide.cpp common/screens/cinematic_camera.cpp common/screens/smoothed_places.cpp common/screens/render_clock.cpp common/screens/view_banner.cpp common/screens/wide_view_painter.cpp
  common/screens/scenery_sun.cpp common/screens/scenery_models.cpp common/screens/system_look.cpp common/screens/hit_effects.cpp common/screens/burst_effects.cpp common/screens/drive_burn.cpp common/screens/blow_art.cpp)
add_library(starspeed::game_wide_view ALIAS starspeed_game_wide_view)
target_include_directories(starspeed_game_wide_view PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_view PUBLIC starspeed::game_screens starspeed::game_combat_screen starspeed::game_combat_wide)

# The combat screen both worlds share: the frame loop, the player's orders, the ship, the console's lines and the
# cockpit's picture. The screen of each world derives from it (dos_combat_screen in the original games' screens,
# wide_combat_screen in the wide world's views) and answers its hooks.
add_library(starspeed_game_combat_screen STATIC common/screens/combat_screen.cpp)
add_library(starspeed::game_combat_screen ALIAS starspeed_game_combat_screen)
target_include_directories(starspeed_game_combat_screen PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_combat_screen PUBLIC starspeed::game_screens)

add_library(starspeed_game_session STATIC common/session.cpp common/preferences.cpp common/replay.cpp)
add_library(starspeed::game_session ALIAS starspeed_game_session)
target_include_directories(starspeed_game_session PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_session PUBLIC starspeed::game_ui starspeed::game_present starspeed::render starspeed::input starspeed::settings)

include(embed_text)
# The conversation graphs the build ships, from each game's folder.
include(embed_text)
file(GLOB shipped_dialogs CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/dialog/*.json
     ${CMAKE_CURRENT_SOURCE_DIR}/hyperspeed/dialog/*.json)
set(shipped_dialog_specs "")
foreach(path IN LISTS shipped_dialogs)
  get_filename_component(name ${path} NAME_WE)
  list(APPEND shipped_dialog_specs "${name}=${path}")
endforeach()
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/shipped_dialogs.cpp "games/common/dialog/shipped_dialogs.h"
  starspeed::games::dialogs::shipped ${shipped_dialog_specs})
add_library(starspeed_game_dialog_data STATIC ${CMAKE_CURRENT_BINARY_DIR}/shipped_dialogs.cpp)
add_library(starspeed::game_dialog_data ALIAS starspeed_game_dialog_data)
target_include_directories(starspeed_game_dialog_data PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dialog_data PRIVATE starspeed::core)

# The campaign both games run on.
set(shipped_game_data_specs "")
foreach(game IN ITEMS lightspeed hyperspeed)
  foreach(file IN ITEMS species.json clusters.json encounters.json game.json cues.json)
    list(APPEND shipped_game_data_specs "starspeed.${game}/${file}=${CMAKE_CURRENT_SOURCE_DIR}/${game}/${file}")
  endforeach()
endforeach()
# The Long Ebb ships the data files its module hands the program (what a species is, who is met,
# what is charged); they sit in its directory with the rest of the game.
foreach(file IN ITEMS species.json clusters.json encounters.json prices.json talk_prices.json game.json)
  list(APPEND shipped_game_data_specs "starspeed.long_ebb/${file}=${CMAKE_CURRENT_SOURCE_DIR}/long_ebb/${file}")
endforeach()
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_game_data.cpp "games/common/campaign/game_data_files.h"
  starspeed::games::common::embedded_game_data ${shipped_game_data_specs})
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_ship_stats.cpp "games/common/supply/embedded_ship_stats.h"
  starspeed::games::supply::embedded_ship_stats ship_stats=${CMAKE_CURRENT_SOURCE_DIR}/originals/combat/ship_stats.json)
# Text both kinds of game read: the ending's report and text, the words of a game's files.
add_library(starspeed_game_campaign_text STATIC common/campaign/ending_report.cpp common/campaign/ending_text.cpp common/supply/words_json.cpp)
add_library(starspeed::game_campaign_text ALIAS starspeed_game_campaign_text)
target_include_directories(starspeed_game_campaign_text PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_campaign_text PUBLIC starspeed::core starspeed::vfs starspeed::content starspeed::game_trade)
target_link_libraries(starspeed_game_campaign_text PRIVATE nlohmann_json::nlohmann_json)

# The original games' content: read from their files, and their pages' layouts.
add_library(starspeed_game_dos16_content STATIC ${CMAKE_CURRENT_BINARY_DIR}/embedded_ship_stats.cpp
    common/supply/original_content.cpp common/supply/original_engine_room.cpp common/supply/original_trade_layout.cpp
    common/supply/original_talk_layout.cpp common/supply/original_ending_layout.cpp)
add_library(starspeed::game_dos16_content ALIAS starspeed_game_dos16_content)
target_include_directories(starspeed_game_dos16_content PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_content PUBLIC starspeed::game_campaign_text starspeed::game_dos16_combat starspeed::game_screens starspeed::import
                      starspeed::formats starspeed::vfs starspeed::game_trade starspeed::game_flight starspeed::game_space3d starspeed::game_world)
target_link_libraries(starspeed_game_dos16_content PRIVATE nlohmann_json::nlohmann_json)

# The readers of a pack's own files (layouts, sprites, meshes, its palette, its manifest).
add_library(starspeed_game_wide_layouts STATIC
    common/supply/dialogue_json.cpp common/supply/hit_boxes_json.cpp common/supply/viewer_json.cpp common/supply/cockpit_content_json.cpp
    common/supply/mesh_content.cpp common/supply/flipbook_scene.cpp common/supply/sprite_json.cpp common/supply/sprite_ase.cpp
    common/supply/pack_palette.cpp common/supply/starting_goods_json.cpp common/supply/system_view_layout_json.cpp
    common/supply/boxes_layout_json.cpp common/supply/cinematic_layout_json.cpp common/supply/talk_layout_json.cpp
    common/supply/chart_layout_json.cpp common/screens/cockpit_layout_json.cpp
    common/pack/pack_manifest.cpp common/pack/json_kinds.cpp common/pack/window_layout_json.cpp common/pack/font_atlas.cpp)
add_library(starspeed::game_wide_layouts ALIAS starspeed_game_wide_layouts)
target_include_directories(starspeed_game_wide_layouts PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_layouts PUBLIC starspeed::game_screens starspeed::game_sequence starspeed::game_animation starspeed::game_trade starspeed::formats starspeed::vfs)
target_link_libraries(starspeed_game_wide_layouts PRIVATE nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

# The 3D scenes and the rooms packs can script.
add_library(starspeed_game_wide_scenes STATIC
    common/scene3d/scene3d_set.cpp common/scene3d/scene3d_track.cpp common/scene3d/scene3d_world.cpp
    common/scene3d/scene3d_camera.cpp common/scene3d/scene3d_director.cpp common/scene3d/scene3d_screen.cpp
    common/room/room_set.cpp common/room/room_director.cpp common/room/room_state.cpp common/room/walkable.cpp common/room/room_screen.cpp)
add_library(starspeed::game_wide_scenes ALIAS starspeed_game_wide_scenes)
target_include_directories(starspeed_game_wide_scenes PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_scenes PUBLIC starspeed::game_screens starspeed::game_wide_view starspeed::game_wide_layouts starspeed::game_wide_present
                      starspeed::game_combat_wide starspeed::game_ui starspeed::game_sequence starspeed::game_animation starspeed::game_present starspeed::input starspeed::render starspeed::audio)
target_link_libraries(starspeed_game_wide_scenes PRIVATE nlohmann_json::nlohmann_json)

# The campaign both kinds of game run on.
add_library(starspeed_game_campaign STATIC common/campaign/subsystem.cpp common/campaign/campaign.cpp common/campaign/campaign_screens.cpp common/campaign/campaign_chart.cpp common/campaign/campaign_events.cpp common/campaign/campaign_talk.cpp common/campaign/campaign_compared.cpp common/campaign/campaign_view_adapter.cpp common/campaign/ship_mirror.cpp common/campaign/campaign_save.cpp common/campaign/save_points.cpp common/campaign/save_description.cpp
    common/campaign/talk_events.cpp common/campaign/conquest.cpp common/campaign/travel.cpp common/campaign/default_rules.cpp common/campaign/game_data_files.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_game_data.cpp common/campaign/species.cpp
    common/campaign/ending_screen.cpp common/campaign/settings_menu.cpp
    common/campaign/ending_layout.cpp
    common/campaign/named_screens.cpp
    common/campaign/screen_parts.cpp
    common/campaign/pause_menu.cpp
    common/campaign/practice_menus.cpp
    common/campaign/campaign_scene_requests.cpp)
add_library(starspeed::game_campaign ALIAS starspeed_game_campaign)
target_include_directories(starspeed_game_campaign PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_campaign PUBLIC starspeed::game_sequence starspeed::game_survey starspeed::game_dialog_data starspeed::game_sound_data starspeed::game_animation starspeed::game_screens starspeed::game_combat_screen starspeed::game_session
                      starspeed::game_campaign_text starspeed::formats starspeed::vfs starspeed::save starspeed::audio starspeed::game_hooks)
target_link_libraries(starspeed_game_campaign PRIVATE nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

# What the original games' side gives the campaign: a campaign loaded from an original's files, and the
# codec of their saved games.
add_library(starspeed_game_dos16_campaign STATIC common/campaign/original_campaign.cpp common/campaign/original_save.cpp)
add_library(starspeed::game_dos16_campaign ALIAS starspeed_game_dos16_campaign)
target_include_directories(starspeed_game_dos16_campaign PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_campaign PUBLIC starspeed::game_campaign starspeed::game_dos16_content starspeed::import starspeed::formats)

# What the wide side gives the campaign: the packs' 3D scenes and rooms (and the walk, which plays them).
add_library(starspeed_game_wide_campaign STATIC common/campaign/campaign_scene3d.cpp common/campaign/campaign_room.cpp common/campaign/wide_campaign.cpp
    common/module/screen_walk.cpp)
add_library(starspeed::game_wide_campaign ALIAS starspeed_game_wide_campaign)
target_include_directories(starspeed_game_wide_campaign PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_campaign PUBLIC starspeed::game_campaign starspeed::game_module_common starspeed::game_wide_pack starspeed::game_wide_scenes starspeed::game_wide_layouts starspeed::game_wide_view starspeed::game_combat_wide)
target_link_libraries(starspeed_game_wide_campaign PRIVATE nlohmann_json::nlohmann_json)

# What code outside the campaign sees of it (headers).
add_library(starspeed_game_hooks INTERFACE)
add_library(starspeed::game_hooks ALIAS starspeed_game_hooks)
target_include_directories(starspeed_game_hooks INTERFACE ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_hooks INTERFACE nlohmann_json::nlohmann_json starspeed::ext starspeed::content starspeed::core starspeed::vfs starspeed::audio starspeed::game_screens starspeed::game_ui starspeed::game_controls starspeed::game_combat starspeed::game_trade EnTT::EnTT)

# Mods written in Lua (where the program is built with it).
if(TARGET starspeed::script)
  # (The scripts the program carries, which any game's scripts may `require` as `starspeed.<name>`.)
  starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_scripts.cpp "games/common/script/builtin_scripts.h"
    starspeed::games::script::builtin_script starspeed/arrival.lua=${CMAKE_CURRENT_SOURCE_DIR}/common/script/builtin/arrival.lua)
  add_library(starspeed_game_script STATIC common/script/lua_hooks.cpp common/script/lua_mod_loader.cpp
              common/script/lua_pages.cpp common/script/lua_species.cpp
              common/script/lua_store.cpp
              ${CMAKE_CURRENT_BINARY_DIR}/embedded_scripts.cpp)
  add_library(starspeed::game_script ALIAS starspeed_game_script)
  target_include_directories(starspeed_game_script PUBLIC ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_game_script PUBLIC starspeed::script starspeed::game_hooks starspeed::game_campaign nlohmann_json::nlohmann_json PRIVATE starspeed::lua)
  # The original games' flat world as the scripts' species fly it.
  add_library(starspeed_game_dos16_script STATIC common/script/lua_flat_fight.cpp)
  add_library(starspeed::game_dos16_script ALIAS starspeed_game_dos16_script)
  target_include_directories(starspeed_game_dos16_script PUBLIC ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_game_dos16_script PUBLIC starspeed::game_script starspeed::game_dos16_combat PRIVATE starspeed::lua)
  # The parts of the scripts' API the wide side gives (the packs' 3D scenes and rooms), and the wide
  # world as the scripts' species fly it.
  add_library(starspeed_game_wide_script STATIC common/script/lua_scene3d.cpp common/script/lua_room.cpp
              common/script/lua_wide_fight.cpp common/script/lua_wide_fields.cpp)
  add_library(starspeed::game_wide_script ALIAS starspeed_game_wide_script)
  target_include_directories(starspeed_game_wide_script PUBLIC ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_game_wide_script PUBLIC starspeed::game_script starspeed::game_wide_scenes starspeed::game_wide_layouts starspeed::game_combat_wide PRIVATE starspeed::lua)
endif()

# What a run is made of outside the screens.
add_library(starspeed_game_host STATIC common/host/game_host.cpp)
add_library(starspeed::game_host ALIAS starspeed_game_host)
target_include_directories(starspeed_game_host PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_host PUBLIC starspeed::core starspeed::ext starspeed::vfs starspeed::save starspeed::game_hooks starspeed::game_campaign starspeed::game_present)
if(TARGET starspeed::game_script)
  target_link_libraries(starspeed_game_host PRIVATE starspeed::game_script)
  target_compile_definitions(starspeed_game_host PRIVATE STARSPEED_HAVE_LUA)
endif()
# How a run of an original game goes: the release found by its files, its models drawn by the GPU
# on request, each frame of its cockpit held to a 60 Hz display's refreshes.
add_library(starspeed_game_dos16_run STATIC common/host/original_run.cpp)
add_library(starspeed::game_dos16_run ALIAS starspeed_game_dos16_run)
target_include_directories(starspeed_game_dos16_run PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_run PUBLIC starspeed::game_host starspeed::game_session starspeed::game_campaign starspeed::game_dos16_campaign starspeed::game_dos16_present starspeed::import)
# How a run of a pack goes: its manifest's module, bundled mods, data, display and saved games.
add_library(starspeed_game_wide_run STATIC common/host/pack_run.cpp)
add_library(starspeed::game_wide_run ALIAS starspeed_game_wide_run)
target_include_directories(starspeed_game_wide_run PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_run PUBLIC starspeed::game_host starspeed::game_session starspeed::game_campaign starspeed::game_wide_pack)

# Lightspeed (1990): its module and sound.
add_library(starspeed_game_lightspeed STATIC lightspeed/lightspeed_sound.cpp lightspeed/lightspeed_module.cpp lightspeed/lightspeed_front_end.cpp)
add_library(starspeed::game_lightspeed ALIAS starspeed_game_lightspeed)
target_include_directories(starspeed_game_lightspeed PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_lightspeed PUBLIC starspeed::game_sound_data starspeed::audio starspeed::vfs starspeed::game_module_common starspeed::game_originals starspeed::game_campaign starspeed::game_hooks)

add_library(starspeed_game_trade STATIC common/trade/trade.cpp common/trade/item_table.cpp common/trade/trade_components.cpp)
add_library(starspeed::game_trade ALIAS starspeed_game_trade)
target_include_directories(starspeed_game_trade PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_trade PUBLIC starspeed::core starspeed::save)

add_library(starspeed_game_survey STATIC common/survey/survey.cpp)
add_library(starspeed::game_survey ALIAS starspeed_game_survey)
target_include_directories(starspeed_game_survey PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_survey PUBLIC starspeed::core starspeed::save starspeed::game_trade)

add_library(starspeed_game_space3d STATIC common/space3d/computed_tables.cpp common/space3d/trig.cpp common/space3d/matrix.cpp common/space3d/view.cpp)
# The tables are the same on every platform only if no product and sum is fused into one rounding.
if(NOT MSVC)
    set_source_files_properties(common/space3d/computed_tables.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
else()
    set_source_files_properties(common/space3d/computed_tables.cpp PROPERTIES COMPILE_OPTIONS "/fp:precise")
endif()
add_library(starspeed::game_space3d ALIAS starspeed_game_space3d)
target_include_directories(starspeed_game_space3d PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_space3d PUBLIC starspeed::core starspeed::formats)

# How the games are drawn: the presentation's interface (the renderer and the painter of 3D models)
# and the report of the graphics in use.
add_library(starspeed_game_present STATIC common/present/presentation.cpp common/present/graphics_report.cpp)
add_library(starspeed::game_present ALIAS starspeed_game_present)
target_include_directories(starspeed_game_present PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_present PUBLIC starspeed::game_space3d starspeed::formats starspeed::render starspeed::settings)
# The original games' presentation: their software renderer of 3D models, and their models drawn by
# the GPU in the optional mode.
add_library(starspeed_game_dos16_present STATIC common/space3d/object_renderer.cpp common/present/original_presentation.cpp common/present/original_meshes.cpp)
add_library(starspeed::game_dos16_present ALIAS starspeed_game_dos16_present)
target_include_directories(starspeed_game_dos16_present PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_present PUBLIC starspeed::game_present starspeed::game_space3d starspeed::formats starspeed::render)
# The mesh painters (software and GPU) and the truecolour presentation of the packs' games.
add_library(starspeed_game_wide_present STATIC common/present/mesh_painter.cpp)
add_library(starspeed::game_wide_present ALIAS starspeed_game_wide_present)
target_include_directories(starspeed_game_wide_present PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_present PUBLIC starspeed::game_present)

add_library(starspeed_game_flight STATIC common/flight/flight_math.cpp common/flight/attitude.cpp common/flight/motion.cpp common/flight/projection.cpp common/flight/starfield.cpp common/flight/sky.cpp common/flight/radar.cpp common/flight/palette_cycle.cpp)
add_library(starspeed::game_flight ALIAS starspeed_game_flight)
target_include_directories(starspeed_game_flight PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_flight PUBLIC starspeed::core)

# What a fight is made of in either world: ship numbers, systems, shape and model, the fight's numbers and pace,
# the record of a thing in the flat world and the models' boxes, what a fight is given and what it tells.
add_library(starspeed_game_combat STATIC common/combat/ship_stats.cpp common/combat/fight_numbers.cpp common/combat/fight_pace.cpp
                                          common/combat/ship_systems.cpp common/combat/ship_shape.cpp common/combat/ship_model.cpp
                                          common/combat/fight_object.cpp common/combat/fight_environment.cpp common/combat/approach.cpp)
add_library(starspeed::game_combat ALIAS starspeed_game_combat)
target_include_directories(starspeed_game_combat PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_combat PUBLIC starspeed::core starspeed::game_flight starspeed::game_space3d starspeed::game_trade)
target_link_libraries(starspeed_game_combat PRIVATE nlohmann_json::nlohmann_json)
# The original games' fight: their world of objects, its rules, the turret and the fight's hash.
add_library(starspeed_game_dos16_combat STATIC common/combat/combat.cpp common/combat/world.cpp common/combat/turret.cpp
                                                common/combat/fight_hash.cpp common/combat/dos_fight.cpp)
add_library(starspeed::game_dos16_combat ALIAS starspeed_game_dos16_combat)
target_include_directories(starspeed_game_dos16_combat PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_combat PUBLIC starspeed::game_combat starspeed::core starspeed::game_flight starspeed::game_space3d starspeed::game_trade)
target_link_libraries(starspeed_game_dos16_combat PRIVATE nlohmann_json::nlohmann_json)

# The opening movie.
add_library(starspeed_game_opening STATIC common/opening/space_scene.cpp common/opening/space_view.cpp)
add_library(starspeed::game_opening ALIAS starspeed_game_opening)
target_include_directories(starspeed_game_opening PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_opening PUBLIC starspeed::core starspeed::game_flight starspeed::game_dos16_combat starspeed::game_present starspeed::game_dos16_present starspeed::formats)

# What the two original games share: their enemy species and the book of their ships' numbers.
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_original_world_fields.cpp "games/originals/embedded_world_fields.h"
  starspeed::games::originals::embedded_world_fields fields=${CMAKE_CURRENT_SOURCE_DIR}/originals/world_fields.json)
add_library(starspeed_game_originals STATIC ${CMAKE_CURRENT_BINARY_DIR}/embedded_original_world_fields.cpp originals/originals.cpp originals/standing.cpp originals/talk.cpp originals/events.cpp originals/combat/original_species.cpp
  originals/combat/acari.cpp originals/combat/archzeveult.cpp originals/combat/athdal.cpp originals/combat/automata.cpp originals/combat/balath.cpp originals/combat/blephar.cpp originals/combat/brood.cpp originals/combat/collector.cpp originals/combat/dacian.cpp originals/combat/didin.cpp originals/combat/dignee.cpp originals/combat/fel.cpp originals/combat/halicot.cpp originals/combat/human.cpp originals/combat/jot.cpp originals/combat/lutin.cpp originals/combat/monad.cpp originals/combat/moonchi.cpp originals/combat/rill.cpp originals/combat/second_species.cpp originals/combat/stentor.cpp originals/combat/thoth.cpp originals/combat/trajan.cpp originals/combat/venge.cpp originals/combat/vitagen.cpp originals/combat/vorc.cpp originals/combat/vort.cpp originals/combat/zeveult.cpp originals/combat/zor.cpp)
add_library(starspeed::game_originals ALIAS starspeed_game_originals)
target_include_directories(starspeed_game_originals PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_originals PUBLIC starspeed::game_combat starspeed::game_dos16_combat starspeed::game_dos16_content starspeed::game_dos16_campaign starspeed::game_dos16_present starspeed::game_dos16_screens starspeed::game_campaign starspeed::game_hooks starspeed::game_world)

# Hyperspeed (1991): its module, rules, pages, ending and sound.
add_library(starspeed_game_hyperspeed STATIC hyperspeed/hyperspeed_module.cpp hyperspeed/hyperspeed_front_end.cpp hyperspeed/colony.cpp hyperspeed/hyperspeed_pages.cpp hyperspeed/hyperspeed_rating.cpp hyperspeed/hyperspeed_ending.cpp hyperspeed/hyperspeed_events.cpp hyperspeed/hyperspeed_rules.cpp hyperspeed/hyperspeed_world.cpp hyperspeed/hyperspeed_aftermath.cpp hyperspeed/front_screens.cpp hyperspeed/briefing_screen.cpp hyperspeed/hyperspeed_sound.cpp)
add_library(starspeed::game_hyperspeed ALIAS starspeed_game_hyperspeed)
target_include_directories(starspeed_game_hyperspeed PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_hyperspeed PUBLIC starspeed::game_space3d starspeed::game_campaign starspeed::game_originals starspeed::game_sound_data)
target_link_libraries(starspeed_game_hyperspeed PUBLIC starspeed::game_screens starspeed::game_dos16_screens starspeed::game_dos16_content starspeed::game_dos16_present starspeed::game_module_common starspeed::game_hooks starspeed::import starspeed::formats starspeed::vfs starspeed::audio)

# The common module: the front end's requests and the catalogue of the campaign's screens.
add_library(starspeed_game_module_common STATIC common/module/common_module.cpp common/module/front_end_requests.cpp common/module/campaign_catalog.cpp)
add_library(starspeed::game_module_common ALIAS starspeed_game_module_common)
target_include_directories(starspeed_game_module_common PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_module_common PUBLIC starspeed::game_sequence starspeed::game_hooks starspeed::game_host starspeed::game_campaign)

# A pack's game: its content and rules read from its files, and the screens it withholds.
add_library(starspeed_game_wide_pack STATIC common/pack/pack_content.cpp common/pack/pack_game.cpp common/pack/withheld_screens.cpp)
add_library(starspeed::game_wide_pack ALIAS starspeed_game_wide_pack)
target_include_directories(starspeed_game_wide_pack PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_pack PUBLIC starspeed::game_campaign starspeed::game_campaign_text starspeed::game_wide_layouts starspeed::game_wide_present)
target_link_libraries(starspeed_game_wide_pack PRIVATE nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

# The pack module: a pack run on no game's module.
add_library(starspeed_game_pack_module STATIC common/pack/pack_module.cpp common/pack/pack_front_end.cpp)
add_library(starspeed::game_pack_module ALIAS starspeed_game_pack_module)
target_include_directories(starspeed_game_pack_module PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_pack_module PUBLIC starspeed::game_module_common starspeed::game_wide_pack starspeed::game_campaign starspeed::game_hooks)

# The Long Ebb's module.
add_library(starspeed_game_long_ebb STATIC long_ebb/long_ebb_fights.cpp long_ebb/long_ebb_module.cpp long_ebb/long_ebb_rules.cpp long_ebb/long_ebb_talk.cpp
  long_ebb/long_ebb_story.cpp long_ebb/long_ebb_gauntlet.cpp long_ebb/long_ebb_ending.cpp)
add_library(starspeed::game_long_ebb ALIAS starspeed_game_long_ebb)
target_include_directories(starspeed_game_long_ebb PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_long_ebb PUBLIC starspeed::game_pack_module starspeed::game_campaign starspeed::game_hooks starspeed::game_combat_wide)

# The built-in modules: the table of the common one and each game's.
add_library(starspeed_game_modules STATIC builtin_modules.cpp)
add_library(starspeed::game_modules ALIAS starspeed_game_modules)
target_include_directories(starspeed_game_modules PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_modules PUBLIC starspeed::game_module_common starspeed::game_pack_module starspeed::game_lightspeed starspeed::game_hyperspeed starspeed::game_long_ebb
                      starspeed::game_sequence starspeed::game_hooks starspeed::game_host starspeed::game_campaign starspeed::game_originals starspeed::game_dos16_campaign starspeed::game_dos16_present
                      starspeed::game_dos16_screens starspeed::game_wide_view starspeed::game_wide_campaign starspeed::game_dos16_run starspeed::game_wide_run)
if(TARGET starspeed::game_wide_script)
  target_link_libraries(starspeed_game_modules PUBLIC starspeed::game_dos16_script starspeed::game_wide_script)
  target_compile_definitions(starspeed_game_modules PRIVATE STARSPEED_HAVE_LUA)
endif()

# The wide world: whole-number maths (exact roots, a sine table, an arctangent, Q30 rotation matrices), contacts and the world itself.
add_library(starspeed_game_combat_wide STATIC common/combat/wide/wide_math.cpp common/combat/wide/contact.cpp common/combat/wide/gyro.cpp common/combat/wide/wide_impulse.cpp common/combat/wide/wide_gravity.cpp common/combat/wide/wide_tug.cpp common/combat/wide/manifold.cpp common/combat/wide/wide_world.cpp common/combat/wide/wide_fight.cpp)
add_library(starspeed::game_combat_wide ALIAS starspeed_game_combat_wide)
target_include_directories(starspeed_game_combat_wide PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_combat_wide PUBLIC starspeed::game_combat)

# The layers of the libraries checked (cmake/layers.cmake), and each target's sources written for the include test.
include(layers)
starspeed_check_layers(${PROJECT_BINARY_DIR}/layer_sources.txt)
