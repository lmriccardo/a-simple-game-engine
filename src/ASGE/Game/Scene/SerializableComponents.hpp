#pragma once

#include <tuple>

#include <ASGE/Core/ECS/Hierarchy.hpp>
#include <ASGE/Core/ECS/Markers.hpp>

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
#include <ASGE/Game/Components/NavArea.hpp>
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

namespace asge::game::components
{

/**
 * @brief Every component type with a Serializer<T> specialization.
 *
 * The one place a scene (de)serializer needs to know about — for each
 * entity, it folds over this list checking Registry::HasComponent<T> (to
 * save) or TOMLTableView::HasTable(Serializer<T>::kTableName) (to load)
 * for each T, rather than requiring any actual reflection. Adding a new
 * serializable component means adding its type here, alongside its own
 * Serializer<T> specialization.
 */
using SerializableComponents = std::tuple<
    Transform, Velocity, Sprite, Collider, Rigidbody,
    AudioSource, Camera, Path, PathFollow, Name, ecs::components::Hierarchy,
    ecs::markers::Disable, UIButton, RenderInfo, UIRect, Interactable,
    UILabel, UICheckbox, UISlider, UIPanel, UILayoutItem, UIProgressBar,
    Animator, UIStateAppearance, NavArea, NavObstacle
>;

/**
 * @brief Every component type belonging to the UI subsystem.
 *
 * Part of SerializableComponents, so a scene file round-trips them too.
 */
using UIComponents = std::tuple<
    UIButton, UIRect, Interactable, UILabel, UICheckbox, UISlider, UIPanel, UILayoutItem, UIStateAppearance>;

}
