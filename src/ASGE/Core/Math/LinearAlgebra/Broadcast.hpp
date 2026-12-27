#pragma once

#include <algorithm>
#include <type_traits>
#include <utility>
#include <cmath>

#include "VectorN.hpp"

namespace asge::math
{

namespace _internal
{

/**
 * @brief The component count of a vector argument.
 */
template<std::size_t N, traits::Numeric T, typename Derived>
constexpr std::size_t Dim( VecN<N, T, Derived> const* ) noexcept { return N; }

/**
 * @brief Zero, marking an argument as a scalar.
 */
constexpr std::size_t Dim( void const* ) noexcept { return 0; }

/**
 * @brief Component ii of a vector argument, or the scalar argument itself.
 */
template<std::size_t N, typename X>
constexpr auto At( X const& inArg, std::size_t ii ) noexcept
{
    constexpr std::size_t M = Dim( static_cast<X const*>(nullptr) );
    static_assert( M == 0 || M == N, "Vector sizes differ" );

    if constexpr ( M == 0 ) return inArg;
    else return inArg.Data()[ii];
}

template<std::size_t N, typename X>
using element_t = decltype( At<N>( std::declval<X const&>(), 0 ) );

}

/**
 * @brief Applies inFn to each component; scalar arguments repeat.
 *
 * The result has inVec's vector type, holding what inFn returns.
 */
template<std::size_t N, traits::Numeric T, typename Derived, typename Fn, typename... Args>
constexpr auto Broadcast( Fn inFn, VecN<N, T, Derived> const& inVec, Args const&... inArgs )
{
    using R = std::invoke_result_t<Fn, T, _internal::element_t<N, Args>...>;
    using Self = std::conditional_t<std::is_void_v<Derived>, VecN<N, T>, Derived>;

    typename _internal::rebind_derived_trait<Self>::template type<R> result;
    for ( std::size_t ii = 0; ii < N; ++ii )
    {
        result.Data()[ii] = inFn( inVec.Data()[ii], _internal::At<N>( inArgs, ii )... );
    }
    return result;
}

/**
 * @brief Adds inScalar to every component.
 */
template<std::size_t N, traits::Numeric T, typename Derived, traits::Numeric U>
constexpr auto operator+( VecN<N, T, Derived> const& inVec, U inScalar ) noexcept
{
    using R = std::common_type_t<T, U>;
    return Broadcast( []( T a, U b ) { return static_cast<R>( a + b ); }, inVec, inScalar );
}

/**
 * @brief Scalar plus vector; same as vec + scalar.
 */
template<std::size_t N, traits::Numeric T, typename Derived, traits::Numeric U>
constexpr auto operator+( U inScalar, VecN<N, T, Derived> const& inVec ) noexcept
{
    return inVec + inScalar;
}

/**
 * @brief Subtracts inScalar from every component.
 */
template<std::size_t N, traits::Numeric T, typename Derived, traits::Numeric U>
constexpr auto operator-( VecN<N, T, Derived> const& inVec, U inScalar ) noexcept
{
    using R = std::common_type_t<T, U>;
    return Broadcast( []( T a, U b ) { return static_cast<R>( a - b ); }, inVec, inScalar );
}

/**
 * @brief Scalar minus vector, component-wise.
 */
template<std::size_t N, traits::Numeric T, typename Derived, traits::Numeric U>
constexpr auto operator-( U inScalar, VecN<N, T, Derived> const& inVec ) noexcept
{
    using R = std::common_type_t<T, U>;
    return Broadcast( []( T a, U b ) { return static_cast<R>( b - a ); }, inVec, inScalar );
}

/**
 * @brief Adds inScalar to every component, in place.
 */
template<std::size_t N, traits::Numeric T, typename Derived, traits::Numeric U>
constexpr auto& operator+=( VecN<N, T, Derived>& inVec, U inScalar ) noexcept
{
    for ( std::size_t ii = 0; ii < N; ++ii )
    {
        inVec.Data()[ii] = static_cast<T>( inVec.Data()[ii] + inScalar );
    }
    return inVec;
}

/**
 * @brief Subtracts inScalar from every component, in place.
 */
template<std::size_t N, traits::Numeric T, typename Derived, traits::Numeric U>
constexpr auto& operator-=( VecN<N, T, Derived>& inVec, U inScalar ) noexcept
{
    for ( std::size_t ii = 0; ii < N; ++ii )
    {
        inVec.Data()[ii] = static_cast<T>( inVec.Data()[ii] - inScalar );
    }
    return inVec;
}

/**
 * @brief The smaller of each component and inOther, a scalar or a vector.
 */
template<std::size_t N, traits::Numeric T, typename Derived, typename B>
constexpr auto Min( VecN<N, T, Derived> const& inVec, B const& inOther ) noexcept
{
    using U = _internal::element_t<N, B>;
    using R = std::common_type_t<T, U>;
    return Broadcast( []( T a, U b ) { return std::min<R>( a, b ); }, inVec, inOther );
}

/**
 * @brief The larger of each component and inOther, a scalar or a vector.
 */
template<std::size_t N, traits::Numeric T, typename Derived, typename B>
constexpr auto Max( VecN<N, T, Derived> const& inVec, B const& inOther ) noexcept
{
    using U = _internal::element_t<N, B>;
    using R = std::common_type_t<T, U>;
    return Broadcast( []( T a, U b ) { return std::max<R>( a, b ); }, inVec, inOther );
}

/**
 * @brief Restricts each component to [inMin, inMax]; bounds are scalars or vectors.
 *
 * Requires inMin <= inMax.
 */
template<std::size_t N, traits::Numeric T, typename Derived, typename Lo, typename Hi>
constexpr auto Clamp( VecN<N, T, Derived> const& inVec, Lo const& inMin, Hi const& inMax ) noexcept
{
    return Min( Max( inVec, inMin ), inMax );
}

/**
 * @brief Rounds each component down.
 */
template<std::size_t N, std::floating_point T, typename Derived>
auto Floor( VecN<N, T, Derived> const& inVec ) noexcept
{
    return Broadcast( []( T a ) { return std::floor( a ); }, inVec );
}

/**
 * @brief Rounds each component up.
 */
template<std::size_t N, std::floating_point T, typename Derived>
auto Ceil( VecN<N, T, Derived> const& inVec ) noexcept
{
    return Broadcast( []( T a ) { return std::ceil( a ); }, inVec );
}

/**
 * @brief Absolute value of each component.
 */
template<std::size_t N, traits::Numeric T, typename Derived>
auto Abs( VecN<N, T, Derived> const& inVec ) noexcept
{
    return Broadcast( []( T a ) { return std::abs( a ); }, inVec );
}

}
