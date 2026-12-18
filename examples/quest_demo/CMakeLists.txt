add_executable(quest_demo
    main.cpp
)
target_link_libraries(quest_demo PRIVATE ASGE)
target_compile_definitions(quest_demo
    PRIVATE ASGE_QUEST_DEMO_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
set_target_properties(quest_demo
    PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")

setup_example(quest_demo)
