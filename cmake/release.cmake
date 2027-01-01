# The folder of programs to give to others: the game, starspeed-studio, the pack tool and the importer, what they
# load from beside themselves, the example packs, the documentation and the licences.
#
#   cmake --build <build dir> --target starspeed_release
#   cmake --install <build dir> --component starspeed --prefix <folder>
#
# (With Visual Studio, `--config Release` on both.) Nothing but what carries the component `starspeed` is put there.

set(release_targets starspeed starspeed-import starspeed-studio starspeed-pack starspeed-mt32-render)
add_custom_target(starspeed_release)
add_dependencies(starspeed_release ${release_targets})

install(TARGETS ${release_targets} RUNTIME DESTINATION . COMPONENT starspeed)
# (On Linux a program looks for a library shipped with it in its own folder.)
if(UNIX AND NOT APPLE)
  set_target_properties(${release_targets} PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()
# On Windows, the libraries the programs link to, SDL3 among them.
if(WIN32)
  foreach(target ${release_targets})
    install(FILES $<TARGET_RUNTIME_DLLS:${target}> DESTINATION . COMPONENT starspeed)
  endforeach()
endif()
# The MT-32 synthesiser where this build made it itself (an installed one is the system's to give).
if(TARGET mt32emu AND NOT WIN32)
  install(FILES $<TARGET_FILE:mt32emu> DESTINATION . RENAME $<TARGET_SONAME_FILE_NAME:mt32emu> COMPONENT starspeed)
endif()

if(TARGET starspeed::platform)
  install(DIRECTORY app/studio/fonts DESTINATION studio-data COMPONENT starspeed)
endif()
install(DIRECTORY app/studio/lang DESTINATION studio-data COMPONENT starspeed)
install(DIRECTORY lang DESTINATION . COMPONENT starspeed)

install(DIRECTORY packs/examples DESTINATION packs COMPONENT starspeed PATTERN "__pycache__" EXCLUDE)
install(DIRECTORY docs DESTINATION . COMPONENT starspeed)
install(FILES README.md LICENSE DESTINATION . COMPONENT starspeed)

# The licences of the vendored code the programs are made with, and of MT-32 sound's library.
foreach(vendored cgltf cute_aseprite dr_libs imgui lodepng lua stb_image stb_vorbis tinysoundfont ymfm)
  file(GLOB licence third_party/${vendored}/LICENSE*)
  install(FILES ${licence} DESTINATION licences/${vendored} COMPONENT starspeed)
endforeach()
install(FILES games/common/art/LICENSE DESTINATION licences/default_page_pictures COMPONENT starspeed)
# Those of the libraries the build finds or downloads. Their texts are kept here, since a library found on the
# system or through a package manager brings its own in no fixed place.
set(found_libraries entt tomlplusplus nlohmann_json)
if(TARGET SDL3::SDL3)
  list(APPEND found_libraries SDL3)
endif()
foreach(library ${found_libraries})
  file(GLOB licence third_party/licences/${library}/LICENSE*)
  install(FILES ${licence} DESTINATION licences/${library} COMPONENT starspeed)
endforeach()
if(TARGET mt32emu)
  include(FetchContent)
  FetchContent_GetProperties(munt)
  file(GLOB licence ${munt_SOURCE_DIR}/mt32emu/COPYING*)
  install(FILES ${licence} DESTINATION licences/munt COMPONENT starspeed)
elseif(WIN32 AND TARGET MT32Emu::mt32emu)
  # (An installed library's DLL is put in the folder too, and its licence goes with it.)
  install(FILES third_party/licences/munt/COPYING.LESSER.txt DESTINATION licences/munt COMPONENT starspeed)
endif()
