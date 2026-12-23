add_executable(ASGE_MetaTests
    RTTITests.cpp
    FieldInfoTests.cpp
    TypeRegistryTests.cpp
    ModuleLoaderTests.cpp
)

target_link_libraries(ASGE_MetaTests
    PRIVATE
        ASGE
        GTest::gtest_main
)

target_compile_options(ASGE_MetaTests
    PRIVATE
        $<$<OR:$<CXX_COMPILER_ID:GNU>,$<CXX_COMPILER_ID:Clang>>:
            -Wall -Wextra -Wpedantic
        >
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive->
)

if(WIN32)
    add_custom_command(TARGET ASGE_MetaTests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            $<TARGET_FILE:SDL3::SDL3>
            $<TARGET_FILE_DIR:ASGE_MetaTests>
    )
endif()

# Modules the ModuleLoader tests load, one per behaviour
foreach(kind GOOD QUEST EXTRA FAILING WRONG_ABI NO_ENTRY)
    set(module ASGE_TestModule_${kind})
    add_library(${module} MODULE TestModule.cpp)
    target_link_libraries(${module} PRIVATE ASGE)
    target_compile_definitions(${module} PRIVATE ASGE_TEST_${kind})
    add_dependencies(ASGE_MetaTests ${module})
    target_compile_definitions(ASGE_MetaTests
        PRIVATE ASGE_MODULE_${kind}="$<TARGET_FILE:${module}>")
endforeach()

include(GoogleTest)
gtest_discover_tests(ASGE_MetaTests DISCOVERY_TIMEOUT 60)
