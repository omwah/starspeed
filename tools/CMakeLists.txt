add_executable(starspeed-inspect inspect/main.cpp)
target_link_libraries(starspeed-inspect PRIVATE starspeed::import starspeed::formats starspeed::vfs)

add_executable(starspeed-import import/main.cpp)
target_link_libraries(starspeed-import PRIVATE starspeed::import starspeed::vfs)
