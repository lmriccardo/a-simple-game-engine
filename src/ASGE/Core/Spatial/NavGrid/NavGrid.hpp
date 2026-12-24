#pragma once

#include <limits>

#include "NavGridSpec.hpp"
#include "../Grid2D.hpp"
#include "../PrefixSum2D.hpp"

namespace asge::spatial::navgrid
{

using Cell = math::Int642;
using Cost = float;

/**
 * @brief Uniform 2D grid over a rectangular region of the world,
 *        in which each cell stores a traversal cost, and which
 *        exposes the graph that a search runs on.
 */
class NavGrid final
{
    using size_type = Cell::value_type;

    /**
     * @brief Source container for the Prefix Sum 2D Grid
     * 
     * It holds a const pointer to the NavGrid and provides data
     * as 1/0 depending if the (x,y) is walkable in the navgrid.
     */
    struct GridSatSource
    {
        NavGrid const* m_Grid;

        math::Int642 Shape() const { return m_Grid->Shape(); }
        int operator()( std::int64_t x, std::int64_t y ) const
        {
            return m_Grid->Walkable( { x, y } ) ? 0 : 1;
        }
    };

    using BlockedSum = PrefixSum2D<int, GridSatSource>;

    Grid2D<Cost>   m_Cells;             // Traversal cost of each cell
    Cost           m_Default;           // The default input value for each cell
    NavGridSpec    m_Spec;              // The spec this grid is constructed on
    BlockedSum     m_Blocked;           // Summed area table for blocked cell counting
    Cell           m_DirtyFrom{ 0, 0 }; // First cell the index is stale from

    Cost m_MinCost{ std::numeric_limits<Cost>::max() }; // The minimum cost so far

    static constexpr Cost k_Blocked = .0f;

public:
    explicit NavGrid( NavGridSpec inSpec, Cost const inDefaultValue = k_Blocked ) 
        : m_Cells( inSpec.m_Shape, inDefaultValue ), m_Default( inDefaultValue )
        , m_Spec( std::move(inSpec) ), m_Blocked( { this } )
    {
        ResetMinCost( inDefaultValue );
    }

    // Neither copyable nor movable: the blocked index points back at this grid
    NavGrid( NavGrid const& ) = delete;
    NavGrid& operator=( NavGrid const& ) = delete;

    /** @brief The grid shape as (width, height) */
    inline math::Int642 Shape() const noexcept { return m_Cells.Shape(); }

    /** @brief True if inCell lies inside the grid */
    inline bool InBounds( Cell inCell ) const noexcept { return m_Cells.InBounds( inCell ); }

    /** @brief The traversal cost of inCell, which must be in bounds */
    inline Cost CostAt( Cell inCell ) const noexcept { return m_Cells.At( inCell ); }

    /** @brief Reset the entire navgrid with default value */
    inline void Reset() noexcept { Reset( m_Default ); }

    /** @brief Resets but with an input value not the default one */
    void Reset( Cost inValue ) noexcept;

    /** @brief Check if a cell is walkable */
    bool Walkable( Cell inCell ) const noexcept;

    /** @brief Marks a cell as blocked */
    void SetBlocked( Cell inCell ) noexcept;

    /**
     * @brief Marks an entire region of the grid as blocked
     *
     * The region must lie inside the grid.
     */
    void FillBlocked( RectRegion inRegion ) noexcept;

    /** 
     * @brief Set the cost of a single cell in the grid and update mincost.
     * 
     * If the input cost is equal to the cost of blocked cells then this operation 
     * bumps it into the cell rather then setting the input cost. It also updates 
     * the min cost of the entire grid.
     */
    void SetCost( Cell inCell, Cost inCost ) noexcept;

    /** @brief Returns the minimum cost in the entire grid */
    inline Cost MinCost() const noexcept { return m_MinCost; }

    /** @brief Returns a conversion from world to grid coordinate */
    Cell WorldToCell( math::Float2 inWorldPos ) const noexcept;

    /** @brief Returns a conversion from grid to world coordinate */
    math::Float2 CellToWorld( Cell inCell ) const noexcept;

    /** @brief Returns a const reference of grid spec */
    inline NavGridSpec const& Spec() const noexcept { return m_Spec; }

    /**
     * @brief Check if there is any blocked cell in the input region
     *
     * Changes made since the last RebuildIndex() are not seen.
     */
    bool AnyBlocked( RectRegion inRegion ) const noexcept;

    /** @brief True if cells changed since the index was last built */
    inline bool IsDirty() const noexcept { return m_DirtyFrom != Shape(); }

    /** @brief Brings the blocked sum table up to date with the cells */
    void RebuildIndex();

private:
    /** @brief True if the region lies within the grid */
    bool Contains( RectRegion inRegion ) const noexcept;

    /** @brief Records that the index is stale from inCell onwards */
    inline void MarkDirty( Cell inCell ) noexcept 
    { m_DirtyFrom = math::Min( m_DirtyFrom, inCell ); }

    /** @brief Restarts the minimum cost from a grid filled with inValue */
    inline void ResetMinCost( Cost inValue ) noexcept
    {
        ASGE_ASSERT( inValue >= k_Blocked, "NavGrid cost cannot be negative" );
        m_MinCost = inValue > k_Blocked ? inValue : std::numeric_limits<Cost>::max();
    }
};

}