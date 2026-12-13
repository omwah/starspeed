add_library(starspeed_audio STATIC opl_synth.cpp adlib_sequencer.cpp adlib_data.cpp adlib_driver.cpp
                                   mt32_sequencer.cpp mt32_driver.cpp mt32_synth.cpp mt32_roms.cpp mt32_music.cpp sound_switch.cpp cue_map.cpp
                                   mixer.cpp midi_render.cpp soundfont_check.cpp)
add_library(starspeed::audio ALIAS starspeed_audio)
target_include_directories(starspeed_audio PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_audio PUBLIC starspeed_ymfm starspeed::core starspeed::formats)
target_link_libraries(starspeed_audio PRIVATE nlohmann_json::nlohmann_json starspeed::tinysoundfont)
# The vendored synthesiser is not ours to make quiet in code.
if(MSVC)
  set_source_files_properties(midi_render.cpp PROPERTIES COMPILE_OPTIONS "/w")
else()
  set_source_files_properties(midi_render.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()
if(TARGET starspeed::mt32emu)
  target_link_libraries(starspeed_audio PRIVATE starspeed::mt32emu)
  target_compile_definitions(starspeed_audio PRIVATE STARSPEED_HAVE_MT32EMU)
endif()
