add_executable(ASGE_FormatsTests
    TOMLParserTests.cpp
    TOMLBuilderTests.cpp
    XMLParserTests.cpp
)

target_link_libraries(ASGE_FormatsTests
    PRIVATE
        ASGE
        GTest::gtest_main
)

target_compile_options(ASGE_FormatsTests
    PRIVATE
        $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:
            -Wall -Wextra -Wpedantic
        >
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)

if(WIN32)
    add_custom_command(TARGET ASGE_FormatsTests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:ASGE_FormatsTests>
    )
endif()

include(GoogleTest)
gtest_discover_tests(ASGE_FormatsTests DISCOVERY_TIMEOUT 60)
