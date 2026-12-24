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
     * @brief True if (inX, inY) lies inside the grid.
     */
    bool InBounds( std::int64_t inX, std::int64_t inY ) const noexcept
    {
        return inX >= 0 && inY >= 0 && inX < m_Shape.x() && inY < m_Shape.y();
    }

    /**
     * @brief Same as InBounds(x, y).
     */
    bool InBounds( math::Int642 inCell ) const noexcept { return InBounds( inCell.x(), inCell.y() ); }

    /**
     * @brief The flat position of (inX, inY) in Data(), i.e. y * width + x.
     */
    std::size_t Index( std::int64_t inX, std::int64_t inY ) const noexcept
    {
        return static_cast<std::size_t>( inY * m_Shape.x() + inX );
    }

    /**
     * @brief Same as Index(x, y).
     */
    std::size_t Index( math::Int642 inCell ) const noexcept { return Index( inCell.x(), inCell.y() ); }

    /** @brief Get a cell back from an index of the grid */
    math::Int642 ToCell( std::size_t inIndex ) const noexcept 
    {
        const auto idx = static_cast<std::int64_t>( inIndex );
        return { idx % m_Shape.x(), idx / m_Shape.x() };
    }

    /**
     * @brief The cell at (inX, inY), unchecked: it must be in bounds.
     */
    T& operator()( std::int64_t inX, std::int64_t inY ) noexcept { return m_Data[Index( inX, inY )]; }

    /**
     * @brief Const overload of operator().
     */
    T const& operator()( std::int64_t inX, std::int64_t inY ) const noexcept { return m_Data[Index( inX, inY )]; }

    /**
     * @brief Same as operator()(x, y).
     */
    T& operator()( math::Int642 inCell ) noexcept { return (*this)( inCell.x(), inCell.y() ); }

    /**
     * @brief Const overload of operator().
     */
    T const& operator()( math::Int642 inCell ) const noexcept { return (*this)( inCell.x(), inCell.y() ); }

    /**
     * @brief The cell at (inX, inY); asserts that it is inside the grid.
     */
    T& At( std::int64_t inX, std::int64_t inY )
    {
        ASGE_ASSERT( InBounds( inX, inY ), "Grid2D cell out of range" );
        return (*this)( inX, inY );
    }

    /**
     * @brief Const overload of At().
     */
    T const& At( std::int64_t inX, std::int64_t inY ) const
    {
        ASGE_ASSERT( InBounds( inX, inY ), "Grid2D cell out of range" );
        return (*this)( inX, inY );
    }

    /**
     * @brief Same as At(x, y).
     */
    T& At( math::Int642 inCell ) { return At( inCell.x(), inCell.y() ); }

    /**
     * @brief Const overload of At().
     */
    T const& At( math::Int642 inCell ) const { return At( inCell.x(), inCell.y() ); }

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
    std::vector<T>  m_Data;                  // Cells, row-major
    math::Int642    m_Shape{ 0, 0 };         // Width and height
};

}
