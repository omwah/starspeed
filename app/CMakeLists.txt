add_executable(starspeed starspeed/main.cpp starspeed/benchmark_command.cpp starspeed/video_command.cpp
               starspeed/film_command.cpp starspeed/recording_files.cpp)
target_link_libraries(starspeed PRIVATE starspeed::game_host starspeed::game_modules starspeed::game_campaign starspeed::ext starspeed::settings starspeed::sim starspeed::dos16_sim starspeed::dos16_audio starspeed::formats starspeed::game_benchmark starspeed::game_wide_scenes)
if(TARGET starspeed::platform)
  target_link_libraries(starspeed PRIVATE starspeed::platform)
  target_compile_definitions(starspeed PRIVATE STARSPEED_HAVE_SDL)
endif()
starspeed_copy_runtime_dlls(starspeed)
add_subdirectory(studio)
