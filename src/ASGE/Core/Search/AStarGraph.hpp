#pragma once

#include <cmath>

#include "SearchData.hpp"

namespace asge::search
{

/** @brief Search result of the A* algorithm */
enum class EAStarSearchResult 
{
    Found, NotFound, OverBudget, Cancelled, StartBlocked, GoalBlocked
};

/** @brief A* over a graph, reusing its buffers from one search to the next */
template<SearchGraph Graph>
class AStarGraph
{
    using NodeRef   = typename Graph::NodeRef;
    using NodeEntry = SearchNode<NodeRef>;

    Graph const&           m_Graph;     // The graph on which to perform the search
    SearchWorkspace<Graph> m_Workspace; // The current graph search workspace

    /** @brief Writes the path ending at inStart, from the first node on */
    void CollectPath( NodeRef inStart, std::vector<NodeRef>& outPath ) const
    {
        outPath.clear();

        for ( NodeRef id = inStart; ; id = m_Workspace.ParentOf( id ) )
        {
            outPath.push_back( id );
            if ( id == m_Workspace.ParentOf( id ) ) break;
        }

        std::ranges::reverse( outPath );
    }

public:
    /** @brief inGraph must outlive this object */
    AStarGraph( Graph const& inGraph ) : m_Graph( inGraph ) {};

    /**
     * @brief Finds the cheapest path the filter allows
     *
     * A budget of 0 means no limit. A traversal cost of infinity forbids a step.
     * outPath is meaningful only when the result is Found. outExpanded, if
     * given, receives every expanded node in order.
     */
    template<SearchQueryFilter<NodeRef> Filter>
    EAStarSearchResult FindPath( NodeRef inStart, NodeRef inGoal, int inMaxExpansion, 
        Filter const& inFilter, std::vector<NodeRef>& outPath,
        std::vector<NodeRef>* outExpanded = nullptr 
    ) {
        if ( outExpanded ) outExpanded->clear();

        m_Workspace.Prepare( m_Graph );

        // 1. Check if either start or goal cell are blocked
        if ( !m_Graph.IsValidRef( inStart ) || !inFilter.IsTraversable( inStart ) )
            return EAStarSearchResult::StartBlocked;
        if ( !m_Graph.IsValidRef( inGoal ) || !inFilter.IsTraversable( inGoal ) )
            return EAStarSearchResult::GoalBlocked;

        m_Workspace.Visit( inStart, inStart, .0f );

        auto const scaledH = [&inFilter]( NodeRef n1, NodeRef n2 )
        {
            return inFilter.GetHeuristicScale() * inFilter.GetHeuristic(n1, n2);
        };
        
        // Push the first visited node ( which is also the starting node into
        // the heap with computed priority cost with 0 traversal cost ).
        float const f0 = scaledH( inStart, inGoal );
        m_Workspace.PushOpen( NodeEntry{ f0, 0.0f, inStart } );

        int expansion{ 0 }; // Initialize the expansion to 0
        while ( !m_Workspace.OpenEmpty() )
        {
            NodeEntry nEntry = m_Workspace.PopOpen();

            // Check for stale entries
            if ( nEntry.m_G > m_Workspace.CostOf( nEntry.m_Node ) ) continue;
            if ( nEntry.m_Node == inGoal )
            {
                CollectPath( nEntry.m_Node, outPath );
                return EAStarSearchResult::Found;
            }

            // If we have reached the maximum expansion than we return
            // but keeping all buffers loaded for the next search.
            if ( ++expansion == inMaxExpansion ) return EAStarSearchResult::OverBudget;
            if ( outExpanded ) outExpanded->push_back( nEntry.m_Node );

            // Collect all neighbors of the current popped out node and for each of them
            // we need to check if we can traverse them, comput the traversal cost so far,
            // check if the node has not been already visited with a smaller cost, and if 
            // not, then compute the priority and push that node into the min heap.
            for ( std::size_t ii = 0; ii < m_Graph.GetNeighbourCount( nEntry.m_Node ); ++ii )
            {
                auto const node = m_Graph.GetNeighbour( nEntry.m_Node, ii );
                if ( !m_Graph.IsValidRef( node ) || !inFilter.IsTraversable( node ) ) continue;

                const float g = nEntry.m_G + inFilter.GetTraversalCost( nEntry.m_Node, node );
                if ( !std::isfinite( g ) ) continue;
                if ( m_Workspace.Visited( node ) && g >= m_Workspace.CostOf( node ) ) continue;
                
                m_Workspace.Visit( node, nEntry.m_Node, g );
                float const f = g + scaledH( node, inGoal );
                m_Workspace.PushOpen( NodeEntry{ f, g, node } );
            }
        }

        return EAStarSearchResult::NotFound;
    }
};

}