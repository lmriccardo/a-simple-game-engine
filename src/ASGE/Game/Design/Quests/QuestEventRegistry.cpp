#include "QuestEventRegistry.hpp"

#include <algorithm>
#include <cctype>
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
void RegisterNumber( asge::game::quest::QuestEventRegistry& ioRegistry )
{
    // ponytail: re-parses the filter text on every match; cache the parsed value if it shows up in profiles
    ioRegistry.RegisterFilterType<T>(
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

asge::str::String asge::game::quest::QuestTypeName( str::StringView inTypeName )
{
    if ( auto const scope = inTypeName.rfind( "::" ); scope != str::StringView::npos )
        inTypeName.remove_prefix( scope + 2 );
    return str::String( inTypeName );
}

asge::str::String asge::game::quest::QuestFieldName( str::StringView inMember )
{
    if ( inMember.starts_with( "m_" ) ) inMember.remove_prefix( 2 );

    str::String name( inMember );
    if ( !name.empty() ) name[0] = static_cast<char>( std::tolower( static_cast<unsigned char>( name[0] ) ) );
    return name;
}

asge::game::quest::QuestEventRegistry::QuestEventRegistry(asge::events::EventBus &inBus)
: m_EventBus( inBus ), m_Alive( std::make_shared<char>() )
{
    RegisterFilterType<str::String>(
        []( str::String const& inValue, str::StringView inFilter ) { return inValue == inFilter; },
        {},
        []( void* outValue, str::StringView inText ) { *static_cast<str::String*>( outValue ) = inText; return true; } );

    RegisterFilterType<bool>(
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

asge::Result<asge::str::String const*> asge::game::quest::QuestEventRegistry::AddEvent(
    str::String const& inEventName, std::vector<reflection::FieldRef> const& inFields )
{
    using RetType = Result<str::String const*>;
    using errors::QuestError;

    if ( m_Entries.contains( inEventName ) ) return RetType::Err(
        make_error_code( QuestError::Registry_EventAlreadyExists ), inEventName );

    EntryFields fields;
    for ( reflection::FieldRef const& ref : inFields )
    {
        if ( !FindFilterType( ref.m_Info->Type() ) || ref.m_Info->Has<reflection::Hidden>() ) continue;

        str::String name = QuestFieldName( ref.m_Info->Name() );
        if ( std::ranges::contains( fields, name, &EventField::m_Name ) ) return RetType::Err(
            make_error_code( QuestError::Registry_DuplicateFieldName ), inEventName + "." + name );

        fields.push_back( { std::move( name ), ref } );
    }

    auto [ entry, _ ] = m_Entries.emplace( inEventName, std::move( fields ) );
    return RetType::Ok( &entry->first );
}

asge::game::quest::QuestEventRegistry::EntryFields const *
asge::game::quest::QuestEventRegistry::Fields(str::String const &inEventName) const noexcept
{
    auto it = m_Entries.find( inEventName );
    return it == m_Entries.end() ? nullptr : &it->second;
}

asge::game::quest::QuestEventRegistry::FilterType const *
asge::game::quest::QuestEventRegistry::FindFilterType(rtti::TypeId inType) const noexcept
{
    auto it = m_FilterTypes.find( inType );
    return it == m_FilterTypes.end() ? nullptr : &it->second;
}

asge::game::quest::QuestEventRegistry::ActionCallback const *
asge::game::quest::QuestEventRegistry::FindAction(str::StringView inName) const noexcept
{
    return FindAction( FindActionId( inName ) );
}

asge::game::quest::QuestEventRegistry::ActionCallback const *
asge::game::quest::QuestEventRegistry::FindAction(ActionId inId) const noexcept
{
    return inId < m_Actions.size() ? &m_Actions[inId].m_Callback : nullptr;
}

asge::game::quest::ActionId asge::game::quest::QuestEventRegistry::FindActionId(str::StringView inName) const noexcept
{
    auto it = m_ActionNames.find( inName );
    return it == m_ActionNames.end() ? k_InvalidIndex : it->second;
}

asge::game::quest::QuestEventRegistry::ConditionCallback const *
asge::game::quest::QuestEventRegistry::FindCondition(std::size_t inId) const noexcept
{
    return inId < m_Conditions.size() ? &m_Conditions[inId].m_Callback : nullptr;
}

std::size_t asge::game::quest::QuestEventRegistry::FindConditionId(str::StringView inName) const noexcept
{
    auto it = m_ConditionNames.find( inName );
    return it == m_ConditionNames.end() ? k_InvalidIndex : it->second;
}

bool asge::game::quest::QuestEventRegistry::HasEvent(str::String const &inEventName) const noexcept
{
    return Fields( inEventName ) != nullptr;
}

bool asge::game::quest::QuestEventRegistry::HasEventField(
    str::String const &inEventName, str::StringView inField) const noexcept
{
    auto const* fields = Fields( inEventName );
    return fields && std::ranges::any_of( *fields,
        [&]( EventField const& f ) { return str::StringView( f.m_Name ) == inField; } );
}

bool asge::game::quest::QuestEventRegistry::IsValidFilter(
    str::String const &inEventName, str::StringView inField, str::StringView inValue) const
{
    auto const* fields = Fields( inEventName );
    return fields && IsValidValue( *fields, inField, inValue );
}

bool asge::game::quest::QuestEventRegistry::IsValidActionArg(
    std::size_t inId, str::StringView inName, str::StringView inValue ) const
{
    return inId < m_Actions.size() && IsValidValue( m_Actions[inId].m_Fields, inName, inValue );
}

bool asge::game::quest::QuestEventRegistry::IsValidConditionArg(
    std::size_t inId, str::StringView inName, str::StringView inValue ) const
{
    return inId < m_Conditions.size() && IsValidValue( m_Conditions[inId].m_Fields, inName, inValue );
}

bool asge::game::quest::QuestEventRegistry::IsValidValue(
    EntryFields const& inFields, str::StringView inName, str::StringView inValue ) const
{
    auto field = std::ranges::find_if( inFields,
        [&]( EventField const& f ) { return str::StringView( f.m_Name ) == inName; } );
    if ( field == inFields.end() ) return false;

    // Every stored field has a filter type
    auto const& validate = FindFilterType( field->m_Ref.m_Info->Type() )->m_Validate;
    return !validate || validate( inValue );
}

asge::Result<asge::game::quest::QuestEventRegistry::EntryFields>
asge::game::quest::QuestEventRegistry::ArgFields(
    str::String const& inTypeName, std::vector<reflection::FieldRef> const& inFields ) const
{
    using RetType = Result<EntryFields>;

    EntryFields fields;
    for ( reflection::FieldRef const& ref : inFields )
    {
        auto const* type = FindFilterType( ref.m_Info->Type() );
        if ( !type || !type->m_Parse || ref.m_Info->Has<reflection::Hidden>() ) continue;

        str::String name = QuestFieldName( ref.m_Info->Name() );
        if ( std::ranges::contains( fields, name, &EventField::m_Name ) ) return RetType::Err(
            make_error_code( errors::QuestError::Registry_DuplicateFieldName ), inTypeName + "." + name );

        fields.push_back( { std::move( name ), ref } );
    }
    return RetType::Ok( std::move( fields ) );
}

void asge::game::quest::QuestEventRegistry::Fill(
    EntryFields const& inFields, reflection::ObjectRef inObject, QuestArgs const& inArgs ) const
{
    for ( auto const& [ name, value ] : inArgs )
    {
        auto field = std::ranges::find( inFields, name, &EventField::m_Name );
        if ( field == inFields.end() ) continue;

        auto address = field->m_Ref.Address( inObject );
        if ( address )
            FindFilterType( field->m_Ref.m_Info->Type() )->m_Parse( const_cast<void*>( address.Value() ), value );
    }
}

bool asge::game::quest::QuestEventRegistry::Matches(
    ObjectiveDef const &inObjective, str::String const &inEventName, reflection::ConstObjectRef inEvent) const
{
    if ( inObjective.m_Type != inEventName ) return false;

    EntryFields const* fields = Fields( inEventName );
    if ( !fields ) return false;

    for ( auto const& [ name, filter ] : inObjective.m_Filters )
    {
        auto field = std::ranges::find( *fields, name, &EventField::m_Name );
        if ( field == fields->end() ) return false;

        auto value = field->m_Ref.Address( inEvent );
        if ( !value ) return false; // inEvent is not the registered event type

        // Register guarantees every field type has a filter type
        if ( !FindFilterType( field->m_Ref.m_Info->Type() )->m_Match( value.Value(), filter ) )
        {
            return false;
        }
    }

    return true;
}
