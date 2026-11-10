include(GoogleTest)

add_executable(starspeed_unit_tests
  smoke/boot_smoke_test.cpp
  unit/sim_clock_test.cpp unit/wrap_test.cpp unit/fixed_test.cpp unit/rng_test.cpp unit/registry_test.cpp unit/event_bus_test.cpp unit/mod_test.cpp
  unit/vfs_test.cpp unit/content_test.cpp unit/sim_test.cpp
  unit/input_test.cpp unit/settings_test.cpp unit/platform_codes_test.cpp)
target_link_libraries(starspeed_unit_tests PRIVATE starspeed::core starspeed::ext starspeed::vfs starspeed::content starspeed::sim starspeed::input starspeed::settings starspeed_platform_codes GTest::gtest_main)
gtest_discover_tests(starspeed_unit_tests)

if(TARGET starspeed::platform)
  add_executable(starspeed_platform_tests platform_headless_test.cpp)
  target_link_libraries(starspeed_platform_tests PRIVATE starspeed::platform GTest::gtest_main)
  gtest_discover_tests(starspeed_platform_tests)
endif()
