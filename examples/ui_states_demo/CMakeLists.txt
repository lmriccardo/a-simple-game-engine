add_executable(ui_states_demo
    Game.cpp
    main.cpp
)
target_link_libraries(ui_states_demo PRIVATE ASGE)
target_compile_definitions(ui_states_demo
    PRIVATE ASGE_UI_STATES_DEMO_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets")
set_target_properties(ui_states_demo
    PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")

setup_example(ui_states_demo)
