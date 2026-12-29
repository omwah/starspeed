add_library(starspeed_script STATIC lua_runtime.cpp lua_fail.cpp)
add_library(starspeed::script ALIAS starspeed_script)
target_include_directories(starspeed_script PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_script PUBLIC starspeed::core PRIVATE starspeed::lua)
