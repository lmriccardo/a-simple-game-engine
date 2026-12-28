#include "NavGridGraph.hpp"

namespace
{

namespace nav = asge::spatial::navgrid;
struct Offset { nav::Cell::value_type m_Dx, m_Dy; float m_Length; };

constexpr float  k_Sqrt2 = std::numbers::sqrt2_v<float>;
constexpr Offset k_Offsets[] = {
    { 1, 0, 1.0f}, {-1, 0, 1.0f}, {0, 1, 1.0f}, {0, -1, 1.0f},
    { 1, 1, k_Sqrt2}, {1, -1, k_Sqrt2}, {-1, 1, k_Sqrt2}, {-1, -1, k_Sqrt2}
};

}

asge::spatial::navgrid::NodeId
asge::spatial::navgrid::NavGridGraph::RefOf(Cell inCell) const noexcept
{
    // A flat index would wrap an outside cell onto another row
    return m_Grid.InBounds( inCell ) ? m_Grid.NodeIdOf( inCell ) : NodeCount() + 1;
}

std::size_t asge::spatial::navgrid::NavGridGraph::NodeCount() const noexcept
{
    const auto shape = m_Grid.Shape();
    return static_cast<std::size_t>( shape.x() * shape.y() );
}

std::size_t asge::spatial::navgrid::NavGridGraph::GetNeighbourCount(
    [[maybe_unused]] NodeId inNode) const noexcept
{
    switch ( m_Grid.Spec().m_Connectivity )
    {
    case GridDirectionType::Way4: return 4;
    case GridDirectionType::Way8: return 8;
    default: return 8;
    }
}

bool asge::spatial::navgrid::NavGridGraph::IsValidRef(NodeId inNode) const noexcept
{
    return m_Grid.InBounds( m_Grid.CellOf( inNode ) );
}

asge::spatial::navgrid::NodeId 
asge::spatial::navgrid::NavGridGraph::GetNeighbour(NodeId inNode, std::size_t inIdx) const noexcept
{
    if ( !IsValidRef( inNode ) || inIdx >= GetNeighbourCount(inNode) )
        return static_cast<NodeId>(NodeCount() + 1); // Return an invalid node
    
    Cell const cell  = m_Grid.CellOf( inNode );
    Offset const off = k_Offsets[inIdx];

    return RefOf( cell + Cell{ off.m_Dx, off.m_Dy } );
}
