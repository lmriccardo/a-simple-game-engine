#pragma once

#include <compare>
#include "NavGrid.hpp"

namespace asge::spatial::navgrid
{

/** @brief The size of an agent and the obstacle layers that block it */
struct Footprint
{
    AxisType  m_Rx, m_Ry; // Cells on each side of the centre
    LayerMask m_Mask;     // Layers that block the agent
};

/** @brief One path request */
struct PathQuery
{
    Cell      m_Start, m_Goal;  // Path end points
    Footprint m_Agent;          // Who is moving
    int       m_MaxExpansions;  // Search budget, 0 for no limit
};

/** @brief Search result of the A* algorithm */
enum class EAStarSearchResult 
{
    Found, NotFound, OverBudget, Cancelled, StartBlocked, GoalBlocked
};

/** @brief An entry of the open set */
struct HeapEntry
{
    float   m_F;      // Priority: g + h, the lowest is popped first
    float   m_G;      // Cost so far, used to break ties between equal f
    NodeId  m_Node;   // NodeId of the cell

    std::partial_ordering operator<=>( HeapEntry const& o ) const noexcept
    {
        if ( auto c = o.m_F <=> m_F; c != 0 ) return c;
        return m_G <=> o.m_G;
    }

    bool operator==( HeapEntry const& o ) const noexcept
    {
        return m_F == o.m_F && m_G == o.m_G;
    }
};

/** @brief Buffers reused across searches, one per thread */
struct SearchWorkspace
{
    std::vector<float>         m_G;
    std::vector<NodeId>        m_Parent;
    std::vector<std::uint32_t> m_Stamp;          // Generation stamp
    std::vector<HeapEntry>     m_Open;           // Heap buffer, lazy deletion
    std::uint32_t              m_Generation {0}; // Current generation version

    /** @brief Sizes the buffers for inGrid */
    void Prepare( NavGrid const& inGrid ) noexcept;
};

/**
 * @brief Finds the cheapest path for an agent with A*.
 *
 * The grid index must be up to date (RebuildIndex()). outPath runs from start
 * to goal and is meaningful only when the result is Found.
 */
EAStarSearchResult FindPath(
    NavGrid const& inGrid, PathQuery const& inQuery, 
    SearchWorkspace& inWorkspace, std::vector<Cell>& outPath 
);

}