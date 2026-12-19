#pragma once

#include <vector>

#include <ASGE/Core/Errors.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>

namespace asge::spatial
{

/**
 * @brief A dense width x height grid of T, stored row-major and indexed by (x, y).
 *
 * Coordinates are signed so neighbour math like x - 1 is safe; shapes must be non-negative.
 * Avoid T = bool: std::vector<bool> has no addressable elements, use uint8_t.
 */
template<typename T>
class Grid2D
{
public:
    Grid2D() = default;

    /**
     * @brief Builds a grid of the given shape with every cell set to inFill.
     */
    explicit Grid2D( math::Int642 inShape, T inFill = T{} ) { Resize( inShape, inFill ); }

    /**
     * @brief Changes the shape and resets every cell to inFill, discarding the old contents.
     */
    void Resize( math::Int642 inShape, T inFill = T{} )
    {
        m_Shape = inShape;
        m_Data.assign( static_cast<std::size_t>( inShape.x() * inShape.y() ), inFill );
    }

    /**
     * @brief Sets every cell to inValue.
     */
    void Fill( T const& inValue ) { m_Data.assign( m_Data.size(), inValue ); }

    /**
     * @brief The grid shape as (width, height).
     */
    math::Int642 Shape() const noexcept { return m_Shape; }

    /**
     * @brief True if inCell lies inside the grid.
     */
    bool InBounds( math::Int642 inCell ) const noexcept
    {
        return inCell.x() >= 0 && inCell.y() >= 0 
            && inCell.x() < m_Shape.x() 
            && inCell.y() < m_Shape.y();
    }

    /**
     * @brief The flat position of inCell in Data(), i.e. y * width + x.
     */
    std::size_t Index( math::Int642 inCell ) const noexcept 
    { 
        return static_cast<std::size_t>( inCell.y() * m_Shape.x() + inCell.x() );
    }

    /** @brief Get a cell back from an index of the grid */
    math::Int642 Cell( std::size_t inIndex ) const noexcept 
    {
        const auto idx = static_cast<std::int64_t>( inIndex );
        return { idx % m_Shape.x(), idx / m_Shape.x() };
    }

    /**
     * @brief The cell at inCell, unchecked: inCell must be in bounds.
     */
    T& operator()( math::Int642 inCell ) noexcept { return m_Data[Index( inCell )]; }

    /**
     * @brief Const overload of operator().
     */
    T const& operator()( math::Int642 inCell ) const noexcept { return m_Data[Index( inCell )]; }

    /**
     * @brief The cell at inCell; asserts that it is inside the grid.
     */
    T& At( math::Int642 inCell )
    {
        ASGE_ASSERT( InBounds( inCell ), "Grid2D cell out of range" );
        return (*this)( inCell );
    }

    /**
     * @brief Const overload of At().
     */
    T const& At( math::Int642 inCell ) const
    {
        ASGE_ASSERT( InBounds( inCell ), "Grid2D cell out of range" );
        return (*this)( inCell );
    }

    /**
     * @brief The width * height cells as one contiguous row-major block.
     */
    T* Data() noexcept { return m_Data.data(); }

    /**
     * @brief Const overload of Data().
     */
    T const* Data() const noexcept { return m_Data.data(); }

    /** @brief Counts the total number of elements of the grid */
    std::size_t Size() const noexcept { return m_Data.size(); }

private:
    std::vector<T> m_Data;                  // Cells, row-major
    math::Int642    m_Shape{ 0, 0 };         // Width and height
};

}
