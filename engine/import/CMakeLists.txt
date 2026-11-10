add_library(starspeed_import STATIC detect.cpp)
add_library(starspeed::import ALIAS starspeed_import)
target_include_directories(starspeed_import PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_import PUBLIC starspeed::core starspeed::vfs starspeed::formats starspeed::content)
