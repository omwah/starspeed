add_library(starspeed_audio STATIC opl_synth.cpp adlib_sequencer.cpp adlib_data.cpp adlib_driver.cpp
                                   mt32_sequencer.cpp mt32_driver.cpp)
add_library(starspeed::audio ALIAS starspeed_audio)
target_include_directories(starspeed_audio PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_audio PUBLIC starspeed_ymfm)
