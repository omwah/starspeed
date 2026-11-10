add_library(starspeed_game_animation STATIC common/animation/animation_system.cpp)
add_library(starspeed::game_animation ALIAS starspeed_game_animation)
target_include_directories(starspeed_game_animation PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_animation PUBLIC starspeed::core)

add_library(starspeed_game_world STATIC common/world/components.cpp common/world/world_save.cpp)
add_library(starspeed::game_world ALIAS starspeed_game_world)
target_include_directories(starspeed_game_world PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_world PUBLIC starspeed::content starspeed::save EnTT::EnTT)

add_library(starspeed_game_ui STATIC common/ui/ui.cpp common/ui/screen.cpp)
add_library(starspeed::game_ui ALIAS starspeed_game_ui)
target_include_directories(starspeed_game_ui PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_ui PUBLIC starspeed::render starspeed::input starspeed::content)

add_library(starspeed_game_dialog STATIC common/dialog/dialog.cpp)
add_library(starspeed::game_dialog ALIAS starspeed_game_dialog)
target_include_directories(starspeed_game_dialog PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dialog PUBLIC starspeed::content starspeed::core nlohmann_json::nlohmann_json)
