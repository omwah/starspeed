add_library(starspeed_formats STATIC
  original/lzw.cpp original/pic.cpp original/fnt.cpp original/packed.cpp original/cat.cpp
  original/exe.cpp original/model.cpp original/pan.cpp original/bin.cpp original/cluster.cpp original/sav.cpp original/dialog_bin.cpp original/text_list.cpp original/adlib_files.cpp modern/png.cpp modern/wav.cpp modern/midi.cpp)
add_library(starspeed::formats ALIAS starspeed_formats)
target_include_directories(starspeed_formats PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_formats PUBLIC starspeed::core starspeed::content)
