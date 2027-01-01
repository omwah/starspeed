# The wide side: the wide world and the libraries only the packs' games run on (layer wide, cmake/layers.cmake).

# The wide world: whole-number maths (exact roots, a sine table, an arctangent, Q30 rotation matrices), contacts and the world itself.
add_library(starspeed_game_combat_wide STATIC combat/wide_math.cpp combat/contact.cpp combat/gyro.cpp combat/wide_impulse.cpp combat/wide_gravity.cpp combat/wide_tug.cpp combat/manifold.cpp combat/wide_world.cpp combat/wide_ports.cpp combat/wide_fight.cpp combat/wide_alliance.cpp)
add_library(starspeed::game_combat_wide ALIAS starspeed_game_combat_wide)
target_include_directories(starspeed_game_combat_wide PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_combat_wide PUBLIC starspeed::game_combat)

# The mesh painters (software and GPU) and the truecolour presentation of the packs' games.
add_library(starspeed_game_wide_present STATIC present/mesh_painter.cpp present/mesh_pose.cpp present/ball_picture.cpp present/particles.cpp
    present/surface_looks.cpp present/mouth_pose.cpp present/figure_painter.cpp)
add_library(starspeed::game_wide_present ALIAS starspeed_game_wide_present)
target_include_directories(starspeed_game_wide_present PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_present PUBLIC starspeed::game_present starspeed::wide_formats)

# The motions of bodies and models in whole numbers, and how a model stands at a moment of them: what the 3D scenes
# and the flight both move their models by.
add_library(starspeed_game_wide_tracks STATIC scene3d/scene3d_track.cpp scene3d/track_poses.cpp)
add_library(starspeed::game_wide_tracks ALIAS starspeed_game_wide_tracks)
target_include_directories(starspeed_game_wide_tracks PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_tracks PUBLIC starspeed::game_combat_wide starspeed::game_wide_present)

# The wide world's views: its fight view and painter, the cockpit of its fights, the cinematic camera, the scenery, the
# blows' and bursts' effects.
add_library(starspeed_game_wide_view STATIC screens/wide_combat_screen.cpp screens/combat_screen_wide.cpp screens/wide_marks.cpp screens/wide_fight_parts_maker.cpp screens/fight_view_wide.cpp screens/real_turns.cpp screens/cinematic_camera.cpp screens/free_camera.cpp screens/film_camera.cpp screens/free_input.cpp screens/photo.cpp screens/smoothed_places.cpp screens/port_readout.cpp
    screens/render_clock.cpp screens/view_banner.cpp screens/wide_view_painter.cpp screens/outside_view.cpp
  screens/scenery_sun.cpp screens/scenery_models.cpp screens/view_lights.cpp screens/flight_particles.cpp screens/flight_moves.cpp screens/system_look.cpp screens/hit_effects.cpp screens/burst_effects.cpp screens/drive_burn.cpp screens/blow_art.cpp)
add_library(starspeed::game_wide_view ALIAS starspeed_game_wide_view)
target_include_directories(starspeed_game_wide_view PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_view PUBLIC starspeed::game_screens starspeed::game_combat_screen starspeed::game_combat_wide starspeed::game_wide_present starspeed::game_wide_tracks)

# The readers of a pack's own files (layouts, sprites, meshes, its palette, its manifest).
add_library(starspeed_game_wide_layouts STATIC
    supply/dialogue_json.cpp supply/hit_boxes_json.cpp supply/viewer_json.cpp supply/stand_ins_json.cpp supply/cockpit_content_json.cpp
    supply/mesh_content.cpp supply/flight_moves_json.cpp supply/flipbook_scene.cpp supply/sprite_json.cpp supply/sprite_ase.cpp
    supply/pack_palette.cpp supply/pack_colours.cpp supply/starting_goods_json.cpp supply/trade_refusals_json.cpp supply/system_view_layout_json.cpp
    supply/boxes_layout_json.cpp supply/body_layout_json.cpp supply/place_encounter_json.cpp supply/encounter_base.cpp supply/encounter_numbers_json.cpp supply/cinematic_layout_json.cpp supply/talk_layout_json.cpp
    supply/ports_json.cpp
    supply/lighting_json.cpp
    supply/star_map_json.cpp
    supply/textures_json.cpp
    supply/chart_layout_json.cpp screens/cockpit_layout_json.cpp
    pack/pack_manifest.cpp pack/json_kinds.cpp pack/window_layout_json.cpp pack/font_atlas.cpp
    pack/pilot_json.cpp)
add_library(starspeed::game_wide_layouts ALIAS starspeed_game_wide_layouts)
target_include_directories(starspeed_game_wide_layouts PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_layouts PUBLIC starspeed::game_screens starspeed::game_sequence starspeed::game_animation starspeed::game_trade starspeed::formats starspeed::wide_formats starspeed::vfs)
target_link_libraries(starspeed_game_wide_layouts PRIVATE nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

# Sprites made from 3D models, for the pack tool and the studio.
add_library(starspeed_game_model_sprite STATIC present/model_sprite.cpp)
add_library(starspeed::game_model_sprite ALIAS starspeed_game_model_sprite)
target_include_directories(starspeed_game_model_sprite PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_model_sprite PUBLIC starspeed::game_wide_layouts starspeed::game_wide_present)

# The 3D scenes and the rooms packs can script.
add_library(starspeed_game_wide_scenes STATIC
    scene3d/scene3d_set.cpp scene3d/scene3d_world.cpp
    scene3d/scene3d_camera.cpp scene3d/scene3d_director.cpp scene3d/scene3d_screen.cpp
    scene3d/scene3d_between.cpp scene3d/scene3d_emitters.cpp scene3d/scene3d_poses.cpp scene3d/scene3d_hold.cpp
    room/room_base.cpp room/room_set.cpp room/room_director.cpp room/room_state.cpp room/walkable.cpp room/room_screen.cpp room/room_particles.cpp room/people_look.cpp room/window_glass.cpp room/full_colour.cpp room/words_font.cpp room/room_figure.cpp room/live_pictures.cpp room/live_speaker.cpp)
add_library(starspeed::game_wide_scenes ALIAS starspeed_game_wide_scenes)
target_include_directories(starspeed_game_wide_scenes PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_scenes PUBLIC starspeed::game_screens starspeed::game_wide_view starspeed::game_wide_layouts starspeed::game_wide_present
                      starspeed::game_wide_tracks starspeed::game_combat_wide starspeed::game_ui starspeed::game_sequence starspeed::game_animation starspeed::game_present starspeed::input starspeed::render starspeed::audio)
target_link_libraries(starspeed_game_wide_scenes PRIVATE nlohmann_json::nlohmann_json)

# A pack's game: its content and rules read from its files, and the screens it withholds.
add_library(starspeed_game_wide_pack STATIC pack/pack_content.cpp pack/data_schema.cpp pack/pack_game.cpp pack/withheld_screens.cpp pack/palette_pictures.cpp)
add_library(starspeed::game_wide_pack ALIAS starspeed_game_wide_pack)
target_include_directories(starspeed_game_wide_pack PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_pack PUBLIC starspeed::game_campaign starspeed::game_campaign_text starspeed::game_wide_layouts starspeed::game_wide_present starspeed::wide_formats)
target_link_libraries(starspeed_game_wide_pack PRIVATE starspeed::game_wide_scenes nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

# What the wide side gives the campaign: the packs' 3D scenes and rooms (and the walk, which plays them).
add_library(starspeed_game_wide_campaign STATIC campaign/campaign_scene3d.cpp campaign/campaign_room.cpp campaign/wide_campaign.cpp
    module/screen_walk.cpp)
add_library(starspeed::game_wide_campaign ALIAS starspeed_game_wide_campaign)
target_include_directories(starspeed_game_wide_campaign PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_campaign PUBLIC starspeed::game_campaign starspeed::game_module_common starspeed::game_wide_pack starspeed::game_wide_scenes starspeed::game_wide_layouts starspeed::game_wide_view starspeed::game_combat_wide)
target_link_libraries(starspeed_game_wide_campaign PRIVATE nlohmann_json::nlohmann_json)

# The pack module: a pack run on no game's module.
add_library(starspeed_game_pack_module STATIC pack/pack_module.cpp pack/pack_front_end.cpp)
add_library(starspeed::game_pack_module ALIAS starspeed_game_pack_module)
target_include_directories(starspeed_game_pack_module PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_pack_module PUBLIC starspeed::game_module_common starspeed::game_wide_pack starspeed::game_campaign starspeed::game_hooks)

# How a run of a pack goes: its manifest's module, bundled mods, data, display and saved games.
add_library(starspeed_game_wide_run STATIC host/pack_run.cpp)
add_library(starspeed::game_wide_run ALIAS starspeed_game_wide_run)
target_include_directories(starspeed_game_wide_run PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_wide_run PUBLIC starspeed::game_host starspeed::game_session starspeed::game_campaign starspeed::game_wide_pack)

if(TARGET starspeed::game_script)
  # The parts of the scripts' API the wide side gives (the packs' 3D scenes and rooms), and the wide
  # world as the scripts' species fly it.
  add_library(starspeed_game_wide_script STATIC script/lua_scene3d.cpp script/lua_room.cpp script/lua_flight.cpp
              script/lua_wide_fight.cpp script/lua_wide_fields.cpp)
  add_library(starspeed::game_wide_script ALIAS starspeed_game_wide_script)
  target_include_directories(starspeed_game_wide_script PUBLIC ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_game_wide_script PUBLIC starspeed::game_script starspeed::game_wide_scenes starspeed::game_wide_layouts starspeed::game_combat_wide PRIVATE starspeed::lua)
endif()
