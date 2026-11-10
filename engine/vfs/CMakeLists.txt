add_library(starspeed_vfs STATIC vfs.cpp)
add_library(starspeed::vfs ALIAS starspeed_vfs)
target_include_directories(starspeed_vfs PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_vfs PUBLIC starspeed::core)
