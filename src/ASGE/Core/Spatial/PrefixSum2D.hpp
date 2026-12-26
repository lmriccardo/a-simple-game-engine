#pragma once

#include <concepts>
#include <ASGE/Core/Traits.hpp>
#include "Grid2D.hpp"

namespace asge::spatial
{

/** @brief Cells [x0, x1) x [y0, y1) of a grid; x1 and y1 are excluded */
struct RectRegion
{
    int64_t x0, y0;
    int64_t x1, y1;
};

inline bool RegionOverlap( RectRegion const& a, RectRegion const& b ) noexcept
{
    return a.x0 < b.x1 && a.x1 > b.x0 && a.y0 < b.y1 && a.y1 > b.y0;
}

/**
 * @brief Enforce any PrefixSum2D Containers source to have at
 *        least the Shape method returning the shape of the grid,
 *        and the overload for operator()(int64_t, int64_t) that
 *        returns something convertible to the input parameter T
 */
template<typename Container, typename T>
concept SatSrcContainer = 
requires(Container const& c, std::int64_t x, std::int64_t y) 
{
    { c.Shape() } -> std::same_as<math::Int642>;
    { c(x, y) } -> std::convertible_to<T>;
};

template<traits::Numeric T, SatSrcContainer<T> Container>
class PrefixSum2D final : public Grid2D<T>
{
    using Base = Grid2D<T>;

    Container    m_Source;
    math::Int642 m_Shape;
public:
    explicit PrefixSum2D( Container inSource ) 
        : Base( inSource.Shape() + 1, static_cast<T>(0) )
        , m_Source( std::move(inSource) )
    {
        m_Shape = m_Source.Shape();
    }

    /** 
     * @brief The shape of the summed area table
     * 
     * It returns the shape of the underlying grid - 1, since the
     * summed area table, in order to handle negative offsets,
     * was built incrementing each axis dimension by 1.
     */
    inline math::Int642 const& Shape() const noexcept { return m_Shape; }

    /**
     * @brief Recomputes the sums from source cell inFrom onwards.
     *
     * Call with (0, 0) before querying: the constructor leaves every sum at zero.
     * For a later update, no changed cell may lie left of or above inFrom.
     * inFrom must not be negative.
     */
    void Rebuild( math::Int642 inFrom )
    {
        for ( std::int64_t y = inFrom.y(); y < Shape().y(); ++y )
        {
            for ( std::int64_t x = inFrom.x(); x < Shape().x(); ++x )
            {
                this->At( x + 1, y + 1 ) = m_Source(    x,  y ) 
                                         + this->At( x, y + 1 )
                                         + this->At( x + 1, y )
                                         - this->At(    x,  y ); 
            }
        }
    }

    /** @brief Get the prefix sum at given position (x, y) -> (x+1,y+1) */
    T operator()( std::int64_t inX, std::int64_t inY ) const noexcept 
    { return this->At( inX + 1, inY + 1 ); }

    /**
     * @brief Compute the sum of a rectangular area
     *
     * The region must be ordered and inside the grid; an empty one sums to 0.
     */
    T Sum( RectRegion inRect ) const noexcept
    {
        ASGE_ASSERT( inRect.x0 >= 0 && inRect.y0 >= 0
                  && inRect.x0 <= inRect.x1 && inRect.y0 <= inRect.y1
                  && inRect.x1 <= Shape().x() && inRect.y1 <= Shape().y(),
                     "PrefixSum2D region out of range" );

        // Table entry (x, y) holds the sum of the cells before x and before y
        return  this->At( inRect.x1, inRect.y1 )
            +   this->At( inRect.x0, inRect.y0 )
            -   this->At( inRect.x0, inRect.y1 )
            -   this->At( inRect.x1, inRect.y0 );
    }
};

}