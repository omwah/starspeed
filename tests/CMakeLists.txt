include(GoogleTest)

add_executable(starspeed_unit_tests unit/sim_clock_test.cpp)
target_link_libraries(starspeed_unit_tests PRIVATE starspeed::core GTest::gtest_main)
gtest_discover_tests(starspeed_unit_tests)
