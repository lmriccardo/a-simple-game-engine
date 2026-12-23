add_executable(ASGE_EditorTests
    CppProjectTests.cpp
    CppBuildTests.cpp
    ToolchainTests.cpp
    BuildOutputTests.cpp
    EntityGroupsTests.cpp
    AssetTreeTests.cpp
    AnimGraphTests.cpp
    QuestDocTests.cpp
    ${CMAKE_SOURCE_DIR}/editor/Cpp/CppProject.cpp
    ${CMAKE_SOURCE_DIR}/editor/Cpp/CppBuild.cpp
    ${CMAKE_SOURCE_DIR}/editor/Cpp/Toolchain.cpp
    ${CMAKE_SOURCE_DIR}/editor/Cpp/BuildOutput.cpp
    ${CMAKE_SOURCE_DIR}/editor/Project/EntityGroups.cpp
    ${CMAKE_SOURCE_DIR}/editor/Project/AssetTree.cpp
    ${CMAKE_SOURCE_DIR}/editor/Designers/AnimGraph/AnimGraph.cpp
    ${CMAKE_SOURCE_DIR}/editor/Designers/Quest/QuestDoc.cpp
)

target_include_directories(ASGE_EditorTests PRIVATE "${CMAKE_SOURCE_DIR}/editor")

target_link_libraries(ASGE_EditorTests
    PRIVATE
        ASGE
        GTest::gtest_main
)

target_compile_options(ASGE_EditorTests
    PRIVATE
        $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:
            -Wall -Wextra -Wpedantic
        >
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)

if(WIN32)
    add_custom_command(TARGET ASGE_EditorTests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:ASGE_EditorTests>
    )
endif()

# ReadModuleEvents loads the module the Meta tests build
add_dependencies(ASGE_EditorTests ASGE_TestModule_QUEST)
target_compile_definitions(ASGE_EditorTests PRIVATE ASGE_MODULE_QUEST="$<TARGET_FILE:ASGE_TestModule_QUEST>")

include(GoogleTest)
gtest_discover_tests(ASGE_EditorTests DISCOVERY_TIMEOUT 60)
