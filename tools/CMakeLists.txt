add_executable(starspeed-inspect inspect/main.cpp)
target_link_libraries(starspeed-inspect PRIVATE starspeed::import starspeed::formats starspeed::vfs)
starspeed_copy_runtime_dlls(starspeed-inspect)

add_library(starspeed_port_files STATIC import/port_files.cpp)
add_library(starspeed::port_files ALIAS starspeed_port_files)
target_include_directories(starspeed_port_files PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_port_files PUBLIC starspeed::import starspeed::vfs
                      PRIVATE starspeed::game_dialog_data starspeed::game_sound_data starspeed::game_campaign
                      nlohmann_json::nlohmann_json)

add_executable(starspeed-import import/main.cpp)
target_link_libraries(starspeed-import PRIVATE starspeed::port_files)
starspeed_copy_runtime_dlls(starspeed-import)

# The pack tool: checks a pack with the readers the game uses, checks its provenance ledger, and writes
# the smallest pack that starts. (A library so the tests can run it without a process.)
add_library(starspeed_pack_tool STATIC pack/run.cpp pack/check.cpp pack/lua_tokens.cpp pack/provenance.cpp pack/scaffold.cpp pack/picture.cpp pack/cuts.cpp pack/folders.cpp pack/sprite_import.cpp pack/sprite_files.cpp pack/sprite_model.cpp pack/sprite_render.cpp pack/room_import.cpp pack/tiled_tiles.cpp pack/written_together.cpp pack/room_preview.cpp)
add_library(starspeed::pack_tool ALIAS starspeed_pack_tool)
target_include_directories(starspeed_pack_tool PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_pack_tool PUBLIC starspeed::core
                      PRIVATE starspeed::game_modules starspeed::game_model_sprite starspeed::game_campaign starspeed::game_dialog starspeed::game_sequence
                              starspeed::game_benchmark
                              starspeed::ext starspeed::formats starspeed::audio starspeed::render starspeed::vfs
                              starspeed::lodepng starspeed_platform_codes nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)

add_executable(starspeed-pack pack/main.cpp)
target_link_libraries(starspeed-pack PRIVATE starspeed::pack_tool)
starspeed_copy_runtime_dlls(starspeed-pack)
# (Its messages, beside it as beside the game.)
add_custom_target(starspeed-pack-words
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_SOURCE_DIR}/lang $<TARGET_FILE_DIR:starspeed-pack>/lang
    VERBATIM)
add_dependencies(starspeed-pack starspeed-pack-words)

# The MT-32 render tool: plays a MIDI file through the emulated MT-32 into a WAV file, for auditioning a
# pack's music. (A library so the tests can run it without a process.)
add_library(starspeed_mt32_render_tool STATIC mt32_render/run.cpp)
add_library(starspeed::mt32_render_tool ALIAS starspeed_mt32_render_tool)
target_include_directories(starspeed_mt32_render_tool PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(starspeed_mt32_render_tool PUBLIC starspeed::core
                      PRIVATE starspeed::audio starspeed::formats starspeed::settings)

add_executable(starspeed-mt32-render mt32_render/main.cpp)
target_link_libraries(starspeed-mt32-render PRIVATE starspeed::mt32_render_tool)
starspeed_copy_runtime_dlls(starspeed-mt32-render)

if(NOT STARSPEED_BUILD_TOOLS)
  set_target_properties(starspeed-inspect starspeed-pack starspeed-mt32-render PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
