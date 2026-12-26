#include "NavBake.hpp"

namespace
{

using namespace asge::spatial;
using namespace asge::math;

// Every cell inRect touches, clipped to the grid
RectRegion ToCells( navgrid::NavGrid const& inGrid, Rect const& inRect ) noexcept
{
    auto const& spec = inGrid.Spec();
    Float2 const corner{ inRect.m_X + inRect.m_Width, inRect.m_Y + inRect.m_Height };

    Int642 const first = inGrid.WorldToCell( { inRect.m_X, inRect.m_Y } );
    Int642 const end = Ceil( ( corner - spec.m_Origin ) / spec.m_Resolution );

    Int642 const min = Clamp( first, 0, inGrid.Shape() );
    Int642 const max = Clamp( end, 0, inGrid.Shape() );
    return { min.x(), min.y(), max.x(), max.y() };
}

}

void asge::spatial::navgrid::BakeAll(
    NavGrid &ioGrid, Obstacles inObstacles, float inBaseCost)
{
    ioGrid.Reset( inBaseCost );

    for ( auto const& r : inObstacles )
        ioGrid.FillBlocked( ToCells( ioGrid, r.m_Rect ), r.m_Layer );

    ioGrid.RebuildIndex();
}

void asge::spatial::navgrid::Rebake(
    NavGrid &ioGrid, CellRect inDirty, Obstacles inObstacles, bool inRebuild)
{
    Int642 const first = Clamp( Int642{ inDirty.x0, inDirty.y0 }, 0, ioGrid.Shape() );
    Int642 const end = Clamp( Int642{ inDirty.x1, inDirty.y1 }, 0, ioGrid.Shape() );

    ioGrid.ClearBlocked( { first.x(), first.y(), end.x(), end.y() } );

    // Block again only the part of each obstacle that falls inside the region
    for ( auto const& r : inObstacles )
    {
        RectRegion const cells = ToCells( ioGrid, r.m_Rect );

        // Check if the obstacle overlap with the dirty region
        if ( !RegionOverlap( cells, inDirty ) ) continue;

        Int642 const min = Max( Int642{ cells.x0, cells.y0 }, first );
        Int642 const max = Min( Int642{ cells.x1, cells.y1 }, end );
        ioGrid.FillBlocked( { min.x(), min.y(), max.x(), max.y() }, r.m_Layer );
    }

    if ( inRebuild ) ioGrid.RebuildIndex();
}

void asge::spatial::navgrid::Rebake(
    NavGrid &ioGrid, math::Rect inDirty, Obstacles inObstacles, bool inRebuild)
{
    auto const region = ToCells( ioGrid, inDirty );
    Rebake( ioGrid, region, inObstacles, inRebuild );
}
