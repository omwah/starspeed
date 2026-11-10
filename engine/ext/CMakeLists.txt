add_library(starspeed_ext INTERFACE)
add_library(starspeed::ext ALIAS starspeed_ext)
target_include_directories(starspeed_ext INTERFACE ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_ext INTERFACE starspeed::core)
