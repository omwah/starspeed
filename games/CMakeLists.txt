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

add_library(starspeed_game_screens STATIC common/screens/screens.cpp)
add_library(starspeed::game_screens ALIAS starspeed_game_screens)
target_include_directories(starspeed_game_screens PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_screens PUBLIC starspeed::game_ui starspeed::game_world starspeed::game_dialog starspeed::game_trade starspeed::game_survey starspeed::formats)

add_library(starspeed_game_session STATIC common/session.cpp)
add_library(starspeed::game_session ALIAS starspeed_game_session)
target_include_directories(starspeed_game_session PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_session PUBLIC starspeed::game_ui starspeed::render starspeed::input)

include(embed_text)
starspeed_embed_text(${CMAKE_CURRENT_BINARY_DIR}/embedded_dialogs.cpp "games/lightspeed/embedded_dialogs.h"
  starspeed::games::lightspeed::embedded_dialog fel=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/dialog/fel.json
  stentor=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/dialog/stentor.json
  lutin=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/dialog/lutin.json
  didin=${CMAKE_CURRENT_SOURCE_DIR}/lightspeed/dialog/didin.json)
add_library(starspeed_game_lightspeed STATIC lightspeed/lightspeed_game.cpp ${CMAKE_CURRENT_BINARY_DIR}/embedded_dialogs.cpp)
add_library(starspeed::game_lightspeed ALIAS starspeed_game_lightspeed)
target_include_directories(starspeed_game_lightspeed PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_lightspeed PUBLIC starspeed::game_survey starspeed::game_screens starspeed::game_session starspeed::import
                      starspeed::formats starspeed::vfs starspeed::save)

add_library(starspeed_game_trade STATIC common/trade/trade.cpp common/trade/trade_components.cpp)
add_library(starspeed::game_trade ALIAS starspeed_game_trade)
target_include_directories(starspeed_game_trade PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_trade PUBLIC starspeed::core starspeed::save)

add_library(starspeed_game_survey STATIC common/survey/survey.cpp)
add_library(starspeed::game_survey ALIAS starspeed_game_survey)
target_include_directories(starspeed_game_survey PUBLIC ${PROJECT_SOURCE_DIR})
target_link_libraries(starspeed_game_survey PUBLIC starspeed::core starspeed::save)
