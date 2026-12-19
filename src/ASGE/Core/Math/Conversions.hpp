#pragma once

#include <algorithm>
#include <cmath>

#include "LinearAlgebra/Vector2.hpp"

namespace asge::math
{

inline constexpr Float2 k_Rounder = Float2{.5f, .5f};

/**
 * @brief The grid cell containing the world position inPos.
 *
 * The result may lie outside the grid; check it with InBounds.
 */
inline Int642 WorldToCell( Float2 inOrigin, float inResolution, Float2 inPos ) noexcept
{
    const Float2 scaled = ( inPos - inOrigin ) / inResolution;
    return Int642{ static_cast<std::int64_t>( std::floor( scaled.x() ) ),
                   static_cast<std::int64_t>( std::floor( scaled.y() ) ) };
}

/**
 * @brief The world position of the center of inCell.
 */
inline Float2 CellToWorld( Float2 inOrigin, float inResolution, Int642 inCell ) noexcept
{
    return inOrigin + ( inCell + k_Rounder ) * inResolution;
}

/**
 * @brief True if inCell lies inside a grid of shape inShape.
 */
inline bool InBounds( Int642 inShape, Int642 inCell ) noexcept
{
    return inCell.x() >= 0          && inCell.y() >= 0
        && inCell.x() < inShape.x() && inCell.y() < inShape.y();
}

/**
 * @brief Writes the cell containing inWorldPos to outCell, clamped into the grid.
 *
 * Returns false if the position was outside the grid before clamping.
 */
inline bool WorldToCellBounded( 
    Float2 inOrigin, float inResolution, Int642 inShape, Float2 inWorldPos, Int642& outCell ) noexcept
{
    const Int642 cell = WorldToCell( inOrigin, inResolution, inWorldPos );

    outCell.x() = std::clamp<std::int64_t>( cell.x(), 0, inShape.x() - 1 );
    outCell.y() = std::clamp<std::int64_t>( cell.y(), 0, inShape.y() - 1 );

    return InBounds( inShape, cell );
}

}
