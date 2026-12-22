include(embed_manifests)
starspeed_embed_manifests(${CMAKE_CURRENT_BINARY_DIR}/embedded_manifests.cpp
  lightspeed-1990=${PROJECT_SOURCE_DIR}/games/lightspeed/manifest.toml
  hyperspeed-1991=${PROJECT_SOURCE_DIR}/games/hyperspeed/manifest.toml
  hyperspeed-gog=${PROJECT_SOURCE_DIR}/games/hyperspeed/manifest.toml)

add_library(starspeed_import STATIC detect.cpp manifest.cpp exporter.cpp export_text.cpp export_models.cpp export_sound.cpp export_midi.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_manifests.cpp)
add_library(starspeed::import ALIAS starspeed_import)
target_include_directories(starspeed_import PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_import PUBLIC starspeed::core starspeed::vfs starspeed::formats starspeed::dos16_formats starspeed::content starspeed::audio starspeed::dos16_audio
                      PRIVATE tomlplusplus::tomlplusplus)
