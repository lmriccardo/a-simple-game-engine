#pragma once

#include "Panels/CollisionLayers.hpp"

#include <ASGE/Core/ECS/Registry.hpp>

/**
 * @brief Sets the layer count of every NavArea from the named layers.
 *
 * Returns true if any NavArea changed.
 */
bool SyncNavLayerCount( asge::ecs::Registry& ioRegistry, CollisionLayerNames const& inNames ) noexcept;

/** @brief Sizes a NavArea to cover the game window with cells of inCellSize */
void FitNavArea(
    asge::ecs::Registry& ioRegistry, asge::ecs::Entity inEntity, float inCellSize,
    int inWidth, int inHeight ) noexcept;

/** @brief Draws the live preview window of the scene's NavGrid */
void DrawNavGridPreview(
    bool& ioOpen, asge::ecs::Registry& ioRegistry, CollisionLayerNames const& inNames ) noexcept;
