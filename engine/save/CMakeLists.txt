add_library(starspeed_save STATIC save.cpp)
add_library(starspeed::save ALIAS starspeed_save)
target_include_directories(starspeed_save PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_save PUBLIC starspeed::core EnTT::EnTT nlohmann_json::nlohmann_json)
