# The readers of the original games' files that only their side reads (catalogs, clusters, programs, fonts, packed
# files, saved games, text lists, Ad Lib banks and songs). The shapes both sides draw with (models, pictures,
# animations, conversations) stay in the engine's formats.
add_library(starspeed_dos16_formats STATIC
  cat.cpp cluster.cpp exe.cpp fnt.cpp packed.cpp sav.cpp text_list.cpp adlib_files.cpp)
add_library(starspeed::dos16_formats ALIAS starspeed_dos16_formats)
target_include_directories(starspeed_dos16_formats PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_dos16_formats PUBLIC starspeed::core starspeed::content)
