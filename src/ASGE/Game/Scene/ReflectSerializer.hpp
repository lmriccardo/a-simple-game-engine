#pragma once

#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>

#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Core/Meta/Reflection/Reflect.hpp>
#include <ASGE/Core/Formats/TOML/TOML_TableView.hpp>

namespace asge::game::scene
{

/** @brief Field attribute: the key in the file, when it differs from the member name. */
struct Key
{
    str::StringView m_Name; // Key written to and read from the file
};

/** @brief Field attribute: reflected, but never saved. */
struct Transient {};

/** @brief Field attribute: a reflected class field whose own fields go in the parent table. */
struct Inline {};

/** @brief Field attribute: a reflected enum stored as its number, not its name. */
struct AsNumber {};

namespace reflect_details
{

template<typename T> inline constexpr bool k_IsOptional = false;
template<typename T> inline constexpr bool k_IsOptional<std::optional<T>> = true;

template<typename T>
concept IntLeaf = std::is_integral_v<T> && !std::is_same_v<T, bool>;

// An enum is stored under its reflected name; an enumerator without one is not written.
// A Float2 is stored as two floats, keys "<key>X" and "<key>Y"; a color as its packed RGBATo32A value.
template<typename T>
concept Leaf = IntLeaf<T> || std::is_floating_point_v<T> || std::is_same_v<T, bool>
    || std::is_same_v<T, str::String> || std::is_same_v<T, math::Float2> || std::is_same_v<T, graphics::RGBA_Color>
    || reflection::HasEnumReflector<T>;

template<typename T>
void WriteLeaf( formats::toml::TOMLTableView& ioTable, str::String const& inKey, T const& inValue, bool inAsNumber )
{
    if constexpr ( IntLeaf<T> ) ioTable.Set<std::int64_t>( inKey, static_cast<std::int64_t>( inValue ) );
    else if constexpr ( std::is_same_v<T, math::Float2> )
    {
        ioTable.Set( inKey + "X", inValue.x() );
        ioTable.Set( inKey + "Y", inValue.y() );
    }
    else if constexpr ( std::is_same_v<T, graphics::RGBA_Color> )
        ioTable.Set<std::int64_t>( inKey, static_cast<std::int64_t>( graphics::RGBATo32A( inValue ) ) );
    else if constexpr ( std::is_enum_v<T> )
    {
        if ( inAsNumber ) ioTable.Set<std::int64_t>( inKey, static_cast<std::int64_t>( inValue ) );
        else if ( auto const name = reflection::EnumName( inValue ) ) ioTable.Set( inKey, str::String( *name ) );
    }
    else ioTable.Set( inKey, inValue );
}

template<typename T>
void ReadLeaf( formats::toml::TOMLTableView const& inTable, str::String const& inKey, T& ioValue, bool inAsNumber )
{
    if constexpr ( IntLeaf<T> )
    {
        auto const read = inTable.Get( inKey, static_cast<std::int64_t>( ioValue ) );
        if ( std::in_range<T>( read ) ) ioValue = static_cast<T>( read );
    }
    else if constexpr ( std::is_same_v<T, float> ) ioValue = inTable.Get( inKey, ioValue );
    else if constexpr ( std::is_same_v<T, math::Float2> )
        ioValue = math::Float2{ inTable.Get( inKey + "X", ioValue.x() ), inTable.Get( inKey + "Y", ioValue.y() ) };
    else if constexpr ( std::is_same_v<T, graphics::RGBA_Color> )
    {
        auto const packed = inTable.Get( inKey, static_cast<std::int64_t>( graphics::RGBATo32A( ioValue ) ) );
        ioValue = graphics::C32AToRGBA( static_cast<graphics::Color32A>( packed ) );
    }
    else if constexpr ( std::is_enum_v<T> )
    {
        if ( inAsNumber )
        {
            // Only a number that matches an enumerator is taken
            auto const number = inTable.Get( inKey, static_cast<std::int64_t>( ioValue ) );
            for ( auto const& entry : reflection::EnumEntries<T>() )
                if ( static_cast<std::int64_t>( entry.m_Value ) == number ) ioValue = entry.m_Value;
            return;
        }

        // An unknown or missing name keeps the current value
        auto const current = reflection::EnumName( ioValue );
        auto const name = inTable.Get<str::String>( inKey, current ? str::String( *current ) : str::String{} );
        if ( auto const value = reflection::EnumFromName<T>( name ) ) ioValue = *value;
    }
    else ioValue = inTable.Get<T>( inKey, ioValue );
}

/** @brief The member pointer of entry I of T's field list. */
template<typename T, std::size_t I>
constexpr auto MemberAt() noexcept
{
    constexpr auto const& fields = reflection::Reflect<T>::k_Fields;
    using Entry = std::remove_cvref_t<std::tuple_element_t<I, std::remove_cvref_t<decltype( fields )>>>;
    if constexpr ( std::is_member_object_pointer_v<Entry> ) return std::get<I>( fields );
    else return Entry::k_Ptr;
}

/** @brief The key the field is stored under. */
inline str::String KeyOf( reflection::FieldInfo const& inInfo )
{
    auto const* key = inInfo.Attribute<Key>();
    return key ? str::String( key->m_Name ) : inInfo.Name();
}

template<typename T>
void WriteFields( T const& inValue, formats::toml::TOMLTableView& ioTable );

template<typename T>
void ReadFields( T& ioValue, formats::toml::TOMLTableView const& inTable );

template<typename T, std::size_t I>
void WriteField( T const& inValue, formats::toml::TOMLTableView& ioTable )
{
    auto const& info = reflection::FieldInfoOf<T>()[I];
    if ( info.Has<Transient>() ) return;

    auto const& value = inValue.*MemberAt<T, I>();
    using F = std::remove_cvref_t<decltype( value )>;

    if constexpr ( k_IsOptional<F> )
    {
        // An optional class is a subtable that exists only while it holds a value
        static_assert( reflection::HasReflectorFields<typename F::value_type>, "optional of a non-reflected type" );
        if ( value )
        {
            auto child = ioTable.Table( KeyOf( info ) );
            WriteFields( *value, child );
        }
    }
    else if constexpr ( reflection::HasReflectorFields<F> )
    {
        if ( info.Has<Inline>() ) WriteFields( value, ioTable );
        else
        {
            auto child = ioTable.Table( KeyOf( info ) );
            WriteFields( value, child );
        }
    }
    else
    {
        static_assert( Leaf<F>, "field type has no reflection serialization: use a hand-written Serializer" );
        WriteLeaf( ioTable, KeyOf( info ), value, info.Has<AsNumber>() );
    }
}

template<typename T, std::size_t I>
void ReadField( T& ioValue, formats::toml::TOMLTableView const& inTable )
{
    auto const& info = reflection::FieldInfoOf<T>()[I];
    if ( info.Has<Transient>() ) return;

    auto& value = ioValue.*MemberAt<T, I>();
    using F = std::remove_cvref_t<decltype( value )>;

    if constexpr ( k_IsOptional<F> )
    {
        static_assert( reflection::HasReflectorFields<typename F::value_type>, "optional of a non-reflected type" );
        if ( auto child = inTable.GetTable( KeyOf( info ) ) )
        {
            typename F::value_type inner{};
            ReadFields( inner, child.Value() );
            value = inner;
        }
    }
    else if constexpr ( reflection::HasReflectorFields<F> )
    {
        if ( info.Has<Inline>() ) ReadFields( value, inTable );
        else if ( auto child = inTable.GetTable( KeyOf( info ) ) ) ReadFields( value, child.Value() );
    }
    else
    {
        static_assert( Leaf<F>, "field type has no reflection serialization: use a hand-written Serializer" );
        ReadLeaf( inTable, KeyOf( info ), value, info.Has<AsNumber>() );
    }
}

template<typename T>
void WriteFields( T const& inValue, formats::toml::TOMLTableView& ioTable )
{
    [&]<std::size_t... Is>( std::index_sequence<Is...> )
    {
        ( WriteField<T, Is>( inValue, ioTable ), ... );
    }( std::make_index_sequence<reflection::k_OwnFieldCount<T>>{} );
}

template<typename T>
void ReadFields( T& ioValue, formats::toml::TOMLTableView const& inTable )
{
    [&]<std::size_t... Is>( std::index_sequence<Is...> )
    {
        ( ReadField<T, Is>( ioValue, inTable ), ... );
    }( std::make_index_sequence<reflection::k_OwnFieldCount<T>>{} );
}

} // namespace reflect_details

} // namespace asge::game::scene
