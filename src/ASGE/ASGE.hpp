#pragma once

/**
 * @mainpage ASGE API Reference
 *
 * ASGE ("A Simple Game Engine") is a modular, lightweight, cross-platform 2D
 * game engine written in C++23 on top of SDL3. This reference is generated
 * from the doc comments on every public and internal declaration under
 * `src/ASGE/` — use the sidebar to browse by namespace or class.
 *
 * For an overview, installation instructions, and runnable examples with
 * screenshots and source, see the rest of the
 * <a href="../index.html">documentation site</a>.
 *
 * Pull in the whole engine through this umbrella header:
 * @code
 * #include <ASGE/ASGE.hpp>
 * @endcode
 */

// General Application
#include <ASGE/Application/Application.hpp>
#include <ASGE/Application/ApplicationConfig.hpp>

// ASGE System Events
#include <ASGE/SystemEvents/Enums.hpp>
#include <ASGE/SystemEvents/SystemEvents.hpp>
#include <ASGE/Input/Keycode.hpp>
#include <ASGE/Input/MouseButton.hpp>
#include <ASGE/Input/InputState.hpp>
#include <ASGE/Input/InputSystem.hpp>

// ASGE Game
#include <ASGE/Game/Game.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/Velocity.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Rigidbody.hpp>
#include <ASGE/Game/Components/Animator.hpp>
#include <ASGE/Game/Components/AudioSource.hpp>
#include <ASGE/Game/Components/Camera.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/UI/Common.hpp>
#include <ASGE/Game/Components/UI/UIButton.hpp>
#include <ASGE/Game/Components/UI/UIStateAppearance.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Game/Components/UI/UICheckbox.hpp>
#include <ASGE/Game/Components/UI/UISlider.hpp>
#include <ASGE/Game/Components/UI/UIPanel.hpp>
#include <ASGE/Game/Components/UI/UILayoutItem.hpp>
#include <ASGE/Game/Components/UI/UIProgressBar.hpp>
#include <ASGE/Game/Components/UI/UIDebugOverlay.hpp>
#include <ASGE/Game/Scene/SerializableComponents.hpp>
#include <ASGE/Game/Utils/SpriteGeometry.hpp>
#include <ASGE/Game/Systems/PhysicsSystem.hpp>
#include <ASGE/Game/Systems/PhysicsDebugSystem.hpp>
#include <ASGE/Game/Systems/RenderSystem.hpp>
#include <ASGE/Game/Systems/AudioSystem.hpp>
#include <ASGE/Game/Systems/TransformPropagationSystem.hpp>
#include <ASGE/Game/Systems/UISystem.hpp>
#include <ASGE/Game/Assets/AssetManager.hpp>
#include <ASGE/Game/Signals.hpp>
#include <ASGE/Game/Resources/ActiveCamera.hpp>
#include <ASGE/Game/Resources/HitEntry.hpp>
#include <ASGE/Game/Resources/ScreenFade.hpp>
#include <ASGE/Game/Design/Quests/QuestManager.hpp>

// ASGE Core ECS functionalities
#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/ECS/Entity.hpp>

// ASGE Core Graphics
#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Core/Media/Font.hpp>
#include <ASGE/Core/Media/Image.hpp>

// ASGE Core Logger
#include <ASGE/Core/Logger/Logger.hpp>

// ASGE Core Timing and Profiling
#include <ASGE/Core/Time/Time.hpp>
#include <ASGE/Core/Profiling/ScopedTimer.hpp>
#include <ASGE/Core/Profiling/TimingProfiler.hpp>

// ASGE Core Math
#include <ASGE/Core/Math/Geometry/Rect.hpp>
#include <ASGE/Core/Math/Geometry/Circle.hpp>
#include <ASGE/Core/Math/Geometry/Angle.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Core/Math/LinearAlgebra/VectorN.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Broadcast.hpp>
#include <ASGE/Core/Math/Interpolation/Easing.hpp>
#include <ASGE/Core/Math/Interpolation/Tween.hpp>
#include <ASGE/Core/Math/Scalar.hpp>

// ASGE Core Patterns
#include <ASGE/Core/Events/Signal.hpp>

// ASGE Core Concurrent
#include <ASGE/Core/Concurrent/Thread.hpp>
#include <ASGE/Core/Concurrent/Context.hpp>
#include <ASGE/Core/Concurrent/ThreadPool.hpp>

// ASGE Core Memory Management
#include <ASGE/Core/Memory/LinearAllocator.hpp>
#include <ASGE/Core/Memory/PoolAllocator.hpp>
#include <ASGE/Core/Memory/StackAllocator.hpp>

// ASGE Core Filesystem
#include <ASGE/Core/Filesystem/FileData.hpp>
#include <ASGE/Core/Filesystem/FileMetadata.hpp>
#include <ASGE/Core/Filesystem/FileIO.hpp>
#include <ASGE/Core/Filesystem/FileWatcher.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>

// ASGE Video 
#include <ASGE/Video/Graphics/Renderer.hpp>
#include <ASGE/Video/Graphics/Window.hpp>
#include <ASGE/Video/GraphicsBackend.hpp>