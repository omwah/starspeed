# The layers of the program's own libraries, and the links allowed between them.
#
#   core   what both kinds of game run on (the engine, the campaign, the screens both use)
#   dos16  the original games and the parts only they use (their fight's world, their files, their screens)
#   wide   the wide world and the packs' games (the wide fight, its views, the packs' files, scenes and rooms)
#   top    what puts them together: the table of built-in modules (the app, the tools and the tests
#          are not layered and may link anything)
#
# A target may link targets of its own layer and of the core; dos16 and wide never link each other, and
# the core links neither. Each layer has its directories (starspeed_layer_of_path), and every source of a
# target sits in a directory of the target's layer: games/dos16, games/originals, games/lightspeed,
# games/hyperspeed and engine/dos16 are the original games' side, games/wide, games/long_ebb and
# engine/wide the wide side's, games/builtin_modules.* the top, and the rest of engine/ and games/ the core. The links that break the rule today are listed in STARSPEED_KNOWN_LAYER_EDGES,
# each with what must happen for it to go: a link not allowed and not listed fails the
# configure, and so does a listed one that is no longer there (take it off the list). Each target of
# engine/ and games/ must be given a layer here. The includes are checked by the test layers.includes
# (cmake/check_layer_includes.cmake).

set(STARSPEED_LAYER_core
  # engine
  core vfs content formats render save ext sim input settings audio platform_codes platform script
  # games/common
  game_animation game_world game_ui game_sequence game_dialog game_dialog_data game_controls
  game_trade game_survey game_space3d game_present game_flight game_combat game_screens game_combat_screen
  game_session game_campaign_text game_campaign game_hooks game_script game_host game_module_common)
set(STARSPEED_LAYER_dos16
  # engine/dos16
  dos16_formats dos16_audio dos16_sim import
  # games/dos16 and the original games
  game_sound_data game_dos16_combat game_dos16_screens game_dos16_content game_dos16_campaign game_dos16_script game_dos16_present game_dos16_run game_opening game_originals game_lightspeed game_hyperspeed)
set(STARSPEED_LAYER_wide
  # engine/wide
  wide_formats
  # games/wide and the Long Ebb
  game_combat_wide game_wide_view game_wide_present game_wide_layouts game_wide_scenes game_wide_campaign game_wide_script game_wide_pack game_wide_run game_pack_module game_long_ebb)
set(STARSPEED_LAYER_top
  game_modules)

# The links that break the layers today, each "<from> -> <to>: until <what must happen>" (none now).
set(STARSPEED_KNOWN_LAYER_EDGES)

# The layer of a file of the source tree (a path from its root) by its directory.
function(starspeed_layer_of_path file out)
  if(file MATCHES "^games/builtin_modules\\.")
    set(${out} top PARENT_SCOPE)
  elseif(file MATCHES "^(games/(dos16|originals|lightspeed|hyperspeed)|engine/dos16)/")
    set(${out} dos16 PARENT_SCOPE)
  elseif(file MATCHES "^(games/(wide|long_ebb)|engine/wide)/")
    set(${out} wide PARENT_SCOPE)
  else()
    set(${out} core PARENT_SCOPE)
  endif()
endfunction()

function(starspeed_layer_of name out)
  foreach(layer core dos16 wide top)
    if(name IN_LIST STARSPEED_LAYER_${layer})
      set(${out} ${layer} PARENT_SCOPE)
      return()
    endif()
  endforeach()
  set(${out} "" PARENT_SCOPE)
endfunction()

# The short name of a target (starspeed::x and starspeed_x are x), or "" for one of another project.
function(starspeed_layer_short item out)
  set(${out} "" PARENT_SCOPE)
  string(REGEX REPLACE "^\\$<LINK_ONLY:(.*)>$" "\\1" item "${item}")
  if(NOT TARGET "${item}")
    return()
  endif()
  get_target_property(real "${item}" ALIASED_TARGET)
  if(real)
    set(item "${real}")
  endif()
  if(item MATCHES "^starspeed_(.+)$")
    set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  endif()
endfunction()

# The targets made in `dir` and below.
function(starspeed_layer_targets_in dir out)
  get_property(found DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(sub IN LISTS subdirs)
    starspeed_layer_targets_in("${sub}" more)
    list(APPEND found ${more})
  endforeach()
  set(${out} ${found} PARENT_SCOPE)
endfunction()

# Fails the configure where a link breaks the layers and is not known, where a known one is gone, where
# a target of engine/ or games/ has no layer, where a source of one (compiled by it or handed on as an
# INTERFACE_SOURCE) sits outside its layer's directories, and where a link or a source is written in a
# generator expression the check cannot read. Writes the layer and the sources of each target to
# `manifest` for the include test.
function(starspeed_check_layers manifest)
  set(known_pairs "")
  foreach(entry IN LISTS STARSPEED_KNOWN_LAYER_EDGES)
    if(NOT entry MATCHES "^([a-z0-9_]+) -> ([a-z0-9_]+): (.+)$")
      message(FATAL_ERROR "layers: a known edge is not written \"<from> -> <to>: until <what must happen>\": ${entry}")
    endif()
    list(APPEND known_pairs "${CMAKE_MATCH_1}>${CMAKE_MATCH_2}")
  endforeach()

  starspeed_layer_targets_in("${PROJECT_SOURCE_DIR}/engine" engine_targets)
  starspeed_layer_targets_in("${PROJECT_SOURCE_DIR}/games" game_targets)
  set(problems "")
  set(seen_pairs "")
  set(manifest_text "")
  foreach(target IN LISTS engine_targets game_targets)
    get_target_property(type ${target} TYPE)
    if(NOT type MATCHES "LIBRARY$|^EXECUTABLE$")
      continue()
    endif()
    starspeed_layer_short(${target} name)
    starspeed_layer_of("${name}" layer)
    if(NOT layer)
      string(APPEND problems "  ${target} has no layer: give it one in cmake/layers.cmake\n")
      continue()
    endif()
    get_target_property(dir ${target} SOURCE_DIR)
    # (The sources it compiles and those it hands to whoever links it, INTERFACE_SOURCES: both are held
    # to its layer. A source written in a generator expression cannot be placed here: it is refused, so
    # that no source passes the check unread.)
    set(sources "")
    foreach(property SOURCES INTERFACE_SOURCES)
      get_target_property(listed ${target} ${property})
      if(listed)
        list(APPEND sources ${listed})
      endif()
    endforeach()
    if(sources)
      list(REMOVE_DUPLICATES sources)
      foreach(source IN LISTS sources)
        if(source MATCHES "\\$<")
          string(APPEND problems "  ${name} (${layer}) has a source in a generator expression the check cannot read: ${source}\n")
          continue()
        endif()
        if(NOT IS_ABSOLUTE "${source}")
          set(source "${dir}/${source}")
        endif()
        file(RELATIVE_PATH source "${PROJECT_SOURCE_DIR}" "${source}")
        if(source MATCHES "^(engine|games)/")
          string(APPEND manifest_text "${layer} ${name} ${source}\n")
          starspeed_layer_of_path("${source}" source_layer)
          if(NOT source_layer STREQUAL layer)
            string(APPEND problems "  ${source} of ${name} (${layer}) sits in a directory of the ${source_layer} layer: move it to its layer's directories\n")
          endif()
        endif()
      endforeach()
    endif()
    if(layer STREQUAL "top")
      continue()
    endif()
    set(links "")
    if(NOT type STREQUAL "INTERFACE_LIBRARY")
      get_target_property(direct ${target} LINK_LIBRARIES)
      if(direct)
        list(APPEND links ${direct})
      endif()
    endif()
    get_target_property(interface ${target} INTERFACE_LINK_LIBRARIES)
    if(interface)
      list(APPEND links ${interface})
    endif()
    list(REMOVE_DUPLICATES links)
    foreach(item IN LISTS links)
      # (A link inside a generator expression other than $<LINK_ONLY:...> cannot be read here: it is refused,
      # so that no link passes the check unread.)
      if(item MATCHES "\\$<" AND NOT item MATCHES "^\\$<LINK_ONLY:[^$<>]+>$")
        string(APPEND problems "  ${name} (${layer}) links through a generator expression the check cannot read: ${item}\n")
        continue()
      endif()
      starspeed_layer_short("${item}" to)
      if(NOT to OR to STREQUAL name)
        continue()
      endif()
      starspeed_layer_of("${to}" to_layer)
      if(NOT to_layer)
        continue() # (reported as a target with no layer where it is made, if it is the program's own)
      endif()
      if(to_layer STREQUAL "core" OR to_layer STREQUAL layer)
        continue()
      endif()
      if("${name}>${to}" IN_LIST known_pairs)
        list(APPEND seen_pairs "${name}>${to}")
      else()
        string(APPEND problems "  ${name} (${layer}) links ${to} (${to_layer}): a ${layer} target may link only the core and its own layer\n")
      endif()
    endforeach()
  endforeach()
  foreach(pair IN LISTS known_pairs)
    # (A known edge of a target this build does not make, as the scripts' without Lua, is passed over.)
    string(REPLACE ">" ";" ends "${pair}")
    list(GET ends 0 from)
    list(GET ends 1 to)
    if(NOT TARGET starspeed_${from} OR NOT TARGET starspeed_${to})
      continue()
    endif()
    if(NOT pair IN_LIST seen_pairs)
      string(REPLACE ">" " -> " pair "${pair}")
      string(APPEND problems "  the known edge ${pair} is no longer linked: take it off STARSPEED_KNOWN_LAYER_EDGES\n")
    endif()
  endforeach()
  if(problems)
    message(FATAL_ERROR "The layers of the libraries are broken (cmake/layers.cmake):\n${problems}")
  endif()
  file(WRITE "${manifest}" "${manifest_text}")
endfunction()
