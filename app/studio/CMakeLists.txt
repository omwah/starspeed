# starspeed-studio, the editor of packs' scenes: its core, which has no window, and its command line.
add_library(starspeed_studio_core STATIC
    core/agent.cpp core/commands.cpp core/json_edit.cpp core/ownership.cpp core/preview.cpp core/project.cpp core/video_jobs.cpp
    core/run_program.cpp core/movements.cpp core/behaviours.cpp core/behaviour_commands.cpp core/built_behaviours.cpp core/built_commands.cpp core/timeline_commands.cpp core/timeline_script.cpp
    core/camera_plan.cpp
    core/ship_plan.cpp
    core/talk.cpp core/talk_commands.cpp core/room_commands.cpp core/room_model.cpp
    core/encounter_commands.cpp core/body_commands.cpp
    core/held_game.cpp core/made_files.cpp core/data_edit.cpp core/data_fields.cpp core/own_data.cpp
    core/data_commands.cpp core/system_commands.cpp core/system_list_commands.cpp
    core/system_move_commands.cpp core/system_journeys.cpp core/star_map_commands.cpp
    core/system_mentions.cpp core/file_words.cpp core/word_links.cpp core/word_places.cpp core/game_words.cpp core/word_commands.cpp
    core/price_commands.cpp core/people_commands.cpp
    core/fight_values.cpp core/value_units.cpp core/ship_commands.cpp core/fleet_commands.cpp
    core/part_facts.cpp core/part_commands.cpp core/socket_edit.cpp core/part_list_commands.cpp core/trade_page.cpp core/pack_lists.cpp core/script_syntax.cpp
    core/item_commands.cpp core/item_facts.cpp core/hold_slots.cpp core/plain_outlines.cpp
    core/scratch.cpp core/ship_tool_commands.cpp core/trial.cpp
    core/feel_facts.cpp core/kept_sets.cpp core/feel_commands.cpp
    core/looks.cpp core/looks_edit.cpp core/light_commands.cpp core/particles.cpp core/particle_commands.cpp
    core/resources.cpp core/resource_commands.cpp core/sprite_commands.cpp core/model_commands.cpp
    core/sounds.cpp core/sound_commands.cpp core/strings.cpp)
add_library(starspeed::studio_core ALIAS starspeed_studio_core)
target_include_directories(starspeed_studio_core PUBLIC ${PROJECT_SOURCE_DIR}/app ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_studio_core PUBLIC starspeed::core nlohmann_json::nlohmann_json
                      PRIVATE starspeed::pack_tool starspeed::game_model_sprite starspeed::game_modules starspeed::game_wide_pack starspeed::game_wide_scenes
                              starspeed::game_script starspeed::script starspeed::lua starspeed::formats)
# What the values of a pack's data files mean and may be: their schemas, built in byte by byte
# (Microsoft's compiler refuses a string literal as long as some of them).
set(STUDIO_SCHEMAS "")
set(STUDIO_SCHEMA_LIST "")
foreach(name species clusters encounters prices talk_prices game_data cluster rule_numbers items trade_refusals systems
             species_fields fight_numbers fight_shape fight_world fight_effects fleet_ships saving ports ship cockpit_content
             lighting model_looks particles star_map fight_words screen_words world_names hit_boxes viewer stand_ins
             starting_goods)
  set(schema ${PROJECT_SOURCE_DIR}/docs/modding/schemas/${name}.schema.json)
  file(READ ${schema} schema_hex HEX)
  string(LENGTH "${schema_hex}" schema_size)
  math(EXPR schema_size "${schema_size} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "'\\\\x\\1'," schema_bytes "${schema_hex}")
  string(APPEND STUDIO_SCHEMAS "inline constexpr char schema_${name}[] = {${schema_bytes}};\n")
  string(APPEND STUDIO_SCHEMA_LIST "    {\"${name}.schema.json\", schema_${name}, ${schema_size}},\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${schema})
endforeach()
configure_file(core/data_schemas.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/data_schemas.h @ONLY)
# Its English words, the window's and the commands', built in from the files they are written in.
starspeed_words_header(${CMAKE_CURRENT_BINARY_DIR}/generated/studio_words_en.h studio_english
                       ${CMAKE_CURRENT_SOURCE_DIR}/lang/en.json ${CMAKE_CURRENT_SOURCE_DIR}/lang/commands/en.json)
target_include_directories(starspeed_studio_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

add_executable(starspeed-studio main.cpp)
target_link_libraries(starspeed-studio PRIVATE starspeed::studio_core)

# The window (Dear ImGui, MIT, vendored): where there is SDL3 to make one.
if(TARGET starspeed::platform)
  set(imgui ${PROJECT_SOURCE_DIR}/third_party/imgui)
  add_library(starspeed_imgui STATIC
      ${imgui}/imgui.cpp ${imgui}/imgui_draw.cpp ${imgui}/imgui_tables.cpp ${imgui}/imgui_widgets.cpp
      ${imgui}/backends/imgui_impl_sdl3.cpp ${imgui}/backends/imgui_impl_sdlrenderer3.cpp
      ${imgui}/misc/imgui_stdlib.cpp)
  target_include_directories(starspeed_imgui SYSTEM PUBLIC ${imgui} ${imgui}/backends ${imgui}/misc)
  target_link_libraries(starspeed_imgui PUBLIC SDL3::SDL3)
  if(MSVC)
    target_compile_options(starspeed_imgui PRIVATE /w)
  else()
    target_compile_options(starspeed_imgui PRIVATE -w)
  endif()

  # What the window shows that needs no window: the preview by the game, and the timeline.
  add_library(starspeed_studio_stage STATIC window/stage.cpp window/talk_stage.cpp
              window/timeline.cpp
              window/layout_scene.cpp window/particle_picture.cpp window/resource_picture.cpp
              window/map_scene.cpp)
  add_library(starspeed::studio_stage ALIAS starspeed_studio_stage)
  target_include_directories(starspeed_studio_stage PUBLIC ${PROJECT_SOURCE_DIR}/app ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_studio_stage PUBLIC starspeed::studio_core starspeed::audio
                        PRIVATE starspeed::game_host starspeed::game_modules starspeed::game_campaign
                        starspeed::ext starspeed::settings starspeed::formats starspeed::wide_formats
                        starspeed::game_wide_scenes)

  # The window itself: a library, so that its tests drive the panels too.
  add_library(starspeed_studio_ui STATIC window/app.cpp window/panels.cpp window/playlist.cpp
              window/talk_graph.cpp window/talk_view.cpp window/room_view.cpp window/theme.cpp
              window/window.cpp window/editor.cpp window/encounter_view.cpp
              window/camera_path.cpp window/camera_view.cpp window/light_view.cpp
              window/particle_view.cpp window/path_model.cpp
              window/video_panel.cpp window/resource_panel.cpp window/resource_moves.cpp window/sprite_maker.cpp
              window/layout_view.cpp window/layout_boxes.cpp window/layout_composed.cpp
              window/layout_draw.cpp window/encounter_picture.cpp window/view_controls.cpp window/layout_panel.cpp window/body_panel.cpp
              window/system_view.cpp window/system_chart.cpp window/system_goods.cpp window/system_map.cpp
              window/ship_view.cpp window/ship_form.cpp window/ship_fleet.cpp window/ship_behaviour.cpp window/ship_phases.cpp
              window/fight_feel.cpp
              window/value_field.cpp window/part_view.cpp window/part_form.cpp window/word_view.cpp
              window/item_view.cpp window/item_parts.cpp
              window/sound_player.cpp window/sound_view.cpp)
  add_library(starspeed::studio_ui ALIAS starspeed_studio_ui)
  target_link_libraries(starspeed_studio_ui PUBLIC starspeed::studio_stage starspeed_imgui
                        PRIVATE starspeed::platform starspeed::formats starspeed::wide_formats
                        starspeed::game_wide_scenes starspeed::game_model_sprite)
  target_link_libraries(starspeed-studio PRIVATE starspeed::studio_ui)
  target_compile_definitions(starspeed-studio PRIVATE STARSPEED_STUDIO_HAS_WINDOW)

  # The fonts the window brings, put beside the program.
  add_custom_target(starspeed-studio-fonts
      COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/fonts
              $<TARGET_FILE_DIR:starspeed-studio>/studio-data/fonts
      VERBATIM)
  add_dependencies(starspeed-studio starspeed-studio-fonts)
endif()
# Its files of words, put beside the program, where they can be changed with no new build.
add_custom_target(starspeed-studio-words
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/lang
            $<TARGET_FILE_DIR:starspeed-studio>/studio-data/lang
    VERBATIM)
add_dependencies(starspeed-studio starspeed-studio-words)
# (Beside the game, which it runs to draw its previews.)
set_target_properties(starspeed-studio PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/app)
if(WIN32)
  target_link_libraries(starspeed-studio PRIVATE shell32)
endif()
starspeed_copy_runtime_dlls(starspeed-studio)
