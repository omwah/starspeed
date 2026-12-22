# The cadence the original games' cockpit is shown at (each frame held 4 refreshes at 60 Hz).
add_library(starspeed_dos16_sim STATIC frame_cadence.cpp)
add_library(starspeed::dos16_sim ALIAS starspeed_dos16_sim)
target_include_directories(starspeed_dos16_sim PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_dos16_sim PUBLIC starspeed::core)
