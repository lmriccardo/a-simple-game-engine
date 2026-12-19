#pragma once

#include "VectorN.hpp"

namespace asge::math
{

/**
 * @brief A two-component vector of numeric type T, with named x() and y() accessors.
 *
 * Builds on VecN<2, T>, inheriting its arithmetic operators and storage. The
 * Float2, Double2, Int2 and Int642 aliases cover the common types.
 */
template<traits::Numeric T>
class Vec2 final : public VecN<2, T, Vec2<T>>
{
    template<std::size_t, traits::Numeric, typename>
    friend class VecN;

public:
    using base = VecN<2, T, Vec2<T>>;

    template<traits::Numeric U>
    using rebind = Vec2<U>;
    
    using typename base::value_type;
    using typename base::reference;
    using typename base::const_reference;

    /**
     * @brief Returns the vector (0, 0).
     */
    static Vec2 Zero()
    {
        return Vec2( base::Zero() );
    }

    /**
     * @brief Leaves the components uninitialized.
     */
    Vec2() = default;

    /**
     * @brief Builds the vector from exactly two numbers (x, y), converted to T.
     */
    template<traits::Numeric... Us>
    requires (sizeof...(Us) == 2)
    constexpr explicit Vec2( Us... inValues ) : base( inValues... )
    {}

    /**
     * @brief Builds the vector from a brace list; missing components are 0.
     *
     * Extra values past the second are ignored.
     */
    constexpr Vec2( std::initializer_list<T> inList ) : base( inList )
    {}

    /**
     * @brief Converts from the underlying VecN, e.g. the result of an operator.
     */
    Vec2(const base& inBase) : base(inBase) {}

    /**
     * @brief Converts from a Vec2 of another element type, component by component.
     */
    template<traits::Numeric U>
    requires (!std::is_same_v<U, T>)
    Vec2( Vec2<U> const& inOther ) : base( inOther ) {}

    /**
     * @brief Assigns from a Vec2 of another element type, component by component.
     */
    template<traits::Numeric U>
    requires (!std::is_same_v<U, T>)
    Vec2& operator=( Vec2<U> const& inOther )
    {
        base::operator=( inOther );
        return *this;
    }

    /**
     * @brief The first component, by reference.
     */
    constexpr reference x() { return (*this)[0]; }

    /**
     * @brief The second component, by reference.
     */
    constexpr reference y() { return (*this)[1]; }

    /**
     * @brief The first component, by value.
     */
    constexpr value_type x() const { return (*this)[0]; }

    /**
     * @brief The second component, by value.
     */
    constexpr value_type y() const { return (*this)[1]; }

    using base::operator+;
    using base::operator-;
    using base::operator*;
    using base::operator/;
    using base::operator+=;
    using base::operator-=;
    using base::operator*=;
    using base::operator/=;
    using base::operator==;
    using base::operator!=;

private:
    using base::operator[];
};

using Float2 = Vec2<float>;
using Double2 = Vec2<double>;
using Int2 = Vec2<int>;
using Int642 = Vec2<std::int64_t>;
using Size2 = Vec2<std::size_t>;

DEFINE_REBIND_TRAIT(Vec2)

/**
 * @brief Rotates inVector by inAngle radians about the origin.
 *
 * Positive angles turn clockwise on screen, matching this engine's
 * screen-space (Y-down) convention.
 */
Float2 Rotate( Float2 inVector, float inAngle ) noexcept;

}