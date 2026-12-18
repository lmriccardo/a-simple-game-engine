#pragma once

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

namespace asge::reflection
{

/** @brief One enumerator and the name it is shown and saved under. */
template<typename E>
requires std::is_enum_v<E>
struct EnumEntry
{
    std::string_view m_Name;  // Name of the enumerator
    E                m_Value; // The enumerator
};

/** @brief Names inValue as inName in an ASGE_REFLECT_ENUM list. */
template<typename E>
[[nodiscard]] constexpr EnumEntry<E> Named( std::string_view inName, E inValue ) noexcept
{
    return { inName, inValue };
}

/**
 * @brief Specialize to make an enum reflectable, see ASGE_REFLECT_ENUM.
 *
 * A specialization declares `k_Entries`, an array of EnumEntry.
 */
template<typename E> struct ReflectEnum;

template<typename E> concept HasEnumReflector = std::is_enum_v<E> && requires { ReflectEnum<E>::k_Entries; };

/** @brief Every named enumerator of E, in declaration order. */
template<HasEnumReflector E>
[[nodiscard]] constexpr std::span<EnumEntry<E> const> EnumEntries() noexcept
{
    return ReflectEnum<E>::k_Entries;
}

/** @brief The name of inValue; empty if it has none. */
template<HasEnumReflector E>
[[nodiscard]] constexpr std::optional<std::string_view> EnumName( E inValue ) noexcept
{
    for ( auto const& entry : EnumEntries<E>() )
        if ( entry.m_Value == inValue ) return entry.m_Name;
    return std::nullopt;
}

/** @brief The enumerator named inName; empty if there is none. */
template<HasEnumReflector E>
[[nodiscard]] constexpr std::optional<E> EnumFromName( std::string_view inName ) noexcept
{
    for ( auto const& entry : EnumEntries<E>() )
        if ( entry.m_Name == inName ) return entry.m_Value;
    return std::nullopt;
}

} // namespace asge::reflection

#define ASGE_REFLECT_CONCAT_IMPL( a, b ) a##b
#define ASGE_REFLECT_CONCAT( a, b ) ASGE_REFLECT_CONCAT_IMPL( a, b )

#define ASGE_REFLECT_ENUM_IMPL( Alias, Type, ... )                                                  \
    using Alias = Type;                                                                             \
    template<> struct asge::reflection::ReflectEnum<Alias>                                          \
    {                                                                                               \
        using T = Alias;                                                                            \
        static constexpr auto k_Entries = std::to_array<asge::reflection::EnumEntry<Alias>>( { __VA_ARGS__ } ); \
    }

/**
 * @brief Reflects the enum Type with a name for each enumerator, where T names Type.
 *
 * Use at global scope: ASGE_REFLECT_ENUM( game::Side,
 *     asge::reflection::Named( "left", T::Left ), asge::reflection::Named( "right", T::Right ) );
 */
#define ASGE_REFLECT_ENUM( Type, ... ) \
    ASGE_REFLECT_ENUM_IMPL( ASGE_REFLECT_CONCAT( AsgeReflectedEnum, __COUNTER__ ), Type, __VA_ARGS__ )
