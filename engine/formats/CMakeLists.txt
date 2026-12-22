add_library(starspeed_formats STATIC
  original/lzw.cpp original/pic.cpp original/model.cpp original/pan.cpp original/bin.cpp original/dialog_bin.cpp modern/png.cpp modern/audio_read.cpp modern/audio_impl.cpp modern/wav.cpp modern/midi.cpp modern/midi_read.cpp)
add_library(starspeed::formats ALIAS starspeed_formats)
target_include_directories(starspeed_formats PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_formats PUBLIC starspeed::core starspeed::content PRIVATE starspeed::lodepng starspeed::audio_readers)
# The vendored readers are not ours to make quiet in code.
if(MSVC)
  set_source_files_properties(modern/audio_impl.cpp PROPERTIES COMPILE_OPTIONS "/w")
else()
  set_source_files_properties(modern/audio_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()
