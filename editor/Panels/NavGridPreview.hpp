#pragma once

#include "Panels/CollisionLayers.hpp"

#include <ASGE/Core/ECS/Registry.hpp>

/**
 * @brief Sets the layer count of every NavArea from the named layers.
 *
 * Returns true if any NavArea changed.
 */
bool SyncNavLayerCount( asge::ecs::Registry& ioRegistry, CollisionLayerNames const& inNames ) noexcept;

/** @brief Sizes a NavArea to cover inSize world units with cells of inCellSize */
void FitNavArea(
    asge::ecs::Registry& ioRegistry, asge::ecs::Entity inEntity, asge::math::Float2 inSize,
    float inCellSize ) noexcept;

/** @brief The cell count per side needed to cover inLength world units */
unsigned NavCells( float inLength, float inCellSize ) noexcept;

/** @brief Draws the live preview window of the scene's NavGrid */
void DrawNavGridPreview(
    bool& ioOpen, asge::ecs::Registry& ioRegistry, CollisionLayerNames const& inNames ) noexcept;
