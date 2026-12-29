add_library(starspeed_render STATIC frame.cpp indexed_renderer.cpp panes.cpp particles.cpp pattern.cpp two_plane_renderer.cpp)
add_library(starspeed::render ALIAS starspeed_render)
target_include_directories(starspeed_render PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_render PUBLIC starspeed::content starspeed::core)
