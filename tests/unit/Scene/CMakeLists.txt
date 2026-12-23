add_executable(ASGE_SceneTests
    SceneSerializerTests.cpp
    SceneManagerTests.cpp
    ScenePrefabTests.cpp
)

target_link_libraries(ASGE_SceneTests
    PRIVATE
        ASGE
        GTest::gtest_main
)

target_compile_options(ASGE_SceneTests
    PRIVATE
        $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:
            -Wall -Wextra -Wpedantic
        >
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)

if(WIN32)
    add_custom_command(TARGET ASGE_SceneTests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:ASGE_SceneTests>
    )
endif()

include(GoogleTest)
gtest_discover_tests(ASGE_SceneTests DISCOVERY_TIMEOUT 60)
