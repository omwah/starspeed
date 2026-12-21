add_library(starspeed_sim STATIC schedule.cpp simulation.cpp frame_pacing.cpp display_clock.cpp refresh_grid.cpp frame_cadence.cpp)
add_library(starspeed::sim ALIAS starspeed_sim)
target_include_directories(starspeed_sim PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_sim PUBLIC starspeed::core starspeed::ext EnTT::EnTT)
