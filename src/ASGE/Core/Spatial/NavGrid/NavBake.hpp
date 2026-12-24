#pragma once

#include <span>
#include <ASGE/Core/Math/Geometry/Rect.hpp>

#include "NavGrid.hpp"

namespace asge::spatial::navgrid
{

using Obstacles = std::span<const math::Rect>;

void BakeAll( NavGrid& ioGrid, Obstacles inObstacles, float inBaseCost );

}