#include "AStarSearch.hpp"

#include <ranges>

#include "Heuristics.hpp"

namespace
{

namespace nav = asge::spatial::navgrid;

bool Walkable( nav::Footprint const& inAgent, nav::NavGrid const& inGrid, nav::Cell inCell ) noexcept
{
    if ( !inGrid.Walkable( inCell, inAgent.m_Mask ) ) return false;

    const nav::Cell lo = inCell - nav::Cell{ inAgent.m_Rx, inAgent.m_Ry };
    const nav::Cell hi = inCell + nav::Cell{ inAgent.m_Rx, inAgent.m_Ry };

    if ( !inGrid.InBounds( lo ) || !inGrid.InBounds( hi ) ) return false;
    return !inGrid.AnyBlocked( { lo.x(), lo.y(), hi.x(), hi.y() }, inAgent.m_Mask );
}

void PushHeap( std::vector<nav::HeapEntry>& inHeap, nav::HeapEntry inEntry )
{
    inHeap.push_back( std::move(inEntry) );
    std::ranges::push_heap( inHeap );
}

nav::HeapEntry PopHeap( std::vector<nav::HeapEntry>& inHeap )
{
    std::ranges::pop_heap( inHeap );
    nav::HeapEntry entry = inHeap.back();
    inHeap.pop_back();
    return entry;
}

template<asge::traits::Numeric T, nav::Heuristic<T> H>
float Priority( H h, nav::Point<T> const& a, nav::Point<T> const& b, float g, float minCost )
{
    return minCost * h( a, b ) + g;
}

nav::EAStarSearchResult CollectPath( 
    std::vector<nav::NodeId> const& inParents, nav::NodeId inStart,
    nav::NavGrid const& inGrid, std::vector<nav::Cell>& outPath
) {
    outPath.clear();

    for ( nav::NodeId id = inStart; ; id = inParents[id] )
    {
        outPath.push_back( inGrid.CellOf( id ) );
        if ( id == inParents[id] ) break;
    }

    std::ranges::reverse( outPath );
    return nav::EAStarSearchResult::Found;
}

struct Offset { nav::Cell::value_type m_Dx, m_Dy; float m_Length; };

constexpr float  k_Sqrt2 = std::numbers::sqrt2_v<float>;
constexpr Offset k_Offsets[] = {
    { 1, 0, 1.0f}, {-1, 0, 1.0f}, {0, 1, 1.0f}, {0, -1, 1.0f},
    { 1, 1, k_Sqrt2}, {1, -1, k_Sqrt2}, {-1, 1, k_Sqrt2}, {-1, -1, k_Sqrt2}
};

void UpdateBuffer( 
    nav::SearchWorkspace& inWorkspace, nav::NodeId inNodeId, 
    nav::NodeId inParentId, float inCost )
{
    inWorkspace.m_G[inNodeId] = inCost;
    inWorkspace.m_Parent[inNodeId] = inParentId;
    inWorkspace.m_Stamp[inNodeId] = inWorkspace.m_Generation;
}

}

void asge::spatial::navgrid::SearchWorkspace::Prepare(NavGrid const &inGrid) noexcept
{
    const auto shape = inGrid.Shape();
    const std::size_t n = static_cast<std::size_t>( shape.x() * shape.y() );

    // Nothing has changed from the previous call
    if ( m_G.size() == n ) return;

    m_G     .assign( n, .0f );
    m_Parent.assign( n,   0 );
    m_Stamp .assign( n,   0 );

    m_Generation = 0;
    m_Open.clear();
}

asge::spatial::navgrid::EAStarSearchResult asge::spatial::navgrid::FindPath(
    NavGrid const &inGrid, PathQuery const &inQuery, SearchWorkspace &inWorkspace, 
    std::vector<Cell> &outPath)
{
    // Prepare the workspace for the current search. If nothing has
    // change from the previous search, this is a nop;
    inWorkspace.Prepare( inGrid );
    inWorkspace.m_Open.clear();

    // 1. Check if either start or goal cell are blocked
    if ( !Walkable( inQuery.m_Agent, inGrid, inQuery.m_Start ) ) 
        return EAStarSearchResult::StartBlocked;
    if ( !Walkable( inQuery.m_Agent, inGrid, inQuery.m_Goal ) ) 
        return EAStarSearchResult::GoalBlocked;

    ++inWorkspace.m_Generation; // Increase the generation counter
    auto currNode = inQuery.m_Start;
    auto nodeId = inGrid.NodeIdOf( currNode );
    auto goalId = inGrid.NodeIdOf( inQuery.m_Goal );

    UpdateBuffer( inWorkspace, nodeId, nodeId, .0f );

    Octile<Cell::value_type> h{};
    float const f0 = Priority( h, currNode, inQuery.m_Goal, 0.0f, inGrid.MinCost() );
    PushHeap( inWorkspace.m_Open, HeapEntry{ f0, 0.0f, nodeId } );

    int expansion{0};
    std::size_t maxNeighborCount = DirectionCount( inGrid.Spec().m_Connectivity );

    auto walkablefn = [&inGrid, &inQuery]( Cell inCell )
    {
        return Walkable( inQuery.m_Agent, inGrid, inCell );
    };

    while ( !inWorkspace.m_Open.empty() )
    {
        HeapEntry e = PopHeap( inWorkspace.m_Open );

        // Check for stale entries
        if ( e.m_G > inWorkspace.m_G[ e.m_Node ] ) continue;
        if ( e.m_Node == goalId )
        {
            return CollectPath( inWorkspace.m_Parent, e.m_Node, inGrid, outPath );
        }

        // If we have reached the maximum expansion than we return
        // but keeping all buffers loaded for the next search.
        if ( ++expansion == inQuery.m_MaxExpansions ) return EAStarSearchResult::OverBudget;

        Cell currCell = inGrid.CellOf( e.m_Node );
        for ( std::size_t ii = 0; ii < maxNeighborCount; ++ii )
        {
            Offset const& offset = k_Offsets[ii];
            Cell const next = currCell + Cell{ offset.m_Dx, offset.m_Dy };
            if ( !walkablefn(next ) ) continue;

            const bool diagonal = offset.m_Dx != 0 && offset.m_Dy != 0;
            if ( diagonal )
            {
                Cell const xstep = currCell + Cell{ offset.m_Dx, 0 };
                Cell const ystep = currCell + Cell{ 0, offset.m_Dy };
                if ( !walkablefn( xstep ) || !walkablefn(ystep) ) continue;
            }

            const float g = e.m_G + ( diagonal ? k_Sqrt2 : 1.0f ) * inGrid.CostAt( next );
            nodeId = inGrid.NodeIdOf( next );

            if ( inWorkspace.m_Stamp[nodeId] == inWorkspace.m_Generation 
                && g >= inWorkspace.m_G[nodeId] ) continue;

            UpdateBuffer( inWorkspace, nodeId, e.m_Node, g );

            float const f = Priority( h, next, inQuery.m_Goal, g, inGrid.MinCost() );
            PushHeap( inWorkspace.m_Open, HeapEntry{ f, g, nodeId } );
        }
    }

    return EAStarSearchResult::NotFound;
}
