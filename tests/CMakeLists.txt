include(GoogleTest)

# (The program is optimised with STARSPEED_FAST_CHECKS; the tests' own code compiles faster as it is.)
if(STARSPEED_FAST_CHECKS AND NOT MSVC)
  add_compile_options(-O0)
endif()

# The unit tests, one program for each layer of the libraries (cmake/layers.cmake), so that the link shows each side
# needs no other: starspeed_core_tests links only the core, starspeed_dos16_tests the core and the original games'
# side, starspeed_wide_tests the core and the wide side (the configure checks it, starspeed_check_layered_programs);
# starspeed_unit_tests holds those that need both sides or the table of built-in modules. The tests' names are the
# same in whichever program holds them. The tests of the original games' side, and those that load no module beside
# them, run with the places named as the original games name them (original_names_environment.cpp).
set(starspeed_core_test_libraries
  starspeed::core starspeed::ext starspeed::vfs starspeed::content starspeed::sim starspeed::input
  starspeed::settings starspeed::formats starspeed::lodepng starspeed::render starspeed::game_animation
  starspeed::audio starspeed::game_world starspeed::game_ui starspeed::game_dialog starspeed::game_screens
  starspeed::game_session starspeed::game_trade starspeed::game_survey starspeed::game_space3d starspeed::game_flight
  starspeed::game_present starspeed::game_controls starspeed::game_combat starspeed::game_hooks
  starspeed::game_campaign starspeed::game_sequence starspeed::game_host starspeed_platform_codes
  starspeed::game_benchmark tomlplusplus::tomlplusplus GTest::gtest_main)
set(starspeed_dos16_test_libraries
  starspeed::port_files starspeed::dos16_sim starspeed::dos16_formats starspeed::dos16_audio starspeed::import
  starspeed::game_sound_data starspeed::game_dos16_combat starspeed::game_dos16_present starspeed::game_dos16_content
  starspeed::game_dos16_campaign starspeed::game_opening starspeed::game_originals starspeed::game_hyperspeed)
set(starspeed_wide_test_libraries
  starspeed::wide_formats starspeed::game_combat_wide starspeed::game_wide_view starspeed::game_wide_present
  starspeed::game_wide_layouts starspeed::game_wide_pack starspeed::game_wide_scenes starspeed::game_wide_campaign
  starspeed::game_pack_module starspeed::game_long_ebb)
add_executable(starspeed_core_tests
  smoke/boot_smoke_test.cpp unit/sim_clock_test.cpp unit/frame_pacing_test.cpp unit/wrap_test.cpp unit/fixed_test.cpp
  unit/rng_test.cpp unit/registry_test.cpp unit/event_bus_test.cpp unit/mod_test.cpp
  unit/vfs_test.cpp unit/content_test.cpp unit/sim_test.cpp unit/render_test.cpp unit/animation_test.cpp
  unit/mt32_synth_test.cpp unit/mt32_music_test.cpp unit/sound_switch_test.cpp unit/save_test.cpp
  unit/game_ui_test.cpp unit/screens_test.cpp unit/trade_test.cpp unit/survey_test.cpp unit/flight_test.cpp
  unit/conversation_graphs_test.cpp unit/audio_read_test.cpp unit/midi_read_test.cpp unit/game_data_list_test.cpp
  unit/input_test.cpp unit/settings_test.cpp unit/platform_codes_test.cpp unit/flight_controls_test.cpp
  unit/hooks_test.cpp unit/words_test.cpp unit/program_words_test.cpp unit/two_plane_test.cpp unit/dissolve_test.cpp
  unit/graphics_report_test.cpp unit/sound_mixing_test.cpp unit/sequence_test.cpp unit/sky_test.cpp
  unit/benchmark_test.cpp unit/controls_test.cpp)
add_executable(starspeed_dos16_tests original_names_environment.cpp
  unit/world_fields_test.cpp # (links only the core, but reads the places by the names the original games give them)
  unit/species_makers_test.cpp unit/formats_test.cpp unit/detect_test.cpp unit/opl_test.cpp
  unit/adlib_sequencer_test.cpp unit/mt32_sequencer_test.cpp unit/space3d_test.cpp unit/combat_test.cpp
  unit/fight_hash_test.cpp unit/dialog_test.cpp unit/manifest_test.cpp unit/export_test.cpp unit/opening_test.cpp
  unit/old_names_test.cpp unit/game_data_test.cpp unit/seams_test.cpp unit/cue_map_test.cpp unit/fine_font_test.cpp
  unit/ending_reckoner_test.cpp)
add_executable(starspeed_wide_tests
  unit/save_description_test.cpp unit/png_read_test.cpp unit/gltf_read_test.cpp unit/item_table_test.cpp
  unit/species_layout_test.cpp unit/campaign_subsystem_test.cpp unit/save_points_test.cpp unit/save_sections_test.cpp
  unit/trade_layout_test.cpp unit/window_pages_test.cpp)
target_link_libraries(starspeed_core_tests PRIVATE ${starspeed_core_test_libraries})
target_link_libraries(starspeed_dos16_tests PRIVATE ${starspeed_core_test_libraries} ${starspeed_dos16_test_libraries})
target_link_libraries(starspeed_wide_tests PRIVATE ${starspeed_core_test_libraries} ${starspeed_wide_test_libraries})
foreach(side core dos16 wide)
  target_include_directories(starspeed_${side}_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(starspeed_${side}_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
  starspeed_copy_runtime_dlls(starspeed_${side}_tests)
  set_property(GLOBAL APPEND PROPERTY STARSPEED_LAYERED_PROGRAMS "starspeed_${side}_tests=${side}")
endforeach()

add_executable(starspeed_unit_tests
  original_names_environment.cpp
  unit/species_registration_test.cpp unit/pack_test.cpp unit/fight_numbers_test.cpp unit/ship_model_test.cpp
  unit/rule_numbers_test.cpp unit/system_layout_test.cpp unit/subsystem_absence_test.cpp unit/mesh_painter_test.cpp
  unit/pack_front_end_test.cpp unit/engine_room_layout_test.cpp unit/cockpit_layout_test.cpp
  unit/ending_layout_test.cpp unit/talk_layout_test.cpp unit/display_test.cpp unit/original_meshes_test.cpp
  unit/run_policy_test.cpp unit/paint_threads_test.cpp)
target_include_directories(starspeed_unit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(starspeed_unit_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(starspeed_unit_tests PRIVATE starspeed::core starspeed::ext starspeed::vfs starspeed::content starspeed::sim starspeed::dos16_sim starspeed::input starspeed::settings starspeed::formats starspeed::lodepng starspeed::import starspeed::port_files starspeed::render starspeed::game_animation starspeed::audio starspeed::game_world starspeed::game_ui starspeed::game_dialog starspeed::game_screens starspeed::game_session starspeed::game_trade starspeed::game_survey starspeed::game_space3d starspeed::game_flight starspeed::game_present starspeed::game_dos16_present starspeed::game_controls starspeed::game_combat starspeed::game_opening starspeed::game_hooks starspeed::game_campaign starspeed::game_hyperspeed starspeed::game_originals starspeed::game_sequence starspeed::game_modules starspeed::game_host starspeed_platform_codes tomlplusplus::tomlplusplus GTest::gtest_main)
starspeed_copy_runtime_dlls(starspeed_unit_tests)
# The system view's layout record.
target_sources(starspeed_unit_tests PRIVATE unit/system_view_test.cpp)
target_sources(starspeed_unit_tests PRIVATE unit/model_pictures_test.cpp) # the pictures in a model: a JPEG read, a damaged one refused, one that cannot be used named
target_sources(starspeed_unit_tests PRIVATE unit/model_motion_test.cpp) # what moves in a model: parts, skins and clips read, damaged ones told of, where a clip has each part, a posed model drawn as one made so, in software and on a GPU
target_sources(starspeed_wide_tests PRIVATE unit/flight_moves_test.cpp) # what models do in flight: a set's movements read, run, begun by what happens and by a script, their marks
target_sources(starspeed_wide_tests PRIVATE unit/wide_port_test.cpp) # a docking port's clamp: the drawing in, the hold on a turning body, the release
target_sources(starspeed_wide_tests PRIVATE unit/cinematic_layout_test.cpp) # the cinematic views' layout record: reading, refusals, warnings, schema and docs
target_sources(starspeed_wide_tests PRIVATE unit/cinematic_camera_test.cpp) # the cinematic views' camera: each motion at set ticks, chase lag, flyby, framing, keeping out of hulls, shake, determinism, edges of the world
target_sources(starspeed_wide_tests PRIVATE unit/film_camera_test.cpp) # a recording's camera: a take made into keys, its file and refusals
if(TARGET starspeed::platform)
  # the files that go with a recording: the start folder, a replay's copy of the saved games
  target_sources(starspeed_wide_tests PRIVATE unit/recording_files_test.cpp ../app/starspeed/recording_files.cpp)
  target_link_libraries(starspeed_wide_tests PRIVATE starspeed::platform)
endif()
target_sources(starspeed_unit_tests PRIVATE unit/wide_view_painter_test.cpp) # the wide view's painter: the fight's pictures as they were drawn before it was taken out of the combat screen, a window for any body's view, a world of bodies placed by hand drawn with no screen, one cinematic view read alone
target_sources(starspeed_wide_tests PRIVATE unit/scene3d_test.cpp) # 3D scenes without a script: the set file, the motions, the world, what a scene is at each tick
target_sources(starspeed_unit_tests PRIVATE unit/cinematic_view_test.cpp) # the cinematic views in a wide fight: the key and its cycle, the picture (the world only), look-only and steer, shots that come by themselves, the ship lost, the fight unchanged
target_sources(starspeed_core_tests PRIVATE unit/frame_test.cpp) # a frame told in layers: the mesh layer and its passes, the planes under and over it, and the software executor's picture, byte for byte as drawn at once
target_sources(starspeed_core_tests PRIVATE unit/present_copies_test.cpp) # the picture into the texture and the GPU layer over the target without their copies, byte for byte as with them
target_sources(starspeed_core_tests PRIVATE unit/frame_stages_test.cpp) # the stages of drawing and presenting a picture, measured for the readout and the log
target_sources(starspeed_core_tests PRIVATE unit/refresh_grid_test.cpp) # the display's refreshes found from the presents that waited for them, on a clock moved by hand: locking, the refresh a picture is shown at, a display off its stated rate, and pictures drawn for it moving evenly however late the loop woke
target_sources(starspeed_dos16_tests PRIVATE unit/frame_cadence_test.cpp) # the original games' cockpit held 4 refreshes a frame at 60 Hz, on a clock moved by hand: the rule, every phase of the ticks against the refreshes before and after, displays a little off 60 Hz, other rates untouched
target_sources(starspeed_core_tests PRIVATE unit/display_clock_test.cpp) # the main loop's clock on a clock moved by hand: the part of the tick a picture is drawn at, even at 60, 144 and 30 pictures a second, missed refreshes, a stall, the ticks the same with and without drawing between them
target_sources(starspeed_wide_tests PRIVATE unit/between_ticks_test.cpp) # what a picture between the ticks keeps: the parts of a unit of a wide fight's places, a mesh placed by them, the dust seen from the eye as drawn; nothing changed at a tick
target_sources(starspeed_wide_tests PRIVATE unit/render_clock_test.cpp) # the steady clock the views from outside the ship are drawn by: an even speed at any display rate and order of frames, never back, never past the newest frame, after a pause and a stall
target_sources(starspeed_wide_tests PRIVATE unit/view_banner_test.cpp) # the name banner flashed when a view comes up: its time, its corner, its shadow and outline, its fade
target_sources(starspeed_unit_tests PRIVATE unit/cockpit_view_test.cpp unit/full_colour_cockpit_test.cpp unit/cockpit_colours_test.cpp) # the cockpit's picture in full colour under its live parts
target_sources(starspeed_unit_tests PRIVATE unit/page_draw_test.cpp) # what those pages are drawn with, and the pictures built into the program
target_sources(starspeed_unit_tests PRIVATE unit/default_pages_test.cpp) # the pages a pack gets for the screens it gives no layout for
target_sources(starspeed_wide_tests PRIVATE unit/talk_boxes_test.cpp) # the talk page's boxes on their own, and the boxes of a pack's 3D scenes (layouts/boxes.json)
target_sources(starspeed_core_tests PRIVATE unit/pack_quickstart_test.cpp) # the pack quickstart page: its size, links, paths and key codes
target_sources(starspeed_wide_tests PRIVATE unit/chart_layout_test.cpp) # the chart's layout record
target_sources(starspeed_wide_tests PRIVATE unit/star_map_look_test.cpp) # how it looks: content/star_map.json, its schema, the shapes, pictures and automatic colours, and the rules' warnings, dimming and tide on it
target_sources(starspeed_wide_tests PRIVATE unit/star_map_test.cpp) # the star map in three dimensions: its sums, how it moves, smoothed lines, and what the keys, the pointer and a gamepad do on the chart
target_sources(starspeed_wide_tests PRIVATE unit/dialogue_json_test.cpp) # a conversation's words in JSON
target_sources(starspeed_core_tests PRIVATE unit/dialog_schema_test.cpp) # the schemas of a conversation's graph and index, against the shipped files
target_sources(starspeed_wide_tests PRIVATE unit/flipbook_scene_test.cpp) # a scene of frames shown in turn
target_sources(starspeed_unit_tests PRIVATE unit/sprite_test.cpp) # sprites: the player, the reader, the drawing, and a talk's speaker that is one, through the talk pages
target_sources(starspeed_unit_tests PRIVATE unit/speech_test.cpp) # the mouth of one who speaks a line: when it moves, when it is shut, letters of any alphabet
target_sources(starspeed_unit_tests PRIVATE unit/room_test.cpp) # rooms: the set file, the room as it is played, and the example's lamp wheel through its screens
target_sources(starspeed_unit_tests PRIVATE unit/lua_form_test.cpp) # the scripts' forms (ss.page, kind "form"): what is asked and told, the reader, what is refused, small-trade's order book played, saved and replayed
target_sources(starspeed_unit_tests PRIVATE unit/room_walk_test.cpp) # walking in rooms: walkable areas and the shortest way (with a fuzz), actors, the set file's walking, the captain of small-trade's lamp wheel room
target_sources(starspeed_unit_tests PRIVATE unit/room_exits_test.cpp) # rooms entered by entries and left by exits, saved in and loaded back into, the trade page over a room, room_state:, the Settings' Rooms keys
target_sources(starspeed_unit_tests PRIVATE unit/room_windows_test.cpp) # the windows of rooms: the set file's record, a view laid on a pane and cut to its glass
target_sources(starspeed_unit_tests PRIVATE unit/text_variables_test.cpp) # the variables that hold text through small-trade copied: a talk and a script setting and testing them, a save and a load, replays
target_sources(starspeed_unit_tests PRIVATE unit/journey_picture_test.cpp) # the pictures as a journey begins from a cockpit's chart: all of one size
target_sources(starspeed_unit_tests PRIVATE unit/room_example_test.cpp) # the example pack small-rooms played by its recordings through its real screens: every part of the sprite and room layer, a save and a load
target_sources(starspeed_unit_tests PRIVATE unit/room_speech_test.cpp) # speech in rooms: words over who says them, the choice strip, a talk shown in a room or as a menu
target_sources(starspeed_wide_tests PRIVATE unit/pack_colours_test.cpp) # a pack's colours by name: the file, its refusals, the game's palette made of it, the menus' picture and the built-in set
target_sources(starspeed_wide_tests PRIVATE unit/colour_places_test.cpp) # colours given as red, green and blue or by name: read, put in entries, and drawn on each kind of screen
target_sources(starspeed_wide_tests PRIVATE unit/sprite_ase_test.cpp) # sprites drawn in Aseprite: the reader against the same sprite as JSON, refusals, files cut short or spoilt, the import's text
target_sources(starspeed_wide_tests PRIVATE unit/model_sprite_test.cpp) # sprites drawn from a 3D model: clips as frames and tags, the ways, the moments, refusals
target_link_libraries(starspeed_wide_tests PRIVATE starspeed::game_model_sprite)
target_sources(starspeed_wide_tests PRIVATE unit/live_speaker_test.cpp) # a talk's speaker that is a 3D model: its scene file, its mouth, its face and where it stands
target_sources(starspeed_wide_tests PRIVATE unit/room_models_test.cpp) # 3D models in 2D rooms: their set file, walking, turning, clips, mouths, what is held, saves and pictures
target_link_libraries(starspeed_wide_tests PRIVATE starspeed::game_wide_scenes)
target_sources(starspeed_wide_tests PRIVATE unit/wide_turned_box_test.cpp) # hit boxes turned about their own middle
target_sources(starspeed_wide_tests PRIVATE unit/wide_hull_test.cpp) # a body of scenery with hit boxes and a docking place
target_sources(starspeed_wide_tests PRIVATE unit/particles_test.cpp) # particles: worked out, their limits, drawn by the processor, their files
target_sources(starspeed_wide_tests PRIVATE unit/glass_test.cpp) # see-through glass: the looks, the panes, their drawing by the processor
target_sources(starspeed_wide_tests PRIVATE unit/room_particles_test.cpp) # the particles of rooms: the set file's emitters, the air, their limits, the depth line, the player's choice
target_sources(starspeed_wide_tests PRIVATE unit/room_people_test.cpp) # how the people of rooms are drawn: their shadows, what lies over and under them, who has none
target_sources(starspeed_unit_tests PRIVATE unit/room_full_colour_test.cpp) # rooms over a backdrop in full colour: its pixels unchanged, what is drawn over it, a game of 256 colours
target_sources(starspeed_unit_tests PRIVATE unit/new_game_test.cpp) # where a new game starts (rules/new_game.json): the file, each kind of place, the room with nothing under it, a save in it
target_sources(starspeed_unit_tests PRIVATE unit/sprite_full_colour_test.cpp) # sprites in full colour: their soft shadows, sizes, dyes, and what is refused
target_sources(starspeed_unit_tests PRIVATE unit/room_words_test.cpp) # the size of a room's words: as large as on the game's pages, in the example packs' rooms
target_sources(starspeed_wide_tests PRIVATE unit/lighting_test.cpp) # a surface's colour and content/lighting.json
target_sources(starspeed_wide_tests PRIVATE unit/textures_test.cpp) # patterns and markings on models: their files, laid on faces, drawn by the processor
target_sources(starspeed_wide_tests PRIVATE unit/ports_json_test.cpp) # the docking ports' record, a body's list of ports and several ports in the wide world
target_sources(starspeed_wide_tests PRIVATE unit/ship_content_test.cpp) # the boxes, meshes and tables a pack gives
target_sources(starspeed_core_tests PRIVATE unit/recording_test.cpp unit/vfs_allow_test.cpp) # recorded input, replay and state hashes
target_sources(starspeed_dos16_tests PRIVATE unit/dos_fight_test.cpp) # the fight behind an interface: the original world driven through it
target_sources(starspeed_unit_tests PRIVATE unit/fight_sim_reads_test.cpp) # what a fight is read for through the interface
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_test.cpp) # The Long Ebb, started from its directory
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_rules_test.cpp) # its rules and files
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_talk_test.cpp) # its conversations
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_captions_test.cpp) # its captions and their review
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_new_pilot_test.cpp) # the pilot a new game asks for: the page by keys, pad and pointer, what is kept, the name in the words
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_live_call_test.cpp) # a talk held over the live cockpit
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_cockpit_trade_test.cpp) # deals made with the cockpit under the page
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_menu_pages_test.cpp) # Settings and Pause as controls
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_fights_test.cpp) # its fights
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_behaviours_test.cpp) # how its fleets' ships behave, and small-flight's: as the scripts that had it all in them did, with any values, and what is refused
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_gnat_test.cpp) # its gnat: it reaches the ship it is sent at in every fleet
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_feel_test.cpp) # how its fights feel: launches clear the tug, bumps rebound, ships are far
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_hold_test.cpp) # how its ships come out of a ram: the attitude hold ends the tumble in a time the torque gives, and the tug's goes with its power and its switch
target_sources(starspeed_wide_tests PRIVATE ../games/long_ebb/tests/long_ebb_controls_test.cpp) # the Long Ebb's fight keys: thrusters, the throttle's second pair, the moved actions told apart by Alt or Ctrl, the originals' keys unchanged
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_thrust_test.cpp) # how the tug flies by thrust: the assist stops it in about the old frames, off it coasts, and the key says so in the pack's words
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_speed_test.cpp) # how fast the tug flies: its times to the bases and its stops, measured in the wide world, with the speed switch off and on
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_flight_path_test.cpp) # its cockpit shows where the tug really goes: the flight path marker under the sight, and the slider of the true speed
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_mass_test.cpp) # its masses, and bumps between the very light and the very heavy
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_turret_test.cpp) # its blaster turret: bolts, damage, sound, range, the target mark and a gnat let go from it
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_cockpit_test.cpp) # its cockpit: lights, bars, the target display, a launched craft's view
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_cinematic_test.cpp) # its cinematic views: the file, the cycle, the cameras and a picture of each view
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_hail_test.cpp) # a fleet met on a journey: hail, pay, bluff, fight
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_dropout_test.cpp) # a fleet that attacks is in view from the drop out of the drive
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_story_test.cpp) # its story: the days, the tide, the oath, the Log and three play-throughs
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_events_test.cpp) # the events a script hears in it, and what it asks for
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_moments_test.cpp) # the game's moments a script hears in it, in order, and not on a load
# (These two reach the scripts' loader, so they are built only with Lua.)
if(TARGET starspeed::lua)
  target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_scene3d_test.cpp) # 3D scenes in it: asked for, skipped, waiting for a fight, gone with a game left, the same each time
  target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_scene3d_moments_test.cpp) # 3D scenes placed at its moments: before, after, instead; once; from a talk
endif()
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_scenes_test.cpp) # its own 3D scenes in a game played through: the ark at Harbour, the first departure, each first sight, home with a loan
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_boarding_test.cpp) # going aboard the ark on foot from the docked tug, and back
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_bridge_test.cpp) # the ark's bridge as a room: the first visit, every thing in it, and the desk before the pilot and behind
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_fight_events_test.cpp) # what a script hears of a fight as its step goes: the blows and the enemies destroyed, the fight the same
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_world_events_test.cpp) # what it tells scripts of talks, trade, mining, the ship, the standings and the systems, once each and not on a load
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_items_test.cpp) # what its items do: pods mine, craft and buoys launch, plating takes the hits
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_pacing_test.cpp) # how long its fights last, flown with the keys
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_pace_test.cpp) # the one number that makes its fights faster, and nothing passing through anything at the highest of it
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_timing_test.cpp) # how long a whole run takes a player
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_journeys_test.cpp) # the endings reached by journeys, their days and fuel, and Harbour arrived at on the days of the run
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_star_map_test.cpp) # its star map in three dimensions: every journey as many legs as it was, the turning, the view from above, and the heights of a game saved before
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_extras_test.cpp) # its Extras menu: the ship viewer and practice combat
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_practice_test.cpp) # its practice engine room and the fights flown with that tug
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_surplus_test.cpp) # what each part past a new tug's count gives in a fight
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_mouse_test.cpp) # the mouse steering its fights under the quick controls: finely, a pixel never lost, the same at the same ticks
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_drawn_turn_test.cpp) # the ships of its fights drawn between the ticks turned as they are where they are drawn, the shield's boxes kept
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_flight_lights_test.cpp) # how its flight is lit: the sun and the lamps, shots and blasts, the same fight at every choice
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_flight_particles_test.cpp) # the particles of its flight: trails, leaks, bursts, the same fight at every choice
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_sockets_test.cpp) # a kind of part for each socket, saves from before, and the tug at its best speed
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_added_part_test.cpp) # a part and goods added to it without pictures: shown, fitted, knocked out and saved
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_gunner_test.cpp) # the Gunner that works the turret by itself, the hornet left behind and the Warden's gift
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_wingman_test.cpp) # the Wingman that flies a hornet by itself, and the wager that gives it
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_wingman_tug_test.cpp) # the Wingman holding the tug while a hornet is flown
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_smoke_test.cpp) # a random walk of keys and talks
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_screens_test.cpp) # no screen of a journey is left a bare picture
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_playtest_test.cpp) # what the owner met on playing: highlight, unvisited systems, fly, ship view, Escape on the chart
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_saving_test.cpp) # saving and loading a run with the keys a player uses
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_encounter_test.cpp) # the encounters met on arriving, and the last copies
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_placed_ships_test.cpp) # ships an encounter places one by one, of one species or several
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_encounter_numbers_test.cpp) # what an encounter changes while it is on
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_flow_test.cpp) # the play flow around the cockpit: chart pointer, journey, arrival, probe, scan, talks
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_tide_test.cpp) # the Ebb's stages: the Log key, approaching, stranded and drowned systems, the console's warnings, the chart's marks
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_keepsakes_test.cpp) # the loans shown in the engine room while they are aboard, and the console's line when each comes
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_hull_test.cpp) # the tug's hull: where hits land, its wear, saving, plating, Harbour, the cockpit's plate and the tug destroyed
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_arrival_test.cpp) # Harbour does nothing, and says nothing, until the tug has arrived
target_sources(starspeed_wide_tests PRIVATE unit/scenery_keys_test.cpp) # a system's bodies: the pack keys that place the world and its sun (the flat discs' keys passed over), and the sun's direction in whole numbers
target_sources(starspeed_wide_tests PRIVATE unit/scenery_models_test.cpp) # a system's bodies as models: their axes and turn, how they are lit, and the pack keys
target_sources(starspeed_unit_tests PRIVATE unit/wide_math_test.cpp) # the wide world's whole-number maths: roots, sine, arctangent, matrices
target_link_libraries(starspeed_unit_tests PRIVATE starspeed::game_combat_wide)
target_sources(starspeed_wide_tests PRIVATE unit/wide_centre_spin_test.cpp) # a spinning body turns about its centre of mass: the straight line of the centre, the attitude, the turn that is asked for, the eye
target_sources(starspeed_wide_tests PRIVATE unit/wide_manifold_test.cpp) # contact points and part masses: a manifold of the patch two hulls share, a body at rest on another, boxes that weigh what the model gives, a body that loses a box
target_sources(starspeed_wide_tests PRIVATE unit/wide_gyro_test.cpp) # gyroscopic terms: a body with unequal moments precesses, keeps its energy and angular momentum, flips about its middle axis
target_sources(starspeed_wide_tests PRIVATE unit/wide_gravity_test.cpp) # gravity: scenery and bodies pull by Newtons law, the part below a fine unit adds up
target_sources(starspeed_wide_tests PRIVATE unit/wide_impulse_test.cpp) # momentum of shots, blasts and recoil
target_sources(starspeed_wide_tests PRIVATE unit/wide_launch_model_test.cpp) # the model a launched craft is drawn as and tested with: named by its kind, else the fight's own
target_sources(starspeed_wide_tests PRIVATE unit/wide_recall_test.cpp) # the craft leash and the recall into the bay: the console line once, the approach, the dock, the cancel and the timeout
target_sources(starspeed_wide_tests PRIVATE unit/wide_turret_test.cpp) # the wide turret: reach, cone, the beats, the hit one time in four, the pack damage, off by default
target_sources(starspeed_wide_tests PRIVATE unit/wide_strikes_test.cpp) # the blows that struck, kept for the screen: where, what they did; the nudge; off by default
target_sources(starspeed_wide_tests PRIVATE unit/drive_burn_test.cpp) # the burn of a ship's drive: the flame behind each glow, its length by the level, its flicker, a glow that burns whole
target_sources(starspeed_unit_tests PRIVATE unit/hit_effects_test.cpp) # what a blow shows where it struck: flashes by weapon and result, in the cockpit and a craft view, the marks on the window and how they fade, the shake by damage, the switch, the pack file
target_sources(starspeed_wide_tests PRIVATE unit/wide_energy_damage_test.cpp) # damage by the energy a ram takes out of the pair
target_sources(starspeed_wide_tests PRIVATE unit/wide_hold_test.cpp) # the attitude hold: a ship's steering stops its spin at a limited torque, tied to its mass, the player's power and switch
target_sources(starspeed_wide_tests PRIVATE unit/wide_scenery_test.cpp) # scenery in the wide world: bodies with a place and a size, solid to ships as a sphere they slide along, never a target, struck or removed
target_sources(starspeed_wide_tests PRIVATE unit/wide_sky_test.cpp) # the sky of the wide world: bodies at true size and distance outside the integer space, pulling by the same law, not solid
target_sources(starspeed_wide_tests PRIVATE unit/wide_thrust_test.cpp) # the player's thrust and flight assist: a velocity of its own, pushed by engines scaled by the working power cells, the throttle a speed (assist on) or a thrust setting (off)
target_sources(starspeed_wide_tests PRIVATE unit/wide_thruster_test.cpp) # the maneuvering thrusters: sway and heave push the velocity along the ship's own axes by a force over the mass, roll adds spin about the nose, all scaled by the power cells and stopped at their top speed
target_sources(starspeed_wide_tests PRIVATE unit/wide_craft_thruster_test.cpp) # the thrusters of the flown craft: sway, heave and surge push its velocity by the pack's own numbers, ease in and fade as the tug's do, roll adds spin, only the craft flown is pushed
target_sources(starspeed_wide_tests PRIVATE unit/wide_rigid_contact_test.cpp) # the rigid bump of the contacts: the contact point's velocity, the rotational effective mass, the inertia about the centre of mass; momentum, energy and mirror laws
target_sources(starspeed_wide_tests PRIVATE unit/wide_contact_test.cpp) # the wide world's contacts: box overlap, shots, bumps, damage
target_sources(starspeed_wide_tests PRIVATE unit/wide_world_test.cpp) # the wide world: bodies, motion, inertia, bumps, shots and the rules of a fight
target_sources(starspeed_wide_tests PRIVATE unit/wide_fight_test.cpp) # the wide fight behind the interface and what is seen of it
target_sources(starspeed_wide_tests PRIVATE unit/wide_free_eye_test.cpp) # the free eye of a wide fight: a view from outside every ship that changes what is drawn and nothing of the fight
target_sources(starspeed_unit_tests PRIVATE unit/drive_sound_test.cpp) # the spindrive's hum: begun with the rush, faded as it ends, the fall once, nothing without the cues
target_sources(starspeed_unit_tests PRIVATE unit/drive_warning_test.cpp) # a warning of a fleet near in the drive: the line, the klaxon, the probe, the engaging and the passing, its state for a save
target_sources(starspeed_wide_tests PRIVATE unit/fight_world_test.cpp) # the flag that puts fights in the wide world: its file, its refusals, and a headless fight in each world
target_sources(starspeed_unit_tests PRIVATE unit/fight_world_screen_test.cpp unit/fight_world_picture_test.cpp) # the flag that puts fights in the wide world: its file, its refusals, and a headless fight in each world
target_sources(starspeed_wide_tests PRIVATE unit/fleet_ships_test.cpp) # the ships and fleets a pack gives the peoples it fights: the file, its refusals, what the power of the player's ship comes to
target_sources(starspeed_wide_tests PRIVATE unit/wide_fight_limits_test.cpp) # the wide fight over time: golden hashes, a copy mid-fight, a recorded walk played twice, saves around a fight, a speed measure (off by default)
target_sources(starspeed_unit_tests PRIVATE unit/wide_fight_determinism_test.cpp unit/wide_fight_replay_test.cpp unit/wide_fight_bench_test.cpp) # the wide fight over time: golden hashes, a copy mid-fight, a recorded walk played twice, saves around a fight, a speed measure (off by default)
if(TARGET starspeed::lua)
  target_sources(starspeed_unit_tests PRIVATE unit/lua_wide_test.cpp) # a mod's species in a wide fight: fight, its objects' fields and a fight flown by Lua
endif()
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_clip_test.cpp) # what blows and bursts show stays in the view: every view's panel and a craft's frame are untouched
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_burst_test.cpp) # a destroyed ship's burst: it plays, goes on with the ship, ends, and is only drawn
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_pins_test.cpp) # its fights flown with a fixed script, their objects and pictures hashed
target_sources(starspeed_unit_tests PRIVATE ../games/long_ebb/tests/long_ebb_frames_test.cpp) # its pictures and the example packs', made from the frame told in layers, byte for byte as drawn at once
target_sources(starspeed_unit_tests PRIVATE unit/pack_own_data_test.cpp) # a pack on no module brings its own species, clusters, who is met, prices, talk prices and rules as files; a pack on a module of the program does not
# (Each program's tests carry its layer as a label, "both" for starspeed_unit_tests': `ctest -L dos16` runs the
# original games' side's tests, with the tests that read their files, `ctest -L wide` the wide side's and the packs'.)
foreach(side core dos16 wide)
  gtest_discover_tests(starspeed_${side}_tests PROPERTIES LABELS ${side})
endforeach()
gtest_discover_tests(starspeed_unit_tests PROPERTIES LABELS both)
if(TARGET starspeed::lua)
  target_sources(starspeed_core_tests PRIVATE unit/lua_vm_test.cpp unit/lua_runtime_test.cpp unit/lua_thread_test.cpp)
  target_link_libraries(starspeed_core_tests PRIVATE starspeed::lua starspeed::script)
  target_link_libraries(starspeed_unit_tests PRIVATE starspeed::lua starspeed::script)
  target_sources(starspeed_unit_tests PRIVATE unit/lua_mod_test.cpp unit/pack_game_test.cpp)
  target_link_libraries(starspeed_unit_tests PRIVATE starspeed::game_script)
endif()

if(TARGET starspeed::platform)
  add_executable(starspeed_platform_tests platform_headless_test.cpp)
  target_link_libraries(starspeed_platform_tests PRIVATE starspeed::platform SDL3::SDL3 GTest::gtest_main)
  starspeed_copy_runtime_dlls(starspeed_platform_tests)
  gtest_discover_tests(starspeed_platform_tests)
  if(STARSPEED_GPU)
    # (Skipped with a message where there is no GPU; STARSPEED_REQUIRE_GPU=1 makes that a failure.)
    add_executable(starspeed_gpu_tests gpu_test.cpp)
    target_include_directories(starspeed_gpu_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(starspeed_gpu_tests PRIVATE starspeed::platform starspeed::game_present starspeed::game_wide_present
                          starspeed::game_flight starspeed::game_space3d SDL3::SDL3 GTest::gtest_main)
    starspeed_copy_runtime_dlls(starspeed_gpu_tests)
    gtest_discover_tests(starspeed_gpu_tests)
    # The GPU executor of a frame told in layers: its pictures against the software executor's
    # (made-up frames, and every frame the packs' frame tests make), what it sends, the picture
    # shown on a target, the overlay, the pointer's mapping, the window made the GPU's own; and the
    # original games' 320x200 pictures of indices (from the player's copies where STARSPEED_DATA
    # names them), their scaling and their 4:3 shape.
    add_executable(starspeed_gpu_frame_tests gpu_frames_test.cpp gpu_original_frames_test.cpp gpu_original_models_test.cpp
                   ../games/long_ebb/tests/long_ebb_gpu_frames_test.cpp)
    target_include_directories(starspeed_gpu_frame_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(starspeed_gpu_frame_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    get_target_property(unit_test_libraries starspeed_unit_tests LINK_LIBRARIES)
    target_link_libraries(starspeed_gpu_frame_tests PRIVATE ${unit_test_libraries} starspeed::platform SDL3::SDL3)
    starspeed_copy_runtime_dlls(starspeed_gpu_frame_tests)
    gtest_discover_tests(starspeed_gpu_frame_tests DISCOVERY_MODE PRE_TEST)
  endif()
endif()

add_executable(starspeed_asset_tests assets/asset_decode_test.cpp)
target_link_libraries(starspeed_asset_tests PRIVATE starspeed::game_animation starspeed::formats starspeed::import starspeed::vfs GTest::gtest_main)
starspeed_copy_runtime_dlls(starspeed_asset_tests)
gtest_discover_tests(starspeed_asset_tests DISCOVERY_MODE PRE_TEST PROPERTIES LABELS dos16)

add_executable(starspeed_slice_tests original_names_environment.cpp assets/slice_test.cpp assets/hyperspeed_slice_test.cpp assets/shipped_data_test.cpp assets/flight_controls_slice_test.cpp assets/walk_test.cpp assets/host_test.cpp assets/fight_pins_test.cpp assets/fight_events_test.cpp assets/fight_pictures_test.cpp assets/cadence_loop_test.cpp)
target_link_libraries(starspeed_slice_tests PRIVATE starspeed::game_host starspeed::game_modules starspeed::game_combat starspeed::game_space3d starspeed::import starspeed::game_trade starspeed::game_campaign starspeed::game_originals starspeed::game_lightspeed starspeed::game_hyperspeed starspeed::game_sound_data starspeed::sim starspeed::dos16_sim starspeed::ext starspeed::vfs starspeed::formats GTest::gtest_main)
target_compile_definitions(starspeed_slice_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(starspeed_slice_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
starspeed_copy_runtime_dlls(starspeed_slice_tests)
# The launcher run as a program (its headless ways: replay, the list of files a run may read).
target_sources(starspeed_slice_tests PRIVATE assets/launcher_test.cpp)
target_compile_definitions(starspeed_slice_tests PRIVATE STARSPEED_LAUNCHER="$<TARGET_FILE:starspeed>")
add_dependencies(starspeed_slice_tests starspeed)
if(TARGET starspeed::game_script)
  target_compile_definitions(starspeed_slice_tests PRIVATE STARSPEED_HAVE_LUA)
endif()
gtest_discover_tests(starspeed_slice_tests DISCOVERY_MODE PRE_TEST PROPERTIES LABELS dos16)

# The lint that keeps the original games' species out of the shared code.
if(UNIX)
  add_test(NAME lint.species_names COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/lint/species_names_test.sh ${PROJECT_SOURCE_DIR})
endif()

# The Long Ebb's economy, solved by search from its own rule files: every ending is reachable in time
# (needs python3), its layouts are what the script that lays them out writes, and the seven pictures of
# its system page are there, of the page's size and on the game's palette, and the star compass's sheet has every
# frame its cuts name, each needle pointing where its number says (all skipped while they are Git LFS pointers).
if(UNIX)
  add_test(NAME long_ebb.economy_solver COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/solve_economy.py --strict --game ${PROJECT_SOURCE_DIR}/games/long_ebb)
  add_test(NAME long_ebb.no_json_key_twice COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/check_json_keys.py ${PROJECT_SOURCE_DIR}/games/long_ebb)
  add_test(NAME long_ebb.layouts_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/layouts.py --check)
  add_test(NAME long_ebb.box_coverage COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/box_coverage.py --check)
  set_tests_properties(long_ebb.box_coverage PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME long_ebb.log_words_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/log_words.py --check)
  add_test(NAME long_ebb.bridge_files_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/bridge_room.py --check ${PROJECT_SOURCE_DIR}/games/long_ebb)
  add_test(NAME long_ebb.system_pictures COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/check_ledger_pictures.py --systems)
  set_tests_properties(long_ebb.system_pictures PROPERTIES SKIP_RETURN_CODE 77)
  add_test(NAME long_ebb.compass_pictures COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/check_ledger_pictures.py --compass)
  set_tests_properties(long_ebb.compass_pictures PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The Long Ebb's recordings: each of the pack's form, not clipped, at its level and starting and ending on
# zero, and the drive's sounds within their lengths and joining one another (the loop's end and its start
# among them) with no step larger than those inside the loop. Needs python3 with numpy; skipped without
# numpy and while the recordings are LFS pointers.
if(UNIX)
  add_test(NAME long_ebb.sound_levels COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 ${PROJECT_SOURCE_DIR}/games/long_ebb/tools/check_levels.py)
  set_tests_properties(long_ebb.sound_levels PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The wide world's tables are what the script that computes them writes (needs python3).
if(UNIX)
  add_test(NAME wide_tables_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/tools/wide_tables.py --check)
endif()

# The Aseprite files the sprite tests read are what the script that writes them writes (needs python3).
if(UNIX)
  add_test(NAME aseprite_fixtures_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/tools/aseprite_fixtures.py --check)
endif()

# The pack tool (its checks, its ledger and its scaffold; the scaffold started in the launcher).
add_executable(starspeed_pack_tool_tests unit/pack_tool_test.cpp unit/data_schema_test.cpp unit/pack_format_test.cpp unit/pack_check_text_test.cpp unit/example_pack_test.cpp unit/chart_mode_check_test.cpp unit/cinematic_check_test.cpp unit/pack_picture_test.cpp unit/pack_picture_check_test.cpp unit/pack_cuts_check_test.cpp unit/pack_sprite_check_test.cpp unit/pack_sprite_render_test.cpp unit/pack_room_check_test.cpp unit/mt32_pack_check_test.cpp unit/json_kinds_test.cpp unit/pack_folders_test.cpp unit/scene3d_check_test.cpp unit/controls_page_test.cpp unit/control_schemes_test.cpp unit/pack_form_check_test.cpp unit/ports_check_test.cpp unit/lighting_check_test.cpp unit/models_check_test.cpp unit/textures_check_test.cpp ../games/long_ebb/tests/long_ebb_pack_test.cpp ../games/long_ebb/tests/long_ebb_encounter_check_test.cpp)
target_include_directories(starspeed_pack_tool_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(starspeed_pack_tool_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
                           STARSPEED_LAUNCHER="$<TARGET_FILE:starspeed>")
target_link_libraries(starspeed_pack_tool_tests PRIVATE starspeed::pack_tool starspeed::game_campaign starspeed::game_screens starspeed::wide_formats starspeed::render starspeed::input starspeed::formats starspeed::core nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus GTest::gtest_main)
add_dependencies(starspeed_pack_tool_tests starspeed)
starspeed_copy_runtime_dlls(starspeed_pack_tool_tests)
gtest_discover_tests(starspeed_pack_tool_tests PROPERTIES LABELS wide)

# The pack tool's room import (a room's set file from a Tiled map) and its preview picture, with a fuzz of mutated
# maps; apart from the launcher, so that it builds alone (as under the sanitizers).
add_executable(starspeed_room_import_tests unit/pack_room_import_test.cpp)
target_include_directories(starspeed_room_import_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(starspeed_room_import_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(starspeed_room_import_tests PRIVATE starspeed::pack_tool starspeed::game_campaign starspeed::formats starspeed::core nlohmann_json::nlohmann_json GTest::gtest_main)
starspeed_copy_runtime_dlls(starspeed_room_import_tests)
gtest_discover_tests(starspeed_room_import_tests PROPERTIES LABELS wide)

# small-trade's Tiled map of its store room is what the script that writes it writes (needs python3).
if(UNIX)
  add_test(NAME small_trade_tiled_rooms_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/packs/examples/small-trade/tools/tiled_rooms.py --check)
endif()

# small-rooms' Tiled maps of its three rooms and its ledger are what the scripts that write them write (needs python3).
if(UNIX)
  add_test(NAME small_rooms_tiled_rooms_are_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/packs/examples/small-rooms/tools/tiled_rooms.py --check)
  add_test(NAME small_rooms_ledger_is_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/packs/examples/small-rooms/tools/ledger.py --check)
endif()

# So is small-outpost's ledger.
if(UNIX)
  add_test(NAME small_outpost_ledger_is_as_written COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 python3 -I ${PROJECT_SOURCE_DIR}/packs/examples/small-outpost/tools/ledger.py --check)
endif()

# The MT-32 render tool (its arguments and files; a render only where the player's own ROMs are named).
add_executable(starspeed_mt32_render_tests unit/mt32_render_test.cpp)
target_include_directories(starspeed_mt32_render_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(starspeed_mt32_render_tests PRIVATE starspeed::mt32_render_tool starspeed::formats starspeed::core GTest::gtest_main)
starspeed_copy_runtime_dlls(starspeed_mt32_render_tests)
gtest_discover_tests(starspeed_mt32_render_tests)

# `starspeed --walk` and the reason `--ending` gives (the launcher is run on copies of a fixture pack).
add_executable(starspeed_pack_walk_tests unit/pack_walk_test.cpp)
target_include_directories(starspeed_pack_walk_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(starspeed_pack_walk_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
                           STARSPEED_LAUNCHER="$<TARGET_FILE:starspeed>")
target_link_libraries(starspeed_pack_walk_tests PRIVATE starspeed::core GTest::gtest_main)
add_dependencies(starspeed_pack_walk_tests starspeed)
starspeed_copy_runtime_dlls(starspeed_pack_walk_tests)
gtest_discover_tests(starspeed_pack_walk_tests PROPERTIES LABELS wide)

# `starspeed --benchmark` run as a program on a copy of an example pack (where the program is built with SDL3, which
# the benchmark needs, and with Lua, which the example's script needs).
if(TARGET starspeed::platform AND TARGET starspeed::lua)
  add_executable(starspeed_benchmark_tests unit/benchmark_run_test.cpp)
  target_include_directories(starspeed_benchmark_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(starspeed_benchmark_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
                             STARSPEED_LAUNCHER="$<TARGET_FILE:starspeed>")
  target_link_libraries(starspeed_benchmark_tests PRIVATE starspeed::core nlohmann_json::nlohmann_json GTest::gtest_main)
  add_dependencies(starspeed_benchmark_tests starspeed)
  starspeed_copy_runtime_dlls(starspeed_benchmark_tests)
  gtest_discover_tests(starspeed_benchmark_tests PROPERTIES LABELS wide)
endif()

# The layers of the libraries (cmake/layers.cmake): no file includes a header of a layer it may not reach,
# and the configure-time check of the links fails where it should.
add_test(NAME layers.includes COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
         -DMANIFEST=${PROJECT_BINARY_DIR}/layer_sources.txt -P ${PROJECT_SOURCE_DIR}/cmake/check_layer_includes.cmake)
foreach(case ok forbidden genex stale unlayered misplaced interface_source genex_source program_crosses)
  add_test(NAME layers.links_${case}
           COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_SOURCE_DIR}/layers -B ${CMAKE_CURRENT_BINARY_DIR}/layers_${case}
                   -G ${CMAKE_GENERATOR} -DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
                   -DCASE=${case} -DSTARSPEED_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake)
endforeach()
set_tests_properties(layers.links_genex PROPERTIES
  PASS_REGULAR_EXPRESSION "game_dos16 \\(dos16\\) links through a generator expression the check cannot read" FAIL_REGULAR_EXPRESSION "layers fixture: passed")
# (The include test on its fixture: an include of the wide side from the original games' side, in angle
# brackets, in quotes and from a piece included into a source (.inc), fails it, and so does a wide game's
# test including the original games' side; that test's include of the top does not.)
add_test(NAME layers.includes_fixture COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/layers/includes
         -DMANIFEST=${CMAKE_CURRENT_SOURCE_DIR}/layers/includes/manifest.txt -DKNOWN=${CMAKE_CURRENT_SOURCE_DIR}/layers/includes/known.txt
         -P ${PROJECT_SOURCE_DIR}/cmake/check_layer_includes.cmake)
set_tests_properties(layers.includes_fixture PROPERTIES
  PASS_REGULAR_EXPRESSION "games/long_ebb/tests/t\\.cpp \\(wide\\) includes games/dos16/d\\.h \\(dos16\\).*games/originals/a\\.cpp \\(dos16\\) includes games/wide/combat/w\\.h.*games/originals/b\\.cpp \\(dos16\\) includes games/wide/combat/w\\.h.*games/originals/c\\.inc \\(dos16\\) includes games/wide/combat/w\\.h"
  FAIL_REGULAR_EXPRESSION "includes checked;builtin_modules")
set_tests_properties(layers.links_ok PROPERTIES PASS_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_forbidden PROPERTIES
  PASS_REGULAR_EXPRESSION "game_dos16 \\(dos16\\) links game_wide \\(wide\\)" FAIL_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_stale PROPERTIES
  PASS_REGULAR_EXPRESSION "the known edge game_core -> game_dos16 is no longer linked" FAIL_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_unlayered PROPERTIES
  PASS_REGULAR_EXPRESSION "starspeed_game_new has no layer" FAIL_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_misplaced PROPERTIES
  PASS_REGULAR_EXPRESSION "games/dos16/misplaced\\.h of game_wide_parts \\(wide\\) sits in a directory of the dos16 layer"
  FAIL_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_interface_source PROPERTIES
  PASS_REGULAR_EXPRESSION "games/dos16/misplaced\\.h of game_wide_parts \\(wide\\) sits in a directory of the dos16 layer"
  FAIL_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_program_crosses PROPERTIES
  PASS_REGULAR_EXPRESSION "starspeed_dos16_program \\(dos16\\) reaches game_wide \\(wide\\) through starspeed_tool"
  FAIL_REGULAR_EXPRESSION "layers fixture: passed")
set_tests_properties(layers.links_genex_source PROPERTIES
  PASS_REGULAR_EXPRESSION "game_wide_parts \\(wide\\) has a source in a generator expression the check cannot read"
  FAIL_REGULAR_EXPRESSION "layers fixture: passed")

# The scripts' checks of the wide side's and the packs' files carry its label too.
foreach(check long_ebb.economy_solver long_ebb.no_json_key_twice long_ebb.layouts_are_as_written long_ebb.box_coverage
        long_ebb.log_words_are_as_written long_ebb.system_pictures long_ebb.compass_pictures long_ebb.sound_levels
        wide_tables_are_as_written aseprite_fixtures_are_as_written small_trade_tiled_rooms_are_as_written
        small_rooms_tiled_rooms_are_as_written small_rooms_ledger_is_as_written
        small_outpost_ledger_is_as_written)
  if(TEST ${check})
    set_tests_properties(${check} PROPERTIES LABELS wide)
  endif()
endforeach()

# starspeed-studio's core: its changes to set files, its history and what it will not write, and the previews it has
# the game draw.
add_executable(starspeed_studio_tests unit/studio_test.cpp unit/studio_room_test.cpp unit/studio_encounter_test.cpp unit/studio_body_test.cpp unit/studio_data_test.cpp unit/studio_words_test.cpp unit/studio_light_test.cpp unit/studio_particle_test.cpp unit/studio_resource_test.cpp unit/studio_sound_test.cpp unit/studio_feel_test.cpp unit/studio_star_map_test.cpp)
target_include_directories(starspeed_studio_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(starspeed_studio_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
                           STARSPEED_LAUNCHER="$<TARGET_FILE:starspeed>" STARSPEED_STUDIO="$<TARGET_FILE:starspeed-studio>")
target_link_libraries(starspeed_studio_tests PRIVATE starspeed::studio_core starspeed::pack_tool
                      starspeed::game_wide_scenes starspeed::formats starspeed::wide_formats nlohmann_json::nlohmann_json GTest::gtest_main)
add_dependencies(starspeed_studio_tests starspeed starspeed-studio)
starspeed_copy_runtime_dlls(starspeed_studio_tests)
gtest_discover_tests(starspeed_studio_tests PROPERTIES LABELS wide)

# starspeed-studio's conversations: every shipped one opens and is saved unchanged, changes are ones the game's
# readers take and are undone to the byte, and, where the window is built, the game draws a talk at a state.
add_executable(starspeed_studio_talk_tests unit/studio_talk_test.cpp)
target_include_directories(starspeed_studio_talk_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(starspeed_studio_talk_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(starspeed_studio_talk_tests PRIVATE starspeed::studio_core starspeed::pack_tool
                      nlohmann_json::nlohmann_json GTest::gtest_main)
if(TARGET starspeed::studio_stage)
  target_link_libraries(starspeed_studio_talk_tests PRIVATE starspeed::studio_stage starspeed::formats)
  target_compile_definitions(starspeed_studio_talk_tests PRIVATE STARSPEED_STUDIO_HAS_WINDOW)
endif()
starspeed_copy_runtime_dlls(starspeed_studio_talk_tests)
gtest_discover_tests(starspeed_studio_talk_tests PROPERTIES LABELS wide)

# The studio's window, where it is built: its playlist, its preview against the game's own pictures, and a picture of
# the window drawn with no display.
if(TARGET starspeed::studio_stage)
  add_executable(starspeed_studio_window_tests unit/studio_window_test.cpp)
  target_include_directories(starspeed_studio_window_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_definitions(starspeed_studio_window_tests PRIVATE STARSPEED_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
                             STARSPEED_LAUNCHER="$<TARGET_FILE:starspeed>" STARSPEED_STUDIO="$<TARGET_FILE:starspeed-studio>")
  target_link_libraries(starspeed_studio_window_tests PRIVATE starspeed::studio_ui starspeed::game_host starspeed::wide_formats
                        starspeed::platform nlohmann_json::nlohmann_json GTest::gtest_main)
  add_dependencies(starspeed_studio_window_tests starspeed starspeed-studio)
  starspeed_copy_runtime_dlls(starspeed_studio_window_tests)
  gtest_discover_tests(starspeed_studio_window_tests PROPERTIES LABELS wide)
endif()

# The tests named in overnight_tests.txt carry the label "overnight" too: `ctest -LE overnight` leaves them out, as the
# everyday tools/check.sh does. A name there that is no test's fails overnight_tests.are_tests.
if(UNIX)
  add_test(NAME overnight_tests.are_tests COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/lint/overnight_tests_test.sh ${PROJECT_SOURCE_DIR})
endif()
add_subdirectory(overnight)
