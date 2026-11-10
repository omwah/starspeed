add_library(starspeed_core STATIC sim_clock.cpp rng.cpp sha256.cpp)
add_library(starspeed::core ALIAS starspeed_core)
target_include_directories(starspeed_core PUBLIC ${PROJECT_SOURCE_DIR}/engine)
