#pragma once

#include <vector>
#include <concepts>
#include <limits>

#include <ASGE/Core/Math/Conversions.hpp>

#include "NavGridSpec.hpp"
#include "../Grid2D.hpp"

namespace asge::spatial::navgrid
{

/**
 * @brief Uniform 2D grid over a rectangular region of the world,
 *        in which each cell stores a traversal cost, and which
 *        exposes the graph that a search runs on.
 */
template<typename T> requires std::is_default_constructible_v<T>
class NavGrid final : public Grid2D<T>
{
    using Base = Grid2D<T>;

    T              m_Default;    // The default input value for each cell
    NavGridSpec    m_Spec;       // The spec this grid is constructed on
    std::uint32_t  m_Version{0}; // The version of the grid

    T m_MinCost{ std::numeric_limits<T>::max() }; // The minimum cost so far

    static constexpr T k_Blocked = T{};
public:
    explicit NavGrid( NavGridSpec inSpec, T const inDefaultValue = k_Blocked ) 
        : Base(inSpec.m_Shape, inDefaultValue), m_Default( inDefaultValue )
        , m_Spec( std::move(inSpec) )
    {}

    /** @brief Reset the entire navgrid with default value */
    void Reset() noexcept { Fill( m_Default ); }

    /** @brief Check if a cell is walkable */
    bool Walkable( math::Int642 inCell ) const noexcept
    {
        return InBounds( inCell ) && At( inCell ) != k_Blocked;
    }

    /** @brief Marks a cell as blocked */
    void SetBlocked( math::Int642 inCell ) noexcept { At( inCell ) = k_Blocked; }

    /** 
     * @brief Set the cost of a single cell in the grid and update mincost.
     * 
     * If the input cost is equal to the cost of blocked cells then this operation 
     * bumps it into the cell rather then setting the input cost. It also updates 
     * the min cost of the entire grid.
     */
    void SetCost( math::Int642 inCell, T inCost ) noexcept 
    {
        if ( inCost == k_Blocked ) SetBlocked( inCell ); return;
        if ( inCost < m_MinCost ) m_MinCost = inCost;
        At(inCell) = inCost;
    }

    /** @brief Returns the minimum cost in the entire grid */
    T MinCost() const noexcept { return m_MinCost; }

    /** @brief Increase the version number of the grid */
    void IncreaseVersion() noexcept { ++m_Version; }

    /** @brief Returns a conversion from world to grid coordinate */
    math::Int642 WorldToCell( math::Float2 inWorldPos ) const noexcept
    {
        return math::WorldToCell( m_Spec.m_Origin, m_Spec.m_Resolution, inWorldPos );
    }

    /** @brief Returns a conversion from grid to world coordinate */
    math::Float2 CellToWorld( math::Int642 inCell ) const noexcept
    {
        return math::CellToWorld( m_Spec.m_Origin, m_Spec.m_Resolution, inCell );
    }

    /** @brief Returns a const reference of grid spec */
    NavGridSpec const& Spec() const noexcept { return m_Spec; }
};

}