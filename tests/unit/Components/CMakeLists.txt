add_executable(ASGE_ComponentsTest
    SerializeTests.cpp
    ReflectSerializerTests.cpp
    SpriteTests.cpp
    HierarchyTests.cpp
    PathFollowTests.cpp
    UISliderTests.cpp
)

target_link_libraries(ASGE_ComponentsTest
    PRIVATE
        ASGE
        GTest::gtest_main
)

target_compile_options(ASGE_ComponentsTest
    PRIVATE
        $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:
            -Wall -Wextra -Wpedantic
        >
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)

if(WIN32)
    add_custom_command(TARGET ASGE_ComponentsTest POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:ASGE_ComponentsTest>
    )
endif()

include(GoogleTest)
gtest_discover_tests(ASGE_ComponentsTest DISCOVERY_TIMEOUT 60)
