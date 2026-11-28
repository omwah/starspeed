# Third-party dependencies. Each is taken from find_package (vcpkg or the
# system) when available, otherwise fetched at a pinned release tag.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

function(starspeed_dep name find_name target git_url git_tag)
  find_package(${find_name} CONFIG QUIET GLOBAL)
  if(NOT TARGET ${target})
    message(STATUS "${name}: not found, fetching ${git_tag}")
    FetchContent_Declare(${name} GIT_REPOSITORY ${git_url} GIT_TAG ${git_tag} GIT_SHALLOW ON SYSTEM)
    FetchContent_MakeAvailable(${name})
  endif()
endfunction()

starspeed_dep(entt EnTT EnTT::EnTT https://github.com/skypjack/entt.git v3.14.0)
starspeed_dep(tomlplusplus tomlplusplus tomlplusplus::tomlplusplus
              https://github.com/marzer/tomlplusplus.git v3.4.0)

starspeed_dep(nlohmann_json nlohmann_json nlohmann_json::nlohmann_json
              https://github.com/nlohmann/json.git v3.11.3)

if(STARSPEED_BUILD_TESTS)
  find_package(GTest CONFIG QUIET GLOBAL)
  if(NOT TARGET GTest::gtest_main)
    message(STATUS "GoogleTest: not found, fetching v1.15.2")
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git
                         GIT_TAG v1.15.2 GIT_SHALLOW ON SYSTEM)
    FetchContent_MakeAvailable(googletest)
  endif()
endif()

# SDL3 is optional: without it the platform layer is not built, and the launcher can only run headless.
find_package(SDL3 CONFIG QUIET GLOBAL)
