# A small project the test layers.links configures to see that cmake/layers.cmake fails where it should:
# CASE ok (a target of each layer, the core linked from both sides), forbidden (the original games' side
# links the wide side), stale (a known edge no longer linked), unlayered (a target with no layer).
cmake_minimum_required(VERSION 3.25)
project(starspeed_layers_fixture NONE)
list(APPEND CMAKE_MODULE_PATH ${STARSPEED_CMAKE_DIR})
include(layers)
set(STARSPEED_LAYER_core core game_core)
set(STARSPEED_LAYER_dos16 game_dos16)
set(STARSPEED_LAYER_wide game_wide)
set(STARSPEED_LAYER_top game_top)
set(STARSPEED_KNOWN_LAYER_EDGES "game_core -> game_wide: P0, known")
if(CASE STREQUAL "stale")
  list(APPEND STARSPEED_KNOWN_LAYER_EDGES "game_core -> game_dos16: P0, no longer linked")
endif()
add_subdirectory(engine)
add_subdirectory(games)
starspeed_check_layers(${PROJECT_BINARY_DIR}/layer_sources.txt)
message(STATUS "layers fixture: passed")
