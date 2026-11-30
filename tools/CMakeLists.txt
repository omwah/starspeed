add_executable(starspeed-inspect inspect/main.cpp)
target_link_libraries(starspeed-inspect PRIVATE starspeed::import starspeed::formats starspeed::vfs)
starspeed_copy_runtime_dlls(starspeed-inspect)

add_library(starspeed_port_files STATIC import/port_files.cpp)
add_library(starspeed::port_files ALIAS starspeed_port_files)
target_include_directories(starspeed_port_files PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_port_files PUBLIC starspeed::import starspeed::vfs
                      PRIVATE starspeed::game_dialog_data starspeed::game_sound_data starspeed::game_campaign
                      nlohmann_json::nlohmann_json)

add_executable(starspeed-import import/main.cpp)
target_link_libraries(starspeed-import PRIVATE starspeed::port_files)
starspeed_copy_runtime_dlls(starspeed-import)
