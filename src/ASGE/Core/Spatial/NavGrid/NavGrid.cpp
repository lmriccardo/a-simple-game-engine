#include "NavGrid.hpp"

#include <ASGE/Core/Math/Conversions.hpp>

bool asge::spatial::navgrid::NavGrid::Walkable(Cell inCell) const noexcept
{
    return InBounds( inCell ) && CostAt( inCell ) > k_Blocked;
}

bool asge::spatial::navgrid::NavGrid::Contains(RectRegion inRegion) const noexcept
{
    return inRegion.x0 >= 0 && inRegion.y0 >= 0
        && inRegion.x1 <= Shape().x() && inRegion.y1 <= Shape().y();
}

void asge::spatial::navgrid::NavGrid::FillBlocked(RectRegion inRegion) noexcept
{
    if ( !Contains( inRegion ) ) return;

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
    if ( inCost == k_Blocked ) { SetBlocked( inCell ); return; }
    if ( inCost < m_MinCost ) m_MinCost = inCost;
    m_Cells.At( inCell ) = inCost;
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

void asge::spatial::navgrid::NavGrid::RebuildIndex(Cell inFrom)
{
    m_Blocked.Rebuild( inFrom );
}
