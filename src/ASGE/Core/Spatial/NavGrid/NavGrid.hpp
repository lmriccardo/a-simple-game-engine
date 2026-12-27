#pragma once

#include <limits>
#include <vector>

#include <ASGE/Core/Math/Geometry/Rect.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Broadcast.hpp>

#include "NavGridSpec.hpp"
#include "../Grid2D.hpp"
#include "../PrefixSum2D.hpp"

namespace asge::spatial::navgrid
{

using AxisType  = std::int64_t;
using Cell      = math::Int642;
using Cost      = float;
using LayerMask = std::uint32_t;
using NodeId    = std::size_t;

static constexpr LayerMask k_AllLayers = ~LayerMask{0};

/** @brief A world-space rectangle that blocks some layers */
struct Obstacle
{
    math::Rect m_Rect;                 // World-space area it covers
    LayerMask  m_Layer{ k_AllLayers }; // Layers it blocks

    inline bool operator==( Obstacle const& o ) const noexcept
    { return m_Rect == o.m_Rect && m_Layer == o.m_Layer; }

    inline bool operator!=( Obstacle const& o ) const noexcept
    { return !operator==( o ); }
};

/**
 * @brief Uniform 2D grid over a rectangular region of the world, in which
 *        each cell stores a traversal cost and the obstacle layers on it.
 */
class NavGrid
{
    using size_type = Cell::value_type;

    /**
     * @brief Source container for the Prefix Sum 2D Grid
     * 
     * It holds a const pointer to the NavGrid and provides data
     * as 1/0 depending if (x,y) has an obstacle on the source's layer, or,
     * for a negative layer, is blocked terrain.
     */
    struct GridSatSource
    {
        NavGrid const* m_Grid;
        int            m_Layer;

        math::Int642 Shape() const { return m_Grid->Shape(); }
        int operator()( std::int64_t x, std::int64_t y ) const
        {
            const Cell c{ x, y };
            if ( m_Layer < 0 ) return m_Grid->CostAt( c ) <= NavGrid::k_Blocked ? 1 : 0;
            return static_cast<int>( ( m_Grid->Occupancy(c) >> m_Layer ) & 1u );
        }
    };

    using BlockedSum = PrefixSum2D<int, GridSatSource>;
    using LayerBlockSums = std::vector<BlockedSum>;

    Grid2D<Cost>        m_Cells;             // Traversal cost of each cell
    Grid2D<LayerMask>   m_Occupancy;         // Obstacle layers on each cell
    NavGridSpec         m_Spec;              // The spec this grid is constructed on
    LayerBlockSums      m_Blocked;           // One table per layer, then the terrain's
    Cell                m_DirtyFrom{ 0, 0 }; // First cell the index is stale from

    Cost m_MinCost{ std::numeric_limits<Cost>::max() }; // The minimum cost so far

    static constexpr Cost k_Blocked = .0f;

public:
    /**
     * @brief Builds a grid with every cell at inDefaultValue and no obstacles
     *
     * The layer count of inSpec is limited to 1..32.
     */
    explicit NavGrid( NavGridSpec inSpec, Cost const inDefaultValue = k_Blocked );

    // Neither copyable nor movable: the blocked index points back at this grid
    NavGrid( NavGrid const& ) = delete;
    NavGrid& operator=( NavGrid const& ) = delete;

    /** @brief The grid shape as (width, height) */
    inline math::Int642 Shape() const noexcept { return m_Cells.Shape(); }

    /** @brief True if inCell lies inside the grid */
    inline bool InBounds( Cell inCell ) const noexcept { return m_Cells.InBounds( inCell ); }

    /** @brief The traversal cost of inCell, which must be in bounds */
    inline Cost CostAt( Cell inCell ) const noexcept { return m_Cells.At( inCell ); }

    /** @brief Returns the node id of the input cell as the flat index in the grid. */
    inline NodeId NodeIdOf( Cell inCell ) const noexcept { return m_Cells.Index( inCell ); }

    /** @brief Converts a node Id back to grid coordinate */
    inline Cell CellOf( NodeId inNodeId ) const noexcept { return m_Cells.ToCell( inNodeId ); }

    /** @brief Sets every cell to inValue and removes all obstacles */
    void Reset( Cost inValue ) noexcept;

    /** @brief The obstacle layers on a cell; all of them outside the grid */
    LayerMask Occupancy( Cell inValue ) const noexcept;

    /** @brief True if the cell is in bounds, has a cost and no obstacle on inMask */
    bool Walkable( Cell inCell, LayerMask inMask = k_AllLayers ) const noexcept;

    /**
     * @brief Adds an obstacle on the given layers to every cell of a region
     *
     * The region must lie inside the grid. Terrain costs are not changed.
     */
    void FillBlocked( RectRegion inRegion, LayerMask inLayers = k_AllLayers ) noexcept;

    /**
     * @brief Removes the obstacles of every layer from a region
     *
     * The region must lie inside the grid. Terrain costs are not changed.
     */
    void ClearBlocked( RectRegion inRegion ) noexcept;

    /** 
     * @brief Sets the terrain cost of a cell, which must be in bounds
     * 
     * A cost of 0 makes the cell blocked terrain, which no layer can cross.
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
     * @brief True if the region has blocked terrain or an obstacle on inMask
     *
     * A region leaving the grid counts as blocked.
     * Changes made since the last RebuildIndex() are not seen.
     */
    bool AnyBlocked( RectRegion inRegion, LayerMask inMask = k_AllLayers ) const noexcept;

    /** @brief True if cells changed since the index was last built */
    inline bool IsDirty() const noexcept { return m_DirtyFrom != Shape(); }

    /** @brief Brings the blocked sum tables up to date with the cells */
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