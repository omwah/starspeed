# The label "overnight" of the tests named in ../overnight_tests.txt, put on as ctest reads the tests. In a directory of
# its own, added last, so that every test of ../CMakeLists.txt is known by then.
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES ${CMAKE_CURRENT_SOURCE_DIR}/label.cmake)
