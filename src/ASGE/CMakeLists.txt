add_library(ASGE STATIC
    # System (OS/window/input) events of the Engine
    SystemEvents/Translation/SDL_TranslationUnit.cpp
    SystemEvents/SystemEvents.cpp

    # Queryable input state, built on top of the event system
    Input/InputState.cpp
    Input/InputSystem.cpp

    # Video and Graphic portion with Renderers and others
    Video/VideoSystem.cpp
    Video/Graphics/GraphicsFactory.cpp
    Video/Graphics/Camera.cpp
    Video/Graphics/Renderer.cpp
    Video/Graphics/Rendering/SDL/SDLRenderer.cpp
    Video/Graphics/Rendering/SDL/SDLTexture.cpp
    Video/Graphics/Rendering/SDL/SDLPixelFormat.cpp
    Video/Graphics/Windowing/SDL/SDLWindow.cpp

    # Audio Device initialization
    Audio/AudioStream.cpp
    Audio/AudioDevice.cpp

    # Engine Logger
    Core/Logger/Logger.cpp

    # Timers or timing utils for the engine
    Core/Time/TimeUtils.cpp
    Core/Time/Time.cpp
    Core/Time/Clock.cpp
    Core/Time/Stopwatch.cpp

    # Math utilities implementation
    Core/Math/LinearAlgebra/Vector2.cpp
    Core/Math/Geometry/Circle.cpp
    Core/Math/Geometry/Collision.cpp
    Core/Math/Geometry/Angle.cpp
    Core/Math/Interpolation/CatmullRomSpline.cpp
    Core/Math/Geometry/Rect.cpp
    Core/Math/Interpolation/Easing.cpp

    # Core graphics value types (backend-agnostic; PixelFormat is header-only)
    Core/Graphics/Color.cpp

    # Core media assets (loaded/decoded resources: Image, Font, AudioClip)
    Core/Media/Image.cpp
    Core/Media/Font.cpp
    Core/Media/AudioClip.cpp

    # Concurrency utilities
    Core/Concurrent/Thread.cpp
    Core/Concurrent/Context.cpp
    Core/Concurrent/ThreadPool.cpp

    # Allocators utilities
    Core/Memory/LinearAllocator.cpp

    # Configuration utilities
    Core/Formats/TOML/TOML_Parser.cpp
    Core/Formats/XML/XML.cpp
    Core/Configuration/ConfigurationManager.cpp

    # String utilities
    Core/Strings.cpp

    # Reflection
    Core/Meta/Reflection/FieldInfo.cpp
    Core/Meta/Reflection/ModuleLoader.cpp
    Core/Meta/Reflection/TypeInfo.cpp
    Core/Meta/Reflection/TypeRegistry.cpp

    # Filesystem utilities
    Core/Filesystem/FileIO.cpp
    Core/Filesystem/FileMetadata.cpp
    Core/Filesystem/FileWatcher.cpp
    Core/Filesystem/VirtualFileSystem.cpp

    # Profiling utilities
    Core/Profiling/TimingProfiler.cpp

    # Entity-Component-System
    Core/ECS/Registry.cpp
    Core/ECS/Hierarchy.cpp

    # Spatial Core components
    Core/Spatial/QuadTree.cpp

    # ECS components
    Game/Components/Transform.cpp
    Game/Components/Hierarchy.cpp
    Game/Components/Velocity.cpp
    Game/Components/Rigidbody.cpp
    Game/Components/Collider.cpp
    Game/Components/Sprite.cpp
    Game/Utils/SpriteGeometry.cpp
    Game/Components/Animator.cpp
    Game/Components/AudioSource.cpp
    Game/Components/Camera.cpp
    Game/Components/Path.cpp
    Game/Components/PathFollow.cpp
    Game/Components/Name.cpp
    Game/Components/RenderInfo.cpp
    Game/Components/UI/Common.cpp
    Game/Components/UI/UIButton.cpp
    Game/Components/UI/UIStateAppearance.cpp
    Game/Components/UI/UILabel.cpp
    Game/Components/UI/UICheckbox.cpp
    Game/Components/UI/UISlider.cpp
    Game/Components/UI/UIProgressBar.cpp
    Game/Components/UI/UIPanel.cpp
    Game/Components/UI/UILayoutItem.cpp

    # Gameplay systems built on top of the ECS
    Game/Systems/PhysicsSystem.cpp
    Game/Systems/PhysicsDebugSystem.cpp
    Game/Systems/RenderSystem.cpp
    Game/Systems/AudioSystem.cpp
    Game/Systems/TransformPropagationSystem.cpp
    Game/Systems/UISystem.cpp
    Game/Systems/AnimatorSystem.cpp

    # Quests
    Game/Design/Quests/QuestData.cpp
    Game/Design/Quests/QuestEventRegistry.cpp
    Game/Design/Quests/QuestFilterTypes.cpp
    Game/Design/Quests/QuestLoader.cpp
    Game/Design/Quests/QuestManager.cpp

    # Asset Manager
    Game/Assets/AssetManager.cpp
    Game/Assets/AssetResolver.cpp
    Game/Assets/AnimXml.cpp
    Game/Assets/AnimStateMachine.cpp
    Game/Assets/AnimationClipSet.cpp
    Game/Assets/FrameTable.cpp
    Game/Assets/ScenePrefab.cpp

    # Scene management and component TOML (de)serialization
    Game/Project/Project.cpp
    Game/Scene/Serialize.cpp
    Game/Scene/SceneSerializer.cpp
    Game/Scene/SceneManager.cpp
    Game/Scene/IdContext.cpp

    # Game Events
    Game/Signals.cpp

    # Game UI
    Game/UI.cpp
)

add_library(ASGE::ASGE ALIAS ASGE)

target_link_libraries(ASGE PUBLIC SDL3::SDL3)
target_link_libraries(ASGE PRIVATE stb::stb)
target_link_libraries(ASGE PRIVATE stb::stb_vorbis)

if(APPLE)
    target_link_libraries(ASGE PRIVATE "-framework CoreServices")
endif()
target_include_directories(ASGE
    PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/..>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")

if(ASGE_INSTALL)
    install(
        TARGETS ASGE stb stb_vorbis
        EXPORT ASGETargets
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )

    install(
        DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/ASGE"
        FILES_MATCHING PATTERN "*.hpp"
    )
endif()