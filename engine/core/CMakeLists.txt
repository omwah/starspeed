add_library(starspeed_core STATIC sim_clock.cpp rng.cpp sha256.cpp frame_stages.cpp process_stats.cpp
                              work_pool.cpp words.cpp program_folder.cpp script_watch.cpp)
add_library(starspeed::core ALIAS starspeed_core)
target_include_directories(starspeed_core PUBLIC ${PROJECT_SOURCE_DIR}/engine)
# The English words of the game and the tools, built in from the file they are written in.
starspeed_words_header(${CMAKE_CURRENT_BINARY_DIR}/generated/starspeed_words_en.h starspeed_english
                       ${PROJECT_SOURCE_DIR}/lang/en.json)
target_include_directories(starspeed_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(starspeed_core PRIVATE nlohmann_json::nlohmann_json)
# (The painters share their work among threads: work_pool.h.)
find_package(Threads REQUIRED)
target_link_libraries(starspeed_core PRIVATE Threads::Threads)
if(WIN32)
  # (The memory the process has used and the processor's name, for reports of speed.)
  target_link_libraries(starspeed_core PRIVATE psapi advapi32)
endif()
