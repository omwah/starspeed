# The engine parts only the original games use (their layer is dos16, cmake/layers.cmake): the readers of their
# files no shared code reads, their sound drivers, the cadence their cockpit is shown at, and the import.
add_subdirectory(formats)
add_subdirectory(audio)
add_subdirectory(sim)
add_subdirectory(import)
