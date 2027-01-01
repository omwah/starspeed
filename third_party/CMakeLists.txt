# YM3812 (OPL2) emulation, vendored (BSD-3-Clause, see ymfm/LICENSE).
add_library(starspeed_ymfm STATIC ymfm/ymfm_opl.cpp ymfm/ymfm_adpcm.cpp ymfm/ymfm_pcm.cpp)
target_include_directories(starspeed_ymfm SYSTEM PUBLIC ymfm)
if(NOT MSVC)
  target_compile_options(starspeed_ymfm PRIVATE -w)
endif()
if(MSVC)
  target_compile_options(starspeed_ymfm PRIVATE /w)
endif()

# Lua, vendored (MIT, see lua/LICENSE), for mods written in it. Compiled as C++, so that an error unwinds the stack as
# an exception does.
set(STARSPEED_LUA "AUTO" CACHE STRING "Mods written in Lua: AUTO, ON or OFF")
set_property(CACHE STARSPEED_LUA PROPERTY STRINGS AUTO ON OFF)
if(NOT STARSPEED_LUA STREQUAL "OFF")
  set(starspeed_lua_sources)
  foreach(name lapi lauxlib lbaselib lcode lctype ldebug ldo ldump lfunc lgc llex lmathlib lmem lobject lopcodes
               lparser lstate lstring lstrlib ltable ltablib ltm lundump lutf8lib lvm lzio)
    list(APPEND starspeed_lua_sources lua/${name}.c)
  endforeach()
  set_source_files_properties(${starspeed_lua_sources} PROPERTIES LANGUAGE CXX)
  add_library(starspeed_lua STATIC ${starspeed_lua_sources})
  add_library(starspeed::lua ALIAS starspeed_lua)
  target_include_directories(starspeed_lua SYSTEM PUBLIC lua)
  if(MSVC)
    target_compile_options(starspeed_lua PRIVATE /w "/FI${CMAKE_CURRENT_SOURCE_DIR}/lua/starspeed_config.h")
  else()
    target_compile_options(starspeed_lua PRIVATE -w -include ${CMAKE_CURRENT_SOURCE_DIR}/lua/starspeed_config.h)
    # (With link-time optimisation the warnings of the code are made at the link, where the -w
    # above is not in force: Lua's gsub, which GCC cannot see is bounded, would be told of.)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      target_link_options(starspeed_lua INTERFACE -Wno-stringop-overflow)
    endif()
  endif()
endif()

# The readers of the open formats a pack's files come in, vendored, so that no build downloads them (licences in each
# directory).
add_library(starspeed_lodepng STATIC lodepng/lodepng.cpp)
add_library(starspeed::lodepng ALIAS starspeed_lodepng)
target_include_directories(starspeed_lodepng SYSTEM PUBLIC lodepng)
if(MSVC)
  target_compile_options(starspeed_lodepng PRIVATE /w)
else()
  # (Optimized in a debug build too: a large picture takes three times as long to unpack without.)
  target_compile_options(starspeed_lodepng PRIVATE -w $<$<CONFIG:Debug>:-O2>)
endif()

# The headers of the audio readers (their code is compiled in engine/formats).
add_library(starspeed_audio_readers INTERFACE)
add_library(starspeed::audio_readers ALIAS starspeed_audio_readers)
target_include_directories(starspeed_audio_readers SYSTEM INTERFACE dr_libs stb_vorbis)

# The glTF reader (header only; its code is compiled in engine/formats).
add_library(starspeed_cgltf INTERFACE)
add_library(starspeed::cgltf ALIAS starspeed_cgltf)
target_include_directories(starspeed_cgltf SYSTEM INTERFACE cgltf)

# The reader of JPEG pictures (header only, public domain or MIT; see stb_image/LICENSE): its code is compiled in
# engine/wide/formats.
add_library(starspeed_stb_image INTERFACE)
add_library(starspeed::stb_image ALIAS starspeed_stb_image)
target_include_directories(starspeed_stb_image SYSTEM INTERFACE stb_image)

# The SoundFont synthesiser MIDI cues play on (header only; its code is compiled in engine/audio).
add_library(starspeed_tinysoundfont INTERFACE)
add_library(starspeed::tinysoundfont ALIAS starspeed_tinysoundfont)
target_include_directories(starspeed_tinysoundfont SYSTEM INTERFACE tinysoundfont)

# The reader of Aseprite files (header only, zlib or public domain; see cute_aseprite/LICENSE): its code is compiled in
# engine/formats, behind a walk of the file that refuses what the header cannot take safely.
add_library(starspeed_cute_aseprite INTERFACE)
add_library(starspeed::cute_aseprite ALIAS starspeed_cute_aseprite)
target_include_directories(starspeed_cute_aseprite SYSTEM INTERFACE cute_aseprite)
