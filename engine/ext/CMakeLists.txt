add_library(starspeed_ext STATIC mod_manifest.cpp load_order.cpp mod_loader.cpp mod_discovery.cpp)
add_library(starspeed::ext ALIAS starspeed_ext)
target_include_directories(starspeed_ext PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_ext PUBLIC starspeed::core starspeed::vfs PRIVATE tomlplusplus::tomlplusplus)
