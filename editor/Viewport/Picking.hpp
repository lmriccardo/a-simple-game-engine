#pragma once

#include <optional>
#include <vector>

#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Video/Graphics/Renderer.hpp>

#include "Panels/Inspector.hpp"

/**
 * @brief The topmost pickable entity under inWorldPos in draw order, or Entity::Null().
 *
 * Entities of additive (read-only) scenes are never picked.
 */
asge::ecs::Entity PickEntityAt(
    asge::ecs::Registry& inRegistry, asge::math::Float2 inWorldPos,
    std::vector<AdditiveSceneEntities> const& inAdditive ) noexcept;

/** @brief Index of the waypoint within a fixed screen-space radius of inScreenPos, or -1. */
int PickWaypointAt(
    asge::video::IRenderer const& inRenderer, asge::game::components::Transform const& inRoute,
    std::vector<asge::math::Float2> const& inWaypoints, asge::math::Float2 inScreenPos ) noexcept;

/** @brief Grid-snaps inWorld, then (with inShift) axis-locks it to inPreviousWorld. */
asge::math::Float2 SnapWaypointWorld(
    asge::math::Float2 inWorld, std::optional<asge::math::Float2> inPreviousWorld,
    bool inShift, bool inSnapToGrid, float inGridSpacing ) noexcept;
