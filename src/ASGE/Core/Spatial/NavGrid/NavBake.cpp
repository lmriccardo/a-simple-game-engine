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

void asge::spatial::navgrid::BakeAll(NavGrid &ioGrid, Obstacles inObstacles, float inBaseCost)
{
    // Reset the entire navgrid with the input base cost
    ioGrid.Reset( inBaseCost );

    // Take all obstacles and fill the grid with blocked values
    for ( auto const& r : inObstacles )
    {
        ioGrid.FillBlocked( ToCells( ioGrid, r ) );
    }

    // The last step is to refine the prefix sum with all blocked cells count
    ioGrid.RebuildIndex( { 0, 0 } );
}