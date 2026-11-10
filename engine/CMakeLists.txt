# Engine libraries, lowest layer first. Each library depends only on those above it.
add_subdirectory(core)
add_subdirectory(ext)
add_subdirectory(vfs)
add_subdirectory(content)
add_subdirectory(sim)
add_subdirectory(input)
add_subdirectory(settings)
