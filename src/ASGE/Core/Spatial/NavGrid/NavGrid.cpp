#include "NavGrid.hpp"

#include <algorithm>
#include <bit>
#include <ASGE/Core/Math/Conversions.hpp>

namespace
{

using namespace asge::spatial::navgrid;

constexpr LayerMask ValidMask( int inLayerCount ) noexcept
{
    if ( inLayerCount >= 32 ) return k_AllLayers;
    return ( LayerMask{1} << inLayerCount ) - 1;
}

}

asge::spatial::navgrid::NavGrid::NavGrid(NavGridSpec inSpec, Cost const inDefaultValue)
    : m_Cells( inSpec.m_Shape, inDefaultValue ), m_Occupancy(inSpec.m_Shape, 0u)
    , m_Spec( std::move(inSpec) )
{
    ResetMinCost( inDefaultValue );

    m_Spec.m_LayerCount = std::clamp<std::size_t>( m_Spec.m_LayerCount, 1u, 32u );

    m_Blocked.reserve( m_Spec.m_LayerCount + 1 );
    for ( std::size_t ii = 0; ii < m_Spec.m_LayerCount; ++ii )
        m_Blocked.emplace_back( GridSatSource{ this, static_cast<int>(ii) } );
    m_Blocked.emplace_back( GridSatSource{ this, -1 } );
}

bool asge::spatial::navgrid::NavGrid::Contains(RectRegion inRegion) const noexcept
{
    return inRegion.x0 >= 0 && inRegion.y0 >= 0
        && inRegion.x1 <= Shape().x() && inRegion.y1 <= Shape().y();
}

void asge::spatial::navgrid::NavGrid::Reset(Cost inValue) noexcept
{ 
    m_Cells.Fill( inValue );
    m_Occupancy.Fill( 0u );
    ResetMinCost( inValue ); 
    MarkDirty( { 0, 0 } );
}

asge::spatial::navgrid::LayerMask 
asge::spatial::navgrid::NavGrid::Occupancy(Cell inValue) const noexcept
{
    if ( !InBounds( inValue ) ) return ~LayerMask{0};
    return m_Occupancy.At( inValue );
}

bool asge::spatial::navgrid::NavGrid::Walkable(Cell inCell, LayerMask inMask) const noexcept
{
    const LayerMask mask = inMask & ValidMask( m_Spec.m_LayerCount );
    return InBounds( inCell ) && CostAt( inCell ) > k_Blocked && ( Occupancy(inCell) & mask ) == 0;
}

void asge::spatial::navgrid::NavGrid::FillBlocked(RectRegion inRegion, LayerMask inLayers) noexcept
{
    ASGE_ASSERT( Contains( inRegion ), "NavGrid region out of range" );
    if ( !Contains( inRegion ) ) return;    // Still safe without asserts

    for ( size_type yy = inRegion.y0; yy < inRegion.y1; ++yy )
    {
        for ( size_type xx = inRegion.x0; xx < inRegion.x1; ++xx )
        {
            m_Occupancy.At( xx, yy ) |= inLayers;
        }
    }

    MarkDirty( { inRegion.x0, inRegion.y0 } );
}

void asge::spatial::navgrid::NavGrid::ClearBlocked(RectRegion inRegion) noexcept
{
    ASGE_ASSERT( Contains( inRegion ), "NavGrid region out of range" );
    if ( !Contains( inRegion ) ) return;    // Still safe without asserts

    for ( size_type yy = inRegion.y0; yy < inRegion.y1; ++yy )
    {
        for ( size_type xx = inRegion.x0; xx < inRegion.x1; ++xx )
        {
            m_Occupancy.At( xx, yy ) = 0u;
        }
    }

    MarkDirty( { inRegion.x0, inRegion.y0 } );
}

void asge::spatial::navgrid::NavGrid::SetCost(Cell inCell, Cost inCost) noexcept
{
    ASGE_ASSERT( inCost >= k_Blocked, "NavGrid cost cannot be negative" );
    if ( inCost < k_Blocked ) return; // Cost cannot be negative
    if ( inCost > k_Blocked && inCost < m_MinCost ) m_MinCost = inCost;
    m_Cells.At( inCell ) = inCost;
    MarkDirty( inCell );
}

asge::spatial::navgrid::Cell 
asge::spatial::navgrid::NavGrid::WorldToCell(math::Float2 inWorldPos) const noexcept
{
    return math::WorldToCell( m_Spec.m_Origin, m_Spec.m_Resolution, inWorldPos );
}

asge::math::Float2 asge::spatial::navgrid::NavGrid::CellToWorld(Cell inCell) const noexcept
{
    return math::CellToWorld( m_Spec.m_Origin, m_Spec.m_Resolution, inCell );
}

bool asge::spatial::navgrid::NavGrid::AnyBlocked(RectRegion inRegion, LayerMask inMask) const noexcept
{
    if ( !Contains( inRegion ) ) return true;
    if ( inRegion.x0 >= inRegion.x1 || inRegion.y0 >= inRegion.y1 ) return false;

    if ( m_Blocked.back().Sum( inRegion ) > 0 ) return true;    // Terrain blocks everyone

    for ( LayerMask m = inMask & ValidMask( m_Spec.m_LayerCount ); m; m &= m - 1 )
    {
        const int l = std::countr_zero( m );
        if ( m_Blocked[l].Sum( inRegion ) > 0 ) return true;
    }

    return false;
}

void asge::spatial::navgrid::NavGrid::RebuildIndex()
{
    if ( !IsDirty() ) return;

    for ( BlockedSum& sum : m_Blocked ) sum.Rebuild( m_DirtyFrom );

    m_DirtyFrom = Shape();
}
