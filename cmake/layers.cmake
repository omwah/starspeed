# The layers of the program's own libraries, and the links allowed between them.
#
#   core   what both kinds of game run on (the engine, the campaign, the screens both use)
#   dos16  the original games and the parts only they use (their fight's world, their files, their screens)
#   wide   the wide world and the packs' games (the wide fight, its views, the packs' files, scenes and rooms)
#   top    what puts them together: the table of built-in modules (the app, the tools and the tests
#          are not layered and may link anything)
#
# A target may link targets of its own layer and of the core; dos16 and wide never link each other, and
# the core links neither. The links that break the rule today are listed in STARSPEED_KNOWN_LAYER_EDGES,
# each with what must happen for it to go: a link not allowed and not listed fails the
# configure, and so does a listed one that is no longer there (take it off the list). Each target of
# engine/ and games/ must be given a layer here. The includes are checked by the test layers.includes
# (cmake/check_layer_includes.cmake).

set(STARSPEED_LAYER_core
  # engine
  core vfs content formats render save ext sim input settings audio platform_codes platform script
  # games/common
  game_animation game_world game_ui game_sequence game_sound_data game_dialog game_dialog_data game_controls
  game_trade game_survey game_space3d game_present game_flight game_combat game_screens game_combat_screen
  game_session game_campaign_text game_campaign game_hooks game_script game_host game_module_common)
set(STARSPEED_LAYER_dos16
  import
  game_dos16_combat game_dos16_screens game_dos16_content game_opening game_originals game_lightspeed game_hyperspeed)
set(STARSPEED_LAYER_wide
  game_combat_wide game_wide_view game_wide_present game_wide_layouts game_wide_scenes game_wide_pack game_pack_module game_long_ebb)
set(STARSPEED_LAYER_top
  game_modules)

# The links that break the layers today: "<from> -> <to>: until <what must happen>".
set(STARSPEED_KNOWN_LAYER_EDGES
  "game_screens -> game_combat_wide: until the cockpit's instruments' wide twins leave the shared file"
  "game_combat_screen -> game_dos16_screens: until the combat screen is split into a part for each world"
  "game_combat_screen -> game_dos16_combat: until the combat screen is split into a part for each world"
  "game_combat_screen -> game_wide_view: until the combat screen is split into a part for each world"
  "game_combat_screen -> game_combat_wide: until the combat screen is split into a part for each world"
  "game_wide_view -> game_dos16_screens: until the wide painter no longer draws with the original fight view's helpers"
  "game_combat_wide -> game_dos16_combat: until the flat world's object type and helpers move into the shared fight code"
  "game_campaign -> import: until the original games are loaded through a loader they register (campaign::load)"
  "game_campaign -> game_dos16_content: until the original games' content is made by a loader they register (campaign::load)"
  "game_campaign -> game_dos16_screens: until the original games' opening screen is made by a factory they register"
  "game_campaign -> game_dos16_combat: until the flat world's types (world.h) move into the shared fight code"
  "game_campaign -> game_wide_scenes: until the packs' scenes and rooms (campaign_scene3d, campaign_room) are run through providers the packs' side registers"
  "game_campaign -> game_wide_layouts: until a pack's cockpit and chart layouts are read by the packs' side"
  "game_campaign -> game_wide_view: until a system's scenery bodies are placed by the wide fight's own maker"
  "game_campaign -> game_combat_wide: until scenery is placed by the wide fight's own maker"
  "game_script -> game_dos16_combat: until the flat world's types move into the shared fight code"
  "game_script -> game_combat_wide: until Lua species of each world are made by that world's side"
  "game_script -> game_wide_scenes: until the scenes' and rooms' scripts are registered by the packs' side"
  "game_script -> game_wide_layouts: until the scenes' and rooms' scripts are registered by the packs' side"
  "game_host -> import: until the original games' detection runs from a policy of their own and not from the host"
  "game_module_common -> game_wide_pack: until the front end asks the packs' side what a pack withholds through a provider"
  "game_module_common -> game_wide_scenes: until the front end opens rooms and scenes through providers the packs' side registers")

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

# Fails the configure where a link breaks the layers and is not known, where a known one is gone, or
# where a target of engine/ or games/ has no layer. Writes the layer and the sources of each target
# to `manifest` for the include test.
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
    get_target_property(sources ${target} SOURCES)
    if(sources)
      foreach(source IN LISTS sources)
        if(NOT IS_ABSOLUTE "${source}")
          set(source "${dir}/${source}")
        endif()
        file(RELATIVE_PATH source "${PROJECT_SOURCE_DIR}" "${source}")
        if(source MATCHES "^(engine|games)/")
          string(APPEND manifest_text "${layer} ${name} ${source}\n")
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
