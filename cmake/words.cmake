# Builds files of words (docs/modding/words.md) into a program: writes the header `out`, in which `name` is the array of
# the words of the JSON files after it (starspeed::core::built_in_words, engine/core/words.h).
#
# A file has one text to a line, `"key": "text",`, with no escapes but \" \\ and \n, so each line is C++ as it stands
# (tools/lint_words.py holds the files to it).
function(starspeed_words_header out name)
  set(entries "")
  foreach(file ${ARGN})
    file(READ ${file} text)
    string(REGEX REPLACE "\n *(\"[a-z0-9_.]+\"): (\"[^\n]*\"),?" "\n    {\\1, \\2}," text "${text}")
    string(REGEX REPLACE "^{\n" "" text "${text}")
    string(REGEX REPLACE "\n}\n*$" "\n" text "${text}")
    string(APPEND entries "${text}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${file})
  endforeach()
  file(CONFIGURE OUTPUT ${out} CONTENT "#pragma once
// Made by the build from the files of words (cmake/words.cmake).

#include \"core/words.h\"

namespace starspeed {

inline constexpr core::built_in_words @name@[] = {
@entries@};

} // namespace starspeed
" @ONLY)
endfunction()
