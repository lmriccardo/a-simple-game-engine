#pragma once

#include <span>
#include <ASGE/Core/Math/Geometry/Rect.hpp>

#include "NavGrid.hpp"

namespace asge::spatial::navgrid
{

using Obstacles = std::span<const math::Rect>;
using CellRect = RectRegion;

void BakeAll( NavGrid& ioGrid, Obstacles inObstacles, float inBaseCost );

/**
 * @brief Bakes again only the cells inside inDirty.
 *
 * inObstacles is every current obstacle, and inDirty must cover both where a
 * changed one was and where it is now. Costs inside it return to inBaseCost.
 */
void Rebake( NavGrid& ioGrid, CellRect inDirty, Obstacles inObstacles, float inBaseCost );

}