# A small project the test layers.links configures to see that cmake/layers.cmake fails where it should:
# CASE ok (a target of each layer, the core linked from both sides), forbidden (the original games' side
# links the wide side), genex (the same link inside a generator expression), stale (a known edge no longer
# linked), unlayered (a target with no layer), misplaced (a wide target's source in the original games'
# directories), interface_source (the same source handed on as an INTERFACE_SOURCE), genex_source (that
# source inside a generator expression), program_crosses (a program of the original games' side reaching the
# wide side through a library of no layer). (includes/ is the include test's fixture.)
cmake_minimum_required(VERSION 3.25)
project(starspeed_layers_fixture NONE)
list(APPEND CMAKE_MODULE_PATH ${STARSPEED_CMAKE_DIR})
include(layers)
set(STARSPEED_LAYER_core core game_core)
set(STARSPEED_LAYER_dos16 game_dos16)
set(STARSPEED_LAYER_wide game_wide game_wide_parts)
set(STARSPEED_LAYER_top game_top)
set(STARSPEED_KNOWN_LAYER_EDGES "game_core -> game_wide: until the fixture changes")
if(CASE STREQUAL "stale")
  list(APPEND STARSPEED_KNOWN_LAYER_EDGES "game_core -> game_dos16: until it is no longer linked")
endif()
add_subdirectory(engine)
add_subdirectory(games)
starspeed_check_layers(${PROJECT_BINARY_DIR}/layer_sources.txt)
# A program of the original games' side (as their unit tests are), and a tool's library of no layer.
add_library(starspeed_dos16_program INTERFACE)
add_library(starspeed_tool INTERFACE)
target_link_libraries(starspeed_dos16_program INTERFACE starspeed::game_dos16 starspeed_tool)
if(CASE STREQUAL "program_crosses")
  target_link_libraries(starspeed_tool INTERFACE starspeed::game_wide)
endif()
set_property(GLOBAL APPEND PROPERTY STARSPEED_LAYERED_PROGRAMS "starspeed_dos16_program=dos16")
starspeed_check_layered_programs()
message(STATUS "layers fixture: passed")
