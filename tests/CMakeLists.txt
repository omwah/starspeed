include(GoogleTest)

add_executable(starspeed_unit_tests
  unit/sim_clock_test.cpp unit/wrap_test.cpp unit/fixed_test.cpp unit/rng_test.cpp unit/registry_test.cpp unit/event_bus_test.cpp unit/mod_test.cpp
  unit/vfs_test.cpp unit/content_test.cpp unit/sim_test.cpp
  unit/input_test.cpp unit/settings_test.cpp)
target_link_libraries(starspeed_unit_tests PRIVATE starspeed::core starspeed::ext starspeed::vfs starspeed::content starspeed::sim starspeed::input starspeed::settings GTest::gtest_main)
gtest_discover_tests(starspeed_unit_tests)
