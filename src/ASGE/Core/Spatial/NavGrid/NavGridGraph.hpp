#pragma once

#include <limits>
#include <numbers>

#include "NavGrid.hpp"
#include "Heuristics.hpp"

namespace asge::spatial::navgrid
{

/** @brief A NavGrid seen as a search graph */
class NavGridGraph
{
    NavGrid const& m_Grid; // The navgrid as search space
public:
    using NodeRef = NodeId;

    NavGridGraph( NavGrid const& inGrid ) : m_Grid(inGrid) {}

    /** @brief The node of inCell, or an invalid node if it is outside the grid */
    NodeId RefOf( Cell inCell ) const noexcept;

    /** @brief Returns the total number of nodes in the graph */
    std::size_t NodeCount() const noexcept;

    /** @brief Returns the total number of neighbors */
    std::size_t GetNeighbourCount( NodeId inNode ) const noexcept;

    /** @brief Check if the input node is a valid node in the graph */
    bool IsValidRef( NodeId inNode ) const noexcept;

    /** @brief Returns the i-th neighbor of the input node */
    NodeId GetNeighbour( NodeId inNode, std::size_t inIdx ) const noexcept;
};

/** @brief The size of an agent and the obstacle layers that block it */
struct AgentFootprint
{
    AxisType  m_Rx, m_Ry; // Cells on each side of the centre
    LayerMask m_Mask;     // Layers that block the agent
};

/** @brief What one agent may cross on a NavGrid, and at what cost */
template<Heuristic<AxisType> H = Octile<AxisType>>
class NavGridQueryFilter
{
    NavGrid const& m_Grid;  // The navgrid as search space
    AgentFootprint m_Agent; // The agent footprint
    H              m_Heuristic{}; // Distance estimate between cells

public:
    NavGridQueryFilter( NavGrid const& inGrid, AgentFootprint inAgent ) 
        : m_Grid(inGrid), m_Agent( std::move(inAgent) ) 
    {}

    /** @brief Checks if the input node is traversable in the graph */
    bool IsTraversable( NodeId inNode ) const noexcept
    {
        return Fits( m_Grid.CellOf( inNode ) );
    }

    /** @brief Returns the multiplier factor to be applied to plain cost */
    float GetHeuristicScale() const noexcept { return m_Grid.MinCost(); }

    /** @brief Compute the heuristic from a start to an end node */
    float GetHeuristic( NodeId inFrom, NodeId inTo ) const noexcept
    { return m_Heuristic( m_Grid.CellOf( inFrom ), m_Grid.CellOf( inTo ) ); }

    /** @brief The cost of one step, infinite if it would cut a blocked corner */
    float GetTraversalCost( NodeId inFrom, NodeId inTo ) const noexcept
    {
        Cell const a = m_Grid.CellOf( inFrom ), b = m_Grid.CellOf( inTo );
        bool const diagonal = a.x() != b.x() && a.y() != b.y();
        if ( diagonal && ( !Fits( { b.x(), a.y() } ) || !Fits( { a.x(), b.y() } ) ) )
            return std::numeric_limits<float>::infinity();

        return ( diagonal ? std::numbers::sqrt2_v<float> : 1.0f ) * m_Grid.CostAt( b );
    }

private:
    /** @brief True if the agent can stand on inCell */
    bool Fits( Cell inCell ) const noexcept
    {
        if ( !m_Grid.Walkable( inCell, m_Agent.m_Mask ) ) return false;

        Cell const lo  = inCell - Cell{ m_Agent.m_Rx, m_Agent.m_Ry };
        Cell const end = inCell + Cell{ m_Agent.m_Rx + 1, m_Agent.m_Ry + 1 };  // one past

        return !m_Grid.AnyBlocked( { lo.x(), lo.y(), end.x(), end.y() }, m_Agent.m_Mask );
    }
};

}