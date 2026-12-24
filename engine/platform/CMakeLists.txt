# Name mapping with no SDL dependency (so it is testable everywhere).
add_library(starspeed_platform_codes STATIC codes.cpp present_mode.cpp)
target_include_directories(starspeed_platform_codes PUBLIC ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(starspeed_platform_codes PUBLIC starspeed::input)

# The GPU (Vulkan through SDL's GPU API) for the mesh painter; OFF builds without it.
option(STARSPEED_GPU "Build the GPU path (SDL's GPU API, Vulkan and SPIR-V)" ON)

if(SDL3_FOUND AND DEFINED SDL3_VERSION AND SDL3_VERSION VERSION_LESS 3.2)
  message(WARNING "SDL ${SDL3_VERSION} is older than 3.2: the platform layer and launcher are not built")
elseif(SDL3_FOUND)
  add_library(starspeed_platform STATIC sdl_platform.cpp child_process.cpp)
  add_library(starspeed::platform ALIAS starspeed_platform)
  target_include_directories(starspeed_platform PUBLIC ${PROJECT_SOURCE_DIR}/engine)
  target_link_libraries(starspeed_platform PUBLIC starspeed::core starspeed::input
                        starspeed::content starspeed::audio starspeed::render PRIVATE SDL3::SDL3 starspeed_platform_codes)
  if(STARSPEED_GPU)
    target_sources(starspeed_platform PRIVATE sdl_gpu.cpp gpu_layer.cpp gpu_frames.cpp overlay_text.cpp gpu_offscreen.cpp)
    target_compile_definitions(starspeed_platform PUBLIC STARSPEED_HAVE_GPU)
  else()
    message(STATUS "STARSPEED_GPU is OFF: no GPU path; new models are drawn by the software painter")
  endif()
else()
  message(STATUS "SDL3 not found: the platform layer and launcher are not built")
endif()
