#pragma once

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstdint>
#include <vector>

#include <ASGE/Core/Containers/FlatUnorderedMap.hpp>

namespace asge::search
{

/** @brief Concept that define what can be identified as a SearchGraph */
template<typename Graph>
concept SearchGraph = 
requires( Graph const& g, typename Graph::NodeRef n, std::size_t idx )
{
    typename Graph::NodeRef; // The NodeRef type must be defined
    { g.NodeCount()          } -> std::convertible_to<std::size_t>;
    { g.GetNeighbourCount(n) } -> std::convertible_to<std::size_t>;
    { g.IsValidRef(n)        } -> std::convertible_to<bool>;
    { g.GetNeighbour(n, idx) } -> std::convertible_to<typename Graph::NodeRef>;
};

/** @brief Concept that define what can be identified as a valid QueryFilter */
template<typename QueryFilter, typename NodeRef>
concept SearchQueryFilter = 
requires( QueryFilter const& f, NodeRef n1, NodeRef n2 )
{
    { f.IsTraversable(n1)       } -> std::convertible_to<bool>;
    { f.GetHeuristicScale()     } -> std::convertible_to<float>;
    { f.GetHeuristic(n1,n2)     } -> std::convertible_to<float>;
    { f.GetTraversalCost(n1,n2) } -> std::convertible_to<float>;
};

/** @brief An entry of the open set */
template<typename NodeRef>
struct SearchNode
{
    float   m_F;    // Priority
    float   m_G;    // Cost so far
    NodeRef m_Node; // Reference Node

    std::partial_ordering operator<=>( SearchNode const& o ) const noexcept
    {
        if ( auto c = o.m_F <=> m_F; c != 0 ) return c;
        return m_G <=> o.m_G;
    }

    bool operator==( SearchNode const& o ) const noexcept
    {
        return m_F == o.m_F && m_G == o.m_G;
    }
};

/** @brief Buffers reused across searches, one per thread */
template<SearchGraph Graph>
struct SearchWorkspace
{
    using NodeRef = typename Graph::NodeRef;

private:
    containers::FlatUnorderedMap<NodeRef, std::size_t> m_Positions; // Maps node ref into indices
    std::size_t m_NodeCount{ 0 }; // Node count the buffers belong to

public:
    std::vector<float>               m_G;              // Cost so far
    std::vector<NodeRef>             m_Parent;         // Node reached from
    std::vector<std::uint32_t>       m_Stamp;          // Generation stamp
    std::vector<SearchNode<NodeRef>> m_Open;           // Heap buffer, lazy deletion
    
    std::uint32_t m_Generation {0}; // Current generation version

    /** @brief Starts a new search on the input graph */
    void Prepare( Graph const& inGraph ) noexcept
    {
        const std::size_t nodeCount = inGraph.NodeCount();

        // A different graph, or the generation wrapped: forget every node
        if ( m_NodeCount != nodeCount || ++m_Generation == 0 )
        {
            m_Positions.Clear();
            m_G.clear();
            m_Parent.clear();
            m_Stamp.clear();
            m_NodeCount  = nodeCount;
            m_Generation = 1;
        }

        m_Open.clear();
    }

    /** @brief True if the current search has reached inNode */
    bool Visited( NodeRef const& inNode ) const noexcept
    {
        std::size_t const* pos = m_Positions.Find( inNode );
        return pos != nullptr && m_Stamp[*pos] == m_Generation;
    }

    /** @brief Cost so far of a visited node */
    float CostOf( NodeRef const& inNode ) const noexcept { return m_G[*m_Positions.Find( inNode )]; }

    /** @brief The node a visited node was reached from */
    NodeRef ParentOf( NodeRef const& inNode ) const noexcept
    { return m_Parent[*m_Positions.Find( inNode )]; }

    /** @brief Sets the cost and parent of inNode and marks it visited */
    void Visit( NodeRef const& inNode, NodeRef const& inParent, float inCost )
    {
        auto const [pos, isNew] = m_Positions.TryEmplace( inNode, m_G.size() );
        if ( isNew )
        {
            m_G.push_back( inCost );
            m_Parent.push_back( inParent );
            m_Stamp.push_back( m_Generation );
            return;
        }

        m_G[*pos]      = inCost;
        m_Parent[*pos] = inParent;
        m_Stamp[*pos]  = m_Generation;
    }

    /** @brief True if the open set has no entries */
    bool OpenEmpty() const noexcept { return m_Open.empty(); }

    /** @brief Adds an entry to the open set */
    void PushOpen( SearchNode<NodeRef> inEntry )
    {
        m_Open.push_back( std::move( inEntry ) );
        std::ranges::push_heap( m_Open );
    }

    /** @brief Removes and returns the best entry; the open set must not be empty */
    SearchNode<NodeRef> PopOpen() noexcept
    {
        std::ranges::pop_heap( m_Open );
        SearchNode<NodeRef> entry = std::move( m_Open.back() );
        m_Open.pop_back();
        return entry;
    }
};

}