# The MT-32 synthesiser, libmt32emu of the Munt project (LGPL 2.1 or later; its source is not part of this tree).
#
# STARSPEED_MT32: AUTO (the default) uses an installed library, else downloads and builds a pinned release, and builds
# without MT-32 sound when neither can be had; ON stops the build then; OFF does not look for it.
#
# Sets the target starspeed::mt32emu when the library is there.
set(STARSPEED_MT32 AUTO CACHE STRING "MT-32 sound through libmt32emu: AUTO, ON or OFF")
set_property(CACHE STARSPEED_MT32 PROPERTY STRINGS AUTO ON OFF)

function(starspeed_find_mt32emu)
  if(STARSPEED_MT32 STREQUAL "OFF")
    return()
  endif()

  find_package(MT32Emu 2.6 CONFIG QUIET GLOBAL)
  if(MT32Emu_FOUND)
    add_library(starspeed::mt32emu ALIAS MT32Emu::mt32emu)
    message(STATUS "MT-32 sound: the installed libmt32emu ${MT32Emu_VERSION}")
    return()
  endif()

  set(version 2.8.6)
  string(REPLACE "." "_" tag libmt32emu_${version})
  set(url https://github.com/munt/munt/archive/refs/tags/${tag}.tar.gz)
  set(sha256 9d351ccc4671027bdaf62ddc08aafdec8971ecb61835d9324bce949916cb0775)
  set(archive ${CMAKE_BINARY_DIR}/downloads/${tag}.tar.gz)
  # (FETCHCONTENT_SOURCE_DIR_MUNT names a source tree to build instead, which needs no download.)
  if(NOT FETCHCONTENT_SOURCE_DIR_MUNT)
    set(have "")
    if(EXISTS ${archive})
      file(SHA256 ${archive} have)
    endif()
    if(NOT have STREQUAL sha256)
      if(NOT FETCHCONTENT_FULLY_DISCONNECTED)
        file(DOWNLOAD ${url} ${archive} STATUS status TIMEOUT 120 INACTIVITY_TIMEOUT 30)
        if(EXISTS ${archive})
          file(SHA256 ${archive} have)
        endif()
      endif()
    endif()
    if(NOT have STREQUAL sha256)
      file(REMOVE ${archive})
      set(why "no installed libmt32emu 2.6 or later, and ${url} could not be downloaded (or is not the expected file)")
      if(STARSPEED_MT32 STREQUAL "ON")
        message(FATAL_ERROR "MT-32 sound: ${why}")
      endif()
      message(WARNING "Building without MT-32 sound: ${why}")
      return()
    endif()
  endif()

  # Built as a shared library with its C interface, as the licence and the ABI both like it. (The settings are the
  # function's own, and the library's code is compiled without this project's warnings and language standard: the
  # directory's compile options are cleared, but for the optimisation of STARSPEED_FAST_CHECKS, while its directory is
  # added, which takes them as they are then, and put back afterwards, so that the project's own directories keep their
  # warnings.)
  set(libmt32emu_SHARED ON)
  set(libmt32emu_C_INTERFACE ON)
  set(libmt32emu_CPP_INTERFACE OFF)
  set(BUILD_TESTING OFF)
  unset(CMAKE_CXX_STANDARD)
  unset(CMAKE_CXX_STANDARD_REQUIRED)
  get_property(project_options DIRECTORY PROPERTY COMPILE_OPTIONS)
  set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "${starspeed_library_options}")
  include(FetchContent)
  FetchContent_Declare(munt URL ${archive} URL_HASH SHA256=${sha256} SOURCE_SUBDIR mt32emu
                       DOWNLOAD_EXTRACT_TIMESTAMP ON EXCLUDE_FROM_ALL SYSTEM)
  FetchContent_MakeAvailable(munt)
  set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "${project_options}")
  add_library(starspeed::mt32emu ALIAS mt32emu)
  message(STATUS "MT-32 sound: libmt32emu ${version} built with the program")
endfunction()

starspeed_find_mt32emu()
