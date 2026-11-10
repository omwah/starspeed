add_library(starspeed_game_animation STATIC common/animation/animation_system.cpp)
add_library(starspeed::game_animation ALIAS starspeed_game_animation)
target_include_directories(starspeed_game_animation PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_animation PUBLIC starspeed::core)

add_library(starspeed_game_world STATIC common/world/components.cpp common/world/world_save.cpp)
add_library(starspeed::game_world ALIAS starspeed_game_world)
target_include_directories(starspeed_game_world PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_world PUBLIC starspeed::content starspeed::save EnTT::EnTT)
