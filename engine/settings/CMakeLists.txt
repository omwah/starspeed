add_library(starspeed_settings STATIC settings.cpp settings_file.cpp)
add_library(starspeed::settings ALIAS starspeed_settings)
target_include_directories(starspeed_settings PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_settings PUBLIC starspeed::core starspeed::input
                      PRIVATE tomlplusplus::tomlplusplus)
