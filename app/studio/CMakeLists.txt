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
  add_library(starspeed_studio_stage STATIC window/stage.cpp window/timeline.cpp)
  add_library(starspeed::studio_stage ALIAS starspeed_studio_stage)
  target_include_directories(starspeed_studio_stage PUBLIC ${PROJECT_SOURCE_DIR}/app ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_studio_stage PUBLIC starspeed::studio_core
                        PRIVATE starspeed::game_host starspeed::game_modules starspeed::game_campaign
                        starspeed::ext starspeed::settings)

  target_sources(starspeed-studio PRIVATE window/app.cpp window/panels.cpp window/playlist.cpp
                 window/theme.cpp window/window.cpp)
  target_link_libraries(starspeed-studio PRIVATE starspeed::studio_stage starspeed::platform
                        starspeed::formats starspeed::wide_formats starspeed_imgui)
  target_compile_definitions(starspeed-studio PRIVATE STARSPEED_STUDIO_HAS_WINDOW)
endif()
# (Beside the game, which it runs to draw its previews.)
set_target_properties(starspeed-studio PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/app)
if(WIN32)
  target_link_libraries(starspeed-studio PRIVATE shell32)
endif()
starspeed_copy_runtime_dlls(starspeed-studio)
