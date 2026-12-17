#include "QuestEventRegistry.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <optional>

#include <ASGE/Core/Formats/XML/XML.hpp>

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
        []( asge::str::StringView inFilter ) { return ParseNumber<T>( inFilter ).has_value(); }
    );
}

/**
 * @brief The quest-file name of the member inMember: m_Target -> target.
 */
asge::str::String QuestFieldName( asge::str::StringView inMember )
{
    if ( inMember.starts_with( "m_" ) ) inMember.remove_prefix( 2 );

    asge::str::String name( inMember );
    if ( !name.empty() ) name[0] = static_cast<char>( std::tolower( static_cast<unsigned char>( name[0] ) ) );
    return name;
}

}

asge::game::quest::QuestEventRegistry::QuestEventRegistry(asge::events::EventBus &inBus)
: m_EventBus( inBus ), m_Alive( std::make_shared<char>() )
{
    RegisterFilterType<str::String>(
        []( str::String const& inValue, str::StringView inFilter ) { return inValue == inFilter; } );

    RegisterFilterType<bool>(
        []( bool const& inValue, str::StringView inFilter ) { return inFilter == ( inValue ? "true" : "false" ); },
        []( str::StringView inFilter ) { return inFilter == "true" || inFilter == "false"; } );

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
        if ( !FindFilterType( ref.m_Info->Type() ) ) continue;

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

void asge::game::quest::QuestEventRegistry::RegisterAction(str::String inName, ActionCallback inCallback)
{
    m_ActionNames.emplace( std::move(inName), m_Actions.size() );
    m_Actions.emplace_back( std::move( inCallback ) );
}

asge::game::quest::QuestEventRegistry::ActionCallback const *
asge::game::quest::QuestEventRegistry::FindAction(str::StringView inName) const noexcept
{
    return FindAction( FindActionId( inName ) );
}

asge::game::quest::QuestEventRegistry::ActionCallback const *
asge::game::quest::QuestEventRegistry::FindAction(ActionId inId) const noexcept
{
    return inId < m_Actions.size() ? &m_Actions[inId] : nullptr;
}

asge::game::quest::ActionId asge::game::quest::QuestEventRegistry::FindActionId(str::StringView inName) const noexcept
{
    auto it = m_ActionNames.find( inName );
    return it == m_ActionNames.end() ? k_InvalidIndex : it->second;
}

void asge::game::quest::QuestEventRegistry::RegisterCondition(str::String inName, ConditionCallback inCallback)
{
    m_ConditionNames.emplace( std::move(inName), m_Conditions.size() );
    m_Conditions.emplace_back( std::move( inCallback ) );
}

asge::game::quest::QuestEventRegistry::ConditionCallback const *
asge::game::quest::QuestEventRegistry::FindCondition(std::size_t inId) const noexcept
{
    return inId < m_Conditions.size() ? &m_Conditions[inId] : nullptr;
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
    if ( !fields ) return false;

    auto field = std::ranges::find_if( *fields,
        [&]( EventField const& f ) { return str::StringView( f.m_Name ) == inField; } );
    if ( field == fields->end() ) return false;

    // Register guarantees every field type has a filter type
    auto const& validate = FindFilterType( field->m_Ref.m_Info->Type() )->m_Validate;
    return !validate || validate( inValue );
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

asge::BoolResult asge::game::quest::QuestEventRegistry::ExportVocabulary( filesystem::Path const& inPath ) const
{
    using formats::xml::XMLNode;

    auto const add = []( XMLNode& inParent, str::StringView inName, str::StringView inTag ) -> XMLNode&
    {
        XMLNode& node = inParent.AddChild();
        node.SetName( inTag );
        if ( auto r = node.AddAttribute( "name", inName ); !r ) r.LogError();
        return node;
    };

    auto const sorted = []( auto const& inMap )
    {
        std::vector<str::String> names;
        for ( auto const& entry : inMap ) names.push_back( entry.first );
        std::ranges::sort( names );
        return names;
    };

    XMLNode root( "QuestVocabulary" );

    for ( auto const& name : sorted( m_Entries ) )
    {
        XMLNode& event = add( root, name, "Event" );
        for ( auto const& field : m_Entries.at( name ) ) add( event, field.m_Name, "Field" );
    }
    for ( auto const& name : sorted( m_ActionNames ) ) add( root, name, "Action" );
    for ( auto const& name : sorted( m_ConditionNames ) ) add( root, name, "Condition" );

    return root.SaveToFile( inPath );
}
