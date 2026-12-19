add_library(starspeed_formats STATIC
  original/lzw.cpp original/pic.cpp original/fnt.cpp original/packed.cpp original/cat.cpp
  original/exe.cpp original/model.cpp original/pan.cpp original/bin.cpp original/cluster.cpp original/sav.cpp original/dialog_bin.cpp original/text_list.cpp original/adlib_files.cpp modern/png.cpp modern/png_read.cpp modern/audio_read.cpp modern/audio_impl.cpp modern/gltf_read.cpp modern/wav.cpp modern/midi.cpp modern/midi_read.cpp modern/aseprite_read.cpp modern/aseprite_impl.cpp)
add_library(starspeed::formats ALIAS starspeed_formats)
target_include_directories(starspeed_formats PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_formats PUBLIC starspeed::core starspeed::content PRIVATE starspeed::lodepng starspeed::audio_readers starspeed::cgltf starspeed::cute_aseprite)
# The vendored readers are not ours to make quiet in code.
if(MSVC)
  set_source_files_properties(modern/audio_impl.cpp modern/aseprite_impl.cpp PROPERTIES COMPILE_OPTIONS "/w")
else()
  set_source_files_properties(modern/audio_impl.cpp modern/aseprite_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")
endif()
if(MSVC)
  set_source_files_properties(modern/gltf_read.cpp PROPERTIES COMPILE_OPTIONS "/wd4100;/wd4244")
endif()
