#pragma once

#include <compare>
#include "NavGrid.hpp"

namespace asge::spatial::navgrid
{

struct Footprint { AxisType m_Rx, m_Ry; LayerMask m_Mask; };

struct PathQuery
{
    Cell      m_Start, m_Goal;
    Footprint m_Agent;
    int       m_MaxExpansions;
};

/** @brief Search result of the A* algorithm */
enum class EAStarSearchResult 
{
    Found, NotFound, OverBudget, Cancelled, StartBlocked, GoalBlocked
};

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

struct SearchWorkspace
{
    std::vector<float>         m_G;
    std::vector<NodeId>        m_Parent;
    std::vector<std::uint32_t> m_Stamp;          // Generation stamp
    std::vector<HeapEntry>     m_Open;           // Heap buffer, lazy deletion
    std::uint32_t              m_Generation {0}; // Current generation version

    void Prepare( NavGrid const& inGrid ) noexcept;
};

EAStarSearchResult FindPath(
    NavGrid const& inGrid, PathQuery const& inQuery, 
    SearchWorkspace& inWorkspace, std::vector<Cell>& outPath 
);

}