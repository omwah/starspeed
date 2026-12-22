# The original games' sound drivers: the OPL synthesiser, the AdLib driver and the MT-32 driver with their sequencers.
add_library(starspeed_dos16_audio STATIC opl_synth.cpp adlib_sequencer.cpp adlib_data.cpp adlib_driver.cpp
                                         mt32_sequencer.cpp mt32_driver.cpp)
add_library(starspeed::dos16_audio ALIAS starspeed_dos16_audio)
target_include_directories(starspeed_dos16_audio PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_dos16_audio PUBLIC starspeed_ymfm starspeed::core starspeed::audio)
