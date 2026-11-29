# On Windows a program finds its libraries beside itself. This copies the ones a target links to into its directory
# after it is built. (Call it before anything that runs the program as part of the build, such as test discovery.)
function(starspeed_copy_runtime_dlls target)
  if(WIN32)
    set(dlls $<TARGET_RUNTIME_DLLS:${target}>)
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E $<IF:$<BOOL:${dlls}>,copy_if_different,true> ${dlls} $<TARGET_FILE_DIR:${target}>
      COMMAND_EXPAND_LISTS VERBATIM)
  endif()
endfunction()
