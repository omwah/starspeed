add_library(starspeed_content INTERFACE)
add_library(starspeed::content ALIAS starspeed_content)
target_include_directories(starspeed_content INTERFACE ${PROJECT_SOURCE_DIR}/engine)
