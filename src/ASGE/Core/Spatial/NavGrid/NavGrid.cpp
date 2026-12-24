#include "NavGrid.hpp"

#include <ASGE/Core/Math/Conversions.hpp>

void asge::spatial::navgrid::NavGrid::Reset(Cost inValue) noexcept
{ 
    m_Cells.Fill( inValue ); 
    ResetMinCost( inValue ); 
    MarkDirty( { 0, 0 } ); 
}

bool asge::spatial::navgrid::NavGrid::Walkable(Cell inCell) const noexcept
{
    return InBounds( inCell ) && CostAt( inCell ) > k_Blocked;
}

void asge::spatial::navgrid::NavGrid::SetBlocked(Cell inCell) noexcept
{  
    m_Cells.At( inCell ) = k_Blocked;
    MarkDirty( inCell ); 
}

bool asge::spatial::navgrid::NavGrid::Contains(RectRegion inRegion) const noexcept
{
    return inRegion.x0 >= 0 && inRegion.y0 >= 0
        && inRegion.x1 <= Shape().x() && inRegion.y1 <= Shape().y();
}

void asge::spatial::navgrid::NavGrid::FillBlocked(RectRegion inRegion) noexcept
{
    ASGE_ASSERT( Contains( inRegion ), "NavGrid region out of range" );
    if ( !Contains( inRegion ) ) return;    // Still safe without asserts

    for ( size_type yy = inRegion.y0; yy < inRegion.y1; ++yy )
    {
        for ( size_type xx = inRegion.x0; xx < inRegion.x1; ++xx )
        {
            SetBlocked( { xx, yy } );
        }
    }
}

void asge::spatial::navgrid::NavGrid::SetCost(Cell inCell, Cost inCost) noexcept
{
    ASGE_ASSERT( inCost >= k_Blocked, "NavGrid cost cannot be negative" );
    if ( inCost < k_Blocked ) return; // Cost cannot be negative
    if ( inCost == k_Blocked ) { SetBlocked( inCell ); return; }
    if ( inCost < m_MinCost ) m_MinCost = inCost;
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

bool asge::spatial::navgrid::NavGrid::AnyBlocked(RectRegion inRegion) const noexcept
{
    if ( !Contains( inRegion ) ) return true;
    if ( inRegion.x0 >= inRegion.x1 || inRegion.y0 >= inRegion.y1 ) return false;

    return m_Blocked.Sum( inRegion ) > 0;
}

void asge::spatial::navgrid::NavGrid::RebuildIndex()
{
    if ( !IsDirty() ) return;

    m_Blocked.Rebuild( m_DirtyFrom );
    m_DirtyFrom = Shape();
}
