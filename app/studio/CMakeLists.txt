# starspeed-studio, the editor of packs' scenes: its core, which has no window, and its command line.
add_library(starspeed_studio_core STATIC
    core/commands.cpp core/json_edit.cpp core/ownership.cpp core/preview.cpp core/project.cpp
    core/run_program.cpp)
add_library(starspeed::studio_core ALIAS starspeed_studio_core)
target_include_directories(starspeed_studio_core PUBLIC ${PROJECT_SOURCE_DIR}/app ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_studio_core PUBLIC starspeed::core nlohmann_json::nlohmann_json
                      PRIVATE starspeed::pack_tool starspeed::game_modules starspeed::game_wide_pack starspeed::game_wide_scenes)

add_executable(starspeed-studio main.cpp)
target_link_libraries(starspeed-studio PRIVATE starspeed::studio_core)
# (Beside the game, which it runs to draw its previews.)
set_target_properties(starspeed-studio PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/app)
if(WIN32)
  target_link_libraries(starspeed-studio PRIVATE shell32)
endif()
starspeed_copy_runtime_dlls(starspeed-studio)
