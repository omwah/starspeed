add_library(starspeed_input STATIC input.cpp recording.cpp)
add_library(starspeed::input ALIAS starspeed_input)
target_include_directories(starspeed_input PUBLIC ${PROJECT_SOURCE_DIR}/engine)
