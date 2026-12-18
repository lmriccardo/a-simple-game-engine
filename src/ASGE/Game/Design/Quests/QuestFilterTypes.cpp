#include "QuestFilterTypes.hpp"

#include <charconv>
#include <optional>

namespace
{

/**
 * @brief Parses the whole of inText as a T with std::from_chars.
 *
 * nullopt when the text is not a T or has trailing characters.
 */
template<typename T>
std::optional<T> ParseNumber( asge::str::StringView inText )
{
    T value{};
    auto const end = inText.data() + inText.size();
    auto const [ ptr, ec ] = std::from_chars( inText.data(), end, value );
    if ( ec != std::errc{} || ptr != end ) return std::nullopt;
    return value;
}

/**
 * @brief Registers T as a filter type that parses the filter text and compares with ==.
 *
 * The text is validated at load time, so a filter like level="abc" fails to load.
 */
template<typename T>
void RegisterNumber( asge::game::quest::QuestFilterTypes& ioTypes )
{
    // ponytail: re-parses the filter text on every match; cache the parsed value if it shows up in profiles
    ioTypes.Register<T>(
        []( T const& inValue, asge::str::StringView inFilter ) {
            auto const parsed = ParseNumber<T>( inFilter );
            return parsed && *parsed == inValue;
        },
        []( asge::str::StringView inFilter ) { return ParseNumber<T>( inFilter ).has_value(); },
        []( void* outValue, asge::str::StringView inText ) {
            auto const parsed = ParseNumber<T>( inText );
            if ( parsed ) *static_cast<T*>( outValue ) = *parsed;
            return parsed.has_value();
        }
    );
}

}

asge::game::quest::QuestFilterTypes::QuestFilterTypes()
{
    Register<str::String>(
        []( str::String const& inValue, str::StringView inFilter ) { return inValue == inFilter; },
        {},
        []( void* outValue, str::StringView inText ) { *static_cast<str::String*>( outValue ) = inText; return true; } );

    Register<bool>(
        []( bool const& inValue, str::StringView inFilter ) { return inFilter == ( inValue ? "true" : "false" ); },
        []( str::StringView inFilter ) { return inFilter == "true" || inFilter == "false"; },
        []( void* outValue, str::StringView inText ) {
            *static_cast<bool*>( outValue ) = inText == "true";
            return inText == "true" || inText == "false";
        } );

    RegisterNumber<short>( *this );
    RegisterNumber<unsigned short>( *this );
    RegisterNumber<int>( *this );
    RegisterNumber<unsigned int>( *this );
    RegisterNumber<long>( *this );
    RegisterNumber<unsigned long>( *this );
    RegisterNumber<long long>( *this );
    RegisterNumber<unsigned long long>( *this );
    RegisterNumber<float>( *this );
    RegisterNumber<double>( *this );
}

asge::game::quest::FilterType const*
asge::game::quest::QuestFilterTypes::Find( rtti::TypeId inType ) const noexcept
{
    auto it = m_Types.find( inType );
    return it == m_Types.end() ? nullptr : &it->second;
}
