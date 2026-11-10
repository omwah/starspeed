# Name mapping with no SDL dependency (so it is testable everywhere).
add_library(starspeed_platform_codes STATIC codes.cpp)
target_include_directories(starspeed_platform_codes PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_platform_codes PUBLIC starspeed::input)

if(SDL3_FOUND)
  add_library(starspeed_platform STATIC sdl_platform.cpp)
  add_library(starspeed::platform ALIAS starspeed_platform)
  target_include_directories(starspeed_platform PUBLIC ${PROJECT_SOURCE_DIR}/engine)
  target_link_libraries(starspeed_platform PUBLIC starspeed::core starspeed::input
                        starspeed::content starspeed::audio PRIVATE SDL3::SDL3 starspeed_platform_codes)
else()
  message(STATUS "SDL3 not found: the platform layer and launcher are not built")
endif()
