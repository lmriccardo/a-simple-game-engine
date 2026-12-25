#pragma once

#include <span>
#include <ASGE/Core/Math/Geometry/Rect.hpp>

#include "NavGrid.hpp"

namespace asge::spatial::navgrid
{

/** @brief A world-space rectangle that blocks some layers */
struct Obstacle
{
    math::Rect m_Rect;                 // World-space area it covers
    LayerMask  m_Layer{ k_AllLayers }; // Layers it blocks
};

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
void Rebake( NavGrid& ioGrid, CellRect inDirty, Obstacles inObstacles );

}