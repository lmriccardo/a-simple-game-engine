include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(gtest_build_tests OFF CACHE BOOL "" FORCE)
set(gtest_build_samples OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)
target_sources(gtest_main INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/TempDirEnvironment.cpp")

# Discover tests when ctest runs, not as a post-link step: a slow first launch of a
# freshly linked binary otherwise trips the 5 s discovery timeout and fails the build.
# Each gtest_discover_tests call also raises DISCOVERY_TIMEOUT: a cold Windows runner can
# take longer than 5 s to launch a binary even then, and CMake has no variable for it.
set(CMAKE_GTEST_DISCOVER_TESTS_DISCOVERY_MODE PRE_TEST)

add_subdirectory(unit)
add_subdirectory(integration)
