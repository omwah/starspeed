# The original games' side: the libraries only the original games run on (layer dos16, cmake/layers.cmake).
include(embed_text)

# The original games' fight: their world of objects, its rules, the turret and the fight's hash.
add_library(starspeed_game_dos16_combat STATIC combat/combat.cpp combat/world.cpp combat/turret.cpp
                                                combat/fight_hash.cpp combat/dos_fight.cpp)
add_library(starspeed::game_dos16_combat ALIAS starspeed_game_dos16_combat)
target_include_directories(starspeed_game_dos16_combat PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_combat PUBLIC starspeed::game_combat starspeed::core starspeed::game_flight starspeed::game_space3d starspeed::game_trade)
target_link_libraries(starspeed_game_dos16_combat PRIVATE nlohmann_json::nlohmann_json)

# The original games' presentation: their software renderer of 3D models, and their models drawn by
# the GPU in the optional mode.
add_library(starspeed_game_dos16_present STATIC space3d/object_renderer.cpp present/original_presentation.cpp present/kept_models.cpp present/original_meshes.cpp)
add_library(starspeed::game_dos16_present ALIAS starspeed_game_dos16_present)
target_include_directories(starspeed_game_dos16_present PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_present PUBLIC starspeed::game_present starspeed::game_space3d starspeed::formats starspeed::render)

# The opening movie.
add_library(starspeed_game_opening STATIC opening/space_scene.cpp opening/space_view.cpp)
add_library(starspeed::game_opening ALIAS starspeed_game_opening)
target_include_directories(starspeed_game_opening PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_opening PUBLIC starspeed::core starspeed::game_flight starspeed::game_dos16_combat starspeed::game_present starspeed::game_dos16_present starspeed::formats)

# The original games' screens of their own: the fight's view, the cockpit of their fights and the opening movie's
# screen.
add_library(starspeed_game_dos16_screens STATIC screens/fight_view.cpp screens/dos_combat_screen.cpp screens/opening_screen.cpp)
add_library(starspeed::game_dos16_screens ALIAS starspeed_game_dos16_screens)
target_include_directories(starspeed_game_dos16_screens PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_screens PUBLIC starspeed::game_screens starspeed::game_combat_screen starspeed::game_opening starspeed::game_dos16_combat starspeed::game_dos16_present)

starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_ship_stats.cpp "games/dos16/supply/embedded_ship_stats.h"
  starspeed::games::supply::embedded_ship_stats ship_stats=${PROJECT_SOURCE_DIR}/games/originals/combat/ship_stats.json)

# The original games' content: read from their files, and their pages' layouts.
add_library(starspeed_game_dos16_content STATIC ${CMAKE_CURRENT_BINARY_DIR}/embedded_ship_stats.cpp
    supply/original_content.cpp supply/original_engine_room.cpp supply/original_trade_layout.cpp
    supply/original_talk_layout.cpp supply/original_ending_layout.cpp)
add_library(starspeed::game_dos16_content ALIAS starspeed_game_dos16_content)
target_include_directories(starspeed_game_dos16_content PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_content PUBLIC starspeed::game_campaign_text starspeed::game_dos16_combat starspeed::game_screens starspeed::import
                      starspeed::formats starspeed::dos16_formats starspeed::vfs starspeed::game_trade starspeed::game_flight starspeed::game_space3d starspeed::game_world)
target_link_libraries(starspeed_game_dos16_content PRIVATE nlohmann_json::nlohmann_json)

# What the original games' side gives the campaign: a campaign loaded from an original's files, and the
# codec of their saved games.
add_library(starspeed_game_dos16_campaign STATIC campaign/original_campaign.cpp campaign/original_ending.cpp campaign/original_save.cpp)
add_library(starspeed::game_dos16_campaign ALIAS starspeed_game_dos16_campaign)
target_include_directories(starspeed_game_dos16_campaign PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_campaign PUBLIC starspeed::game_campaign starspeed::game_dos16_content starspeed::import starspeed::formats starspeed::dos16_formats)

# How a run of an original game goes: the release found by its files, its models drawn by the GPU
# on request, each frame of its cockpit held to a 60 Hz display's refreshes.
add_library(starspeed_game_dos16_run STATIC host/original_run.cpp)
add_library(starspeed::game_dos16_run ALIAS starspeed_game_dos16_run)
target_include_directories(starspeed_game_dos16_run PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_dos16_run PUBLIC starspeed::game_host starspeed::game_session starspeed::game_campaign starspeed::game_dos16_campaign starspeed::game_dos16_present starspeed::import)

if(TARGET starspeed::game_script)
  # The original games' flat world as the scripts' species fly it.
  add_library(starspeed_game_dos16_script STATIC script/lua_flat_fight.cpp)
  add_library(starspeed::game_dos16_script ALIAS starspeed_game_dos16_script)
  target_include_directories(starspeed_game_dos16_script PUBLIC ${PROJECT_SOURCE_DIR})
  target_link_libraries(starspeed_game_dos16_script PUBLIC starspeed::game_script starspeed::game_dos16_combat PRIVATE starspeed::lua)
endif()
