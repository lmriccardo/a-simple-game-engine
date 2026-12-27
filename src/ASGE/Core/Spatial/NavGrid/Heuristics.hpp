#pragma once

#include <numbers>

#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Broadcast.hpp>
#include <ASGE/Core/Traits.hpp>

namespace asge::spatial::navgrid
{

template<traits::Numeric T> using Point = math::Vec2<T>;

/** @brief A callable estimating the cost between two points */
template<typename H, typename T>
concept Heuristic = requires( H const& h, Point<T> const& a, Point<T> const& b )
{
    { h( a, b ) } noexcept -> std::convertible_to<float>;
};

/** @brief Distance moving in four directions */
template<traits::Numeric T>
struct Manhattan
{
    float operator()( Point<T> const& a, Point<T> const& b ) const noexcept
    {
        auto delta = math::Abs( a - b );
        return static_cast<float>( delta.x() + delta.y() );
    }
};

/** @brief Distance when a diagonal step costs one */
template<traits::Numeric T>
struct Chebyshev
{
    float operator()( Point<T> const& a, Point<T> const& b ) const noexcept
    {
        auto delta = math::Abs( a - b );
        return static_cast<float>(std::max( delta.x(), delta.y() ));
    }
};

/** @brief Straight-line distance */
template<traits::Numeric T>
struct Euclidean
{
    float operator()( Point<T> const& a, Point<T> const& b ) const noexcept
    {
        return static_cast<float>( math::Distance( a, b ) );
    }
};

/** @brief Distance moving in eight directions */
template<traits::Numeric T>
struct Octile
{
    float operator()( Point<T> const& a, Point<T> const& b ) const noexcept
    {
        auto delta = math::Abs( a - b );
        float const dx = static_cast<float>( delta.x() );
        float const dy = static_cast<float>( delta.y() );
        return ( dx + dy ) + ( std::numbers::sqrt2_v<float> - 2.0f ) * std::min( dx, dy );
    }
};

}