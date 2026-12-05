#pragma once

#include <tuple>

#include <ASGE/Core/ECS/Hierarchy.hpp>
#include <ASGE/Core/ECS/Markers.hpp>

#include "Components/Transform.hpp"
#include "Components/Velocity.hpp"
#include "Components/Sprite.hpp"
#include "Components/Collider.hpp"
#include "Components/Rigidbody.hpp"
#include "Components/Animator.hpp"
#include "Components/AudioSource.hpp"
#include "Components/Camera.hpp"
#include "Components/Path.hpp"
#include "Components/PathFollow.hpp"
#include "Components/Hierarchy.hpp"
#include "Components/Name.hpp"
#include "Components/RenderInfo.hpp"
#include "Components/UI/Common.hpp"
#include "Components/UI/UIButton.hpp"
#include "Components/UI/UIStateAppearance.hpp"
#include "Components/UI/UILabel.hpp"
#include "Components/UI/UICheckbox.hpp"
#include "Components/UI/UISlider.hpp"
#include "Components/UI/UIPanel.hpp"
#include "Components/UI/UILayoutItem.hpp"
#include "Components/UI/UIProgressBar.hpp"
#include "Components/UI/UIDebugOverlay.hpp"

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
    Animator, UIStateAppearance
>;

/**
 * @brief Every component type belonging to the UI subsystem.
 *
 * Part of SerializableComponents, so a scene file round-trips them too.
 */
using UIComponents = std::tuple<
    UIButton, UIRect, Interactable, UILabel, UICheckbox, UISlider, UIPanel, UILayoutItem, UIStateAppearance>;

}
