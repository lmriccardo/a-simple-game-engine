#pragma once

#include <span>

#include "NavGrid.hpp"

namespace asge::spatial::navgrid
{

using Obstacles = std::span<const Obstacle>;
using CellRect = RectRegion;

/** @brief Rebuilds the whole grid: terrain at inBaseCost, then every obstacle */
void BakeAll( NavGrid& ioGrid, Obstacles inObstacles, float inBaseCost );

/**
 * @brief Bakes again only the obstacles inside inDirty.
 *
 * inObstacles is every current obstacle, and inDirty must cover both where a
 * changed one was and where it is now. Terrain costs are not changed.
 */
void Rebake( NavGrid& ioGrid, CellRect inDirty, Obstacles inObstacles, bool inRebuild = true );

/** @brief Rebake version with an input WorldCoordinate inDirty rect */
void Rebake( NavGrid& ioGrid, math::Rect inDirty, Obstacles inObstacles, bool inRebuild = true );

}