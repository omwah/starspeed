add_library(starspeed_audio INTERFACE)
add_library(starspeed::audio ALIAS starspeed_audio)
target_include_directories(starspeed_audio INTERFACE ${PROJECT_SOURCE_DIR}/engine)
