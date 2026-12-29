# Read by ctest itself, each time it lists the tests: gives the tests named in ../overnight_tests.txt the label
# "overnight" beside the one of their layer. (So a test is moved in or out by that file alone, with nothing built again.)
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../overnight_tests.txt" overnight_names REGEX "^[^# ]")
foreach(name IN LISTS overnight_names)
  set_tests_properties("${name}" PROPERTIES LABELS overnight)
endforeach()
