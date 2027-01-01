include(embed_text)
add_library(starspeed_game_animation STATIC common/animation/animation_system.cpp common/animation/sprite.cpp common/animation/speech.cpp common/animation/packed_picture.cpp)
add_library(starspeed::game_animation ALIAS starspeed_game_animation)
target_include_directories(starspeed_game_animation PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_animation PUBLIC starspeed::core starspeed::content)

starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_world_fields.cpp "games/common/world/embedded_world_fields.h"
  starspeed::games::common::embedded_world_fields layout=${CMAKE_CURRENT_SOURCE_DIR}/common/world/world_fields.json)
add_library(starspeed_game_world STATIC common/world/components.cpp common/world/world_save.cpp common/world/world_fields.cpp common/world/system_layout.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_world_fields.cpp)
add_library(starspeed::game_world ALIAS starspeed_game_world)
target_include_directories(starspeed_game_world PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_world PUBLIC starspeed::content starspeed::save EnTT::EnTT nlohmann_json::nlohmann_json)

add_library(starspeed_game_ui STATIC common/ui/ui.cpp common/ui/screen.cpp common/ui/quit_prompt.cpp common/ui/talk_boxes.cpp common/ui/scroll_bar.cpp common/ui/controls.cpp common/ui/control_draw.cpp common/ui/control_theme.cpp common/ui/control_schemes.cpp common/ui/colour_places.cpp)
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
# The original games' sound drivers described as data (games/dos16/audio), with each game's tables and scripts
# embedded: the library is made here, where the games may be named.
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_sound.cpp "games/dos16/audio/embedded_sound.h"
  starspeed::games::sound_data::embedded lightspeed=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/sound.json hyperspeed=${CMAKE_CURRENT_SOURCE_DIR}/hyperspeed/sound.json
  lightspeed_mt32=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/mt32.json hyperspeed_mt32=${CMAKE_CURRENT_SOURCE_DIR}/hyperspeed/mt32.json)
add_library(starspeed_game_sound_data STATIC dos16/audio/sound_data.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_sound.cpp)
add_library(starspeed::game_sound_data ALIAS starspeed_game_sound_data)
target_include_directories(starspeed_game_sound_data PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_sound_data PUBLIC starspeed::core starspeed::audio starspeed::dos16_audio nlohmann_json::nlohmann_json)
add_library(starspeed_game_dialog STATIC common/dialog/dialog.cpp)
add_library(starspeed::game_dialog ALIAS starspeed_game_dialog)
target_include_directories(starspeed_game_dialog PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dialog PUBLIC starspeed::content starspeed::core nlohmann_json::nlohmann_json)

add_library(starspeed_game_controls STATIC common/controls/original_flight_controls.cpp common/controls/quick_flight_controls.cpp
  common/controls/catalog.cpp)
add_library(starspeed::game_controls ALIAS starspeed_game_controls)
target_include_directories(starspeed_game_controls PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_controls PUBLIC starspeed::input starspeed::game_flight)

# The built-in pictures of a pack's default pages (common/art), as they are in their files.
file(GLOB builtin_art RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/common/art CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/common/art/*/*.png)
set(builtin_art_specs "")
foreach(name IN LISTS builtin_art)
  list(APPEND builtin_art_specs "${name}=${CMAKE_CURRENT_SOURCE_DIR}/common/art/${name}")
endforeach()
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_art.cpp "games/common/art/builtin_art.h"
  starspeed::games::art::builtin_file ${builtin_art_specs})

# The screens both kinds of game use (menus, pages, the cockpit's parts). The combat screen, the
# original games' fight view and opening screen (games/dos16), and the wide world's views (games/wide) are their own
# targets.
add_library(starspeed_game_screens STATIC common/screens/screens.cpp common/screens/chart_view.cpp common/screens/chart_screen.cpp common/screens/chart_space.cpp common/screens/chart_overlay.cpp common/screens/drawn_entries.cpp common/screens/star_map_view.cpp common/screens/star_map_dots.cpp common/screens/default_pages.cpp common/screens/default_trade_screen.cpp common/screens/default_system_page.cpp common/screens/page_draw.cpp common/art/builtin_art.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_art.cpp common/screens/trade_lines.cpp common/screens/trade_extras.cpp common/screens/status_screen.cpp common/screens/cockpit_menu.cpp common/screens/cockpit_menu_controls.cpp common/screens/mod_page.cpp common/screens/credits_screen.cpp common/screens/file_dialog.cpp common/screens/cockpit_panel.cpp common/screens/cockpit_instruments.cpp common/screens/fight_view_shapes.cpp common/screens/pilot_screen.cpp
  common/screens/animated_scene.cpp common/screens/intro_screen.cpp common/screens/slide_screen.cpp common/screens/animation_screen.cpp common/screens/trade_page.cpp common/screens/trade_page_record.cpp common/screens/engine_room.cpp common/screens/translator_view.cpp common/screens/translator_captions.cpp common/screens/talk_host.cpp common/screens/live_call.cpp common/screens/sprite_colour.cpp common/screens/sprite_draw.cpp
  common/supply/model_moves.cpp common/screens/engine_room_layout.cpp common/screens/cockpit_layout.cpp common/screens/cockpit_compositor.cpp common/screens/cockpit_view.cpp common/screens/window_backdrop.cpp common/screens/controls_test.cpp common/screens/control_skin_json.cpp common/screens/form_json.cpp common/screens/form_view.cpp)
add_library(starspeed::game_screens ALIAS starspeed_game_screens)
target_include_directories(starspeed_game_screens PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_screens PUBLIC starspeed::game_ui starspeed::game_world starspeed::game_dialog starspeed::game_trade starspeed::game_survey starspeed::game_animation starspeed::game_present starspeed::game_space3d starspeed::game_flight starspeed::game_controls starspeed::game_combat starspeed::formats starspeed::game_sequence)
target_link_libraries(starspeed_game_screens PRIVATE nlohmann_json::nlohmann_json starspeed::lodepng)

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

# The benchmark: its sequences, the timed run of one, the results and the scores. (What was built is
# written into a header at each build, so that a result names the source it measured.)
set(benchmark_build_header ${CMAKE_CURRENT_BINARY_DIR}/benchmark_build/benchmark_build.h)
add_custom_target(starspeed_benchmark_build
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DOUT=${benchmark_build_header}
          -DVERSION=${PROJECT_VERSION} -DCONFIG=$<CONFIG> -P ${PROJECT_SOURCE_DIR}/cmake/benchmark_build.cmake
  BYPRODUCTS ${benchmark_build_header} VERBATIM)
add_library(starspeed_game_benchmark STATIC common/benchmark/stats.cpp common/benchmark/sequence_json.cpp
            common/benchmark/plan.cpp common/benchmark/run.cpp common/benchmark/report.cpp
            common/benchmark/set_files.cpp common/benchmark/compare.cpp)
add_library(starspeed::game_benchmark ALIAS starspeed_game_benchmark)
add_dependencies(starspeed_game_benchmark starspeed_benchmark_build)
target_include_directories(starspeed_game_benchmark PUBLIC ${PROJECT_SOURCE_DIR}
                           PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/benchmark_build)
target_link_libraries(starspeed_game_benchmark PUBLIC starspeed::game_session starspeed::sim starspeed::core
                      starspeed::input nlohmann_json::nlohmann_json)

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
# Text both kinds of game read: the ending's report and text, the words of a game's files.
add_library(starspeed_game_campaign_text STATIC common/campaign/ending_report.cpp common/campaign/ending_text.cpp common/supply/words_json.cpp common/supply/pack_data.cpp)
add_library(starspeed::game_campaign_text ALIAS starspeed_game_campaign_text)
target_include_directories(starspeed_game_campaign_text PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_campaign_text PUBLIC starspeed::core starspeed::vfs starspeed::content starspeed::game_trade)
target_link_libraries(starspeed_game_campaign_text PRIVATE nlohmann_json::nlohmann_json)

# The campaign both kinds of game run on.
add_library(starspeed_game_campaign STATIC common/campaign/subsystem.cpp common/campaign/campaign.cpp common/campaign/campaign_screens.cpp common/campaign/campaign_chart.cpp common/campaign/campaign_events.cpp common/campaign/campaign_encounters.cpp common/campaign/encounter_numbers.cpp common/campaign/campaign_talk.cpp common/campaign/campaign_compared.cpp common/campaign/campaign_view_adapter.cpp common/campaign/ship_mirror.cpp common/campaign/campaign_save.cpp common/campaign/save_points.cpp common/campaign/new_game.cpp common/campaign/save_description.cpp
    common/campaign/talk_events.cpp common/campaign/conquest.cpp common/campaign/travel.cpp common/campaign/default_rules.cpp common/campaign/game_data_files.cpp common/campaign/built_behaviours_json.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_game_data.cpp common/campaign/species.cpp
    common/campaign/ending_canvas.cpp common/campaign/ending_screen.cpp common/campaign/settings_menu.cpp
    common/campaign/ending_layout.cpp
    common/campaign/named_screens.cpp
    common/campaign/screen_parts.cpp
    common/campaign/pause_menu.cpp
    common/campaign/practice_menus.cpp
    common/campaign/campaign_scene_requests.cpp
    common/campaign/campaign_calls.cpp)
add_library(starspeed::game_campaign ALIAS starspeed_game_campaign)
target_include_directories(starspeed_game_campaign PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_campaign PUBLIC starspeed::game_sequence starspeed::game_survey starspeed::game_dialog_data starspeed::game_animation starspeed::game_screens starspeed::game_combat_screen starspeed::game_session
                      starspeed::game_campaign_text starspeed::formats starspeed::vfs starspeed::save starspeed::audio starspeed::game_hooks)
target_link_libraries(starspeed_game_campaign PRIVATE nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

# What code outside the campaign sees of it (headers).
add_library(starspeed_game_hooks INTERFACE)
add_library(starspeed::game_hooks ALIAS starspeed_game_hooks)
target_include_directories(starspeed_game_hooks INTERFACE ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_hooks INTERFACE nlohmann_json::nlohmann_json starspeed::ext starspeed::content starspeed::core starspeed::vfs starspeed::audio starspeed::game_screens starspeed::game_ui starspeed::game_controls starspeed::game_combat starspeed::game_trade EnTT::EnTT)

# Mods written in Lua (where the program is built with it).
if(TARGET starspeed::script)
  # (The scripts the program carries, which any game's scripts may `require` as `starspeed.<name>`.)
  starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_scripts.cpp "games/common/script/builtin_scripts.h"
    starspeed::games::script::builtin_script starspeed/arrival.lua=${CMAKE_CURRENT_SOURCE_DIR}/common/script/builtin/arrival.lua
    starspeed/behaviours.lua=${CMAKE_CURRENT_SOURCE_DIR}/common/script/builtin/behaviours.lua
    starspeed/phases.lua=${CMAKE_CURRENT_SOURCE_DIR}/common/script/builtin/phases.lua
    starspeed/movements.lua=${CMAKE_CURRENT_SOURCE_DIR}/common/script/builtin/movements.lua
    starspeed/timeline.lua=${CMAKE_CURRENT_SOURCE_DIR}/common/script/builtin/timeline.lua)
  add_library(starspeed_game_script STATIC common/script/lua_hooks.cpp common/script/lua_mod_loader.cpp common/script/fleet_ships_told.cpp
              common/script/lua_pages.cpp common/script/lua_species.cpp
              common/script/lua_store.cpp
              ${CMAKE_CURRENT_BINARY_DIR}/embedded_scripts.cpp)
  add_library(starspeed::game_script ALIAS starspeed_game_script)
  target_include_directories(starspeed_game_script PUBLIC ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_game_script PUBLIC starspeed::script starspeed::game_hooks starspeed::game_campaign nlohmann_json::nlohmann_json PRIVATE starspeed::lua)
endif()

# The original games' side and the wide side: the libraries of each (games/dos16, games/wide).
add_subdirectory(dos16)
add_subdirectory(wide)

# What a run is made of outside the screens.
add_library(starspeed_game_host STATIC common/host/game_host.cpp)
add_library(starspeed::game_host ALIAS starspeed_game_host)
target_include_directories(starspeed_game_host PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_host PUBLIC starspeed::core starspeed::ext starspeed::vfs starspeed::save starspeed::game_hooks starspeed::game_campaign starspeed::game_present)
if(TARGET starspeed::game_script)
  target_link_libraries(starspeed_game_host PRIVATE starspeed::game_script)
  target_compile_definitions(starspeed_game_host PRIVATE STARSPEED_HAVE_LUA)
endif()

# Lightspeed (1990): its module and sound.
add_library(starspeed_game_lightspeed STATIC lightspeed/lightspeed_sound.cpp lightspeed/lightspeed_module.cpp lightspeed/lightspeed_front_end.cpp)
add_library(starspeed::game_lightspeed ALIAS starspeed_game_lightspeed)
target_include_directories(starspeed_game_lightspeed PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_lightspeed PUBLIC starspeed::game_sound_data starspeed::audio starspeed::dos16_audio starspeed::vfs starspeed::game_module_common starspeed::game_originals starspeed::game_campaign starspeed::game_hooks)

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

add_library(starspeed_game_flight STATIC common/flight/flight_math.cpp common/flight/attitude.cpp common/flight/motion.cpp common/flight/projection.cpp common/flight/starfield.cpp common/flight/sky.cpp common/flight/radar.cpp common/flight/palette_cycle.cpp)
add_library(starspeed::game_flight ALIAS starspeed_game_flight)
target_include_directories(starspeed_game_flight PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_flight PUBLIC starspeed::core)

# What a fight is made of in either world: ship numbers, systems, shape and model, the fight's numbers and pace,
# the models' boxes, what a fight is given and what it tells.
add_library(starspeed_game_combat STATIC common/combat/ship_stats.cpp common/combat/fight_numbers.cpp common/combat/fight_world.cpp common/combat/fight_pace.cpp
                                          common/combat/ship_systems.cpp common/combat/ship_shape.cpp common/combat/ship_model.cpp
                                          common/combat/hit_boxes.cpp common/combat/fleet_ships.cpp common/combat/built_behaviours.cpp common/combat/fight_environment.cpp common/combat/approach.cpp)
add_library(starspeed::game_combat ALIAS starspeed_game_combat)
target_include_directories(starspeed_game_combat PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_combat PUBLIC starspeed::core starspeed::game_flight starspeed::game_space3d starspeed::game_trade)
target_link_libraries(starspeed_game_combat PRIVATE nlohmann_json::nlohmann_json)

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
target_link_libraries(starspeed_game_hyperspeed PUBLIC starspeed::game_space3d starspeed::game_campaign starspeed::game_originals starspeed::game_sound_data starspeed::dos16_audio starspeed::dos16_formats)
target_link_libraries(starspeed_game_hyperspeed PUBLIC starspeed::game_screens starspeed::game_dos16_screens starspeed::game_dos16_content starspeed::game_dos16_present starspeed::game_module_common starspeed::game_hooks starspeed::import starspeed::formats starspeed::vfs starspeed::audio)

# The common module: the front end's requests and the catalogue of the campaign's screens.
add_library(starspeed_game_module_common STATIC common/module/common_module.cpp common/module/front_end_requests.cpp common/module/campaign_catalog.cpp)
add_library(starspeed::game_module_common ALIAS starspeed_game_module_common)
target_include_directories(starspeed_game_module_common PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_module_common PUBLIC starspeed::game_sequence starspeed::game_hooks starspeed::game_host starspeed::game_campaign)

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

# The layers of the libraries checked (cmake/layers.cmake), and each target's sources written for the include test.
include(layers)
starspeed_check_layers(${PROJECT_BINARY_DIR}/layer_sources.txt)
