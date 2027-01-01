# The readers of the packs' files: glTF models, Aseprite sprites, PNG and JPEG pictures.
add_library(starspeed_wide_formats STATIC png_read.cpp png_rows.cpp gltf_read.cpp model_motion.cpp picture_read.cpp jpeg_impl.cpp
  aseprite_read.cpp aseprite_impl.cpp)
add_library(starspeed::wide_formats ALIAS starspeed_wide_formats)
target_include_directories(starspeed_wide_formats PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_wide_formats PUBLIC starspeed::core starspeed::content
                      PRIVATE starspeed::lodepng starspeed::cgltf starspeed::cute_aseprite starspeed::stb_image)
# The vendored readers are not ours to make quiet in code.
if(MSVC)
  set_source_files_properties(aseprite_impl.cpp jpeg_impl.cpp PROPERTIES COMPILE_OPTIONS "/w")
else()
  set_source_files_properties(aseprite_impl.cpp PROPERTIES COMPILE_OPTIONS "-w")
  # (Optimized in a debug build too: a large picture takes several times as long to unpack without.)
  set_source_files_properties(jpeg_impl.cpp PROPERTIES COMPILE_OPTIONS "-w;$<$<CONFIG:Debug>:-O2>")
endif()
if(MSVC)
  set_source_files_properties(gltf_read.cpp PROPERTIES COMPILE_OPTIONS "/wd4100;/wd4244")
endif()
