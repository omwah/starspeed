# YM3812 (OPL2) emulation, vendored (BSD-3-Clause, see ymfm/LICENSE).
add_library(ymfm STATIC ymfm/ymfm_opl.cpp ymfm/ymfm_adpcm.cpp ymfm/ymfm_pcm.cpp)
target_include_directories(ymfm SYSTEM PUBLIC ymfm)
if(NOT MSVC)
  target_compile_options(ymfm PRIVATE -w)
endif()
if(MSVC)
  target_compile_options(ymfm PRIVATE /w)
endif()
