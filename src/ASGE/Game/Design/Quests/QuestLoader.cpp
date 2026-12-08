#include "QuestLoader.hpp"
#include "QuestErrors.hpp"

#include <algorithm>
#include <unordered_set>
#include <ASGE/Core/Traits.hpp>

using LoadRetType = asge::Result<asge::game::quest::QuestDef>;
using enum asge::errors::QuestError;

namespace
{

/**
 * @brief Builds a failed Loader result carrying a QuestError and a detail.
 */
LoadRetType Error( asge::errors::QuestError inE, asge::str::StringCRef inD )
{
    return LoadRetType::Err( make_error_code( inE ), inD );
}

/**
 * @brief Builds a failed BoolResult carrying a QuestError and a detail.
 */
asge::BoolResult Fail( asge::errors::QuestError inE, asge::str::StringCRef inD )
{
    return asge::BoolResult::Err( make_error_code( inE ), inD );
}

/**
 * @brief Converts attribute inXmlAttr with inHandler and stores it in outObj.*inMember.
 *
 * inHandler takes the XMLAttribute and returns a Result of the member type.
 * Returns Ok(false) when the attribute is missing (the member is untouched),
 * Ok(true) once stored, and Loader_InvalidAttributeValue when the handler
 * rejects the value.
 */
template<typename Member, typename Handler>
asge::Result<bool> LoadXmlValueIntoField(
    asge::formats::xml::XMLNode const& inNode, asge::traits::MemberClassT<Member>& outObj,
    Member inMember, asge::str::StringView inXmlAttr, Handler&& inHandler )
{
    auto const* attr = inNode.Find( inXmlAttr );
    if ( !attr ) return asge::Result<bool>::Ok( false );

    auto value = std::forward<Handler>(inHandler)(*attr);
    if ( !value )
    {
        return asge::Result<bool>::Err( make_error_code( Loader_InvalidAttributeValue ),
            inNode.Name() + "." + asge::str::String( inXmlAttr )
            + "=\"" + asge::str::String( attr->Value() ) + "\"" );
    }

    outObj.*inMember = std::move( value.Value() );
    return asge::Result<bool>::Ok( true );
}

/**
 * @brief Describes how one XML attribute loads into one member: name, converter, required, default.
 */
template<typename Member, typename Converter>
struct FieldAttribute
{
    asge::str::StringView m_AttrName;    // XML attribute name
    Member m_MemberPtr;                  // Member it loads into
    Converter m_ConverterFn;             // XMLAttribute -> Result<member type>
    bool m_Required{true};               // Missing is an error
    asge::traits::MemberTypeT<Member> m_Default; // Used when missing and optional
};

/**
 * @brief Builds a FieldAttribute, deducing the member and converter types.
 *
 * Optional fields without inDefault reset the member to `{}` when missing.
 */
template<typename Member, typename Converter>
auto MakeField(
    asge::str::StringView inNane, Member inPtr, Converter inConv,
    bool inRequired = true, asge::traits::MemberTypeT<Member> inDefault = {})
{
    return FieldAttribute<Member, Converter>{ inNane, inPtr, inConv, inRequired, inDefault };
}

/**
 * @brief Loads one FieldAttribute from inNode into outObj.
 *
 * A missing required attribute fails with Loader_RequiredAttributeNotFound;
 * a missing optional one stores m_Default. Conversion errors are passed through.
 */
template<typename Member, typename Converter>
asge::BoolResult LoadXMLAttribute(
    asge::formats::xml::XMLNode const& inNode, asge::traits::MemberClassT<Member>& outObj,
    FieldAttribute<Member, Converter> const& inField )
{
    auto result = LoadXmlValueIntoField(
        inNode, outObj, inField.m_MemberPtr, inField.m_AttrName, inField.m_ConverterFn
    );

    if ( !result ) return asge::BoolResult::Err( result.Error() );
    if ( result.Value() ) return asge::BoolResult::Ok();

    if ( inField.m_Required )
    {
        return Fail( Loader_RequiredAttributeNotFound,
            inNode.Name() + "." + asge::str::String(inField.m_AttrName) );
    }

    outObj.*inField.m_MemberPtr = inField.m_Default;
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads every FieldAttribute in order, stopping at the first failure.
 */
template<typename Obj, typename ... Fields>
asge::BoolResult LoadXMLAttributes(
    asge::formats::xml::XMLNode const& inNode, Obj& outObj, Fields const&... inFields )
{
    asge::BoolResult result = asge::BoolResult::Ok();
    ( ( result = LoadXMLAttribute( inNode, outObj, inFields ) ) && ... );
    return result;
}

// Converters: XMLAttribute -> Result<T>
auto const k_AsString = []( asge::formats::xml::XMLAttribute const& a ) {
    return asge::Result<asge::str::String>::Ok( asge::str::String( a.Value() ) );
};
auto const k_AsUInt = []( asge::formats::xml::XMLAttribute const& a ) { return a.AsUInt(); };
auto const k_AsBool = []( asge::formats::xml::XMLAttribute const& a ) { return a.AsBool(); };

/**
 * @brief Loads the <Quest> id and title, both required.
 */
asge::BoolResult LoadQuestAttributes(
    asge::formats::xml::XMLNode const& inNode, asge::game::quest::QuestDef& inQuest
) {
    using namespace asge::game::quest;
    return LoadXMLAttributes( inNode, inQuest,
        MakeField( k_AttributeId,    &QuestDef::m_Id,    k_AsString ),
        MakeField( k_AttributeTitle, &QuestDef::m_Title, k_AsString )
    );
}

/**
 * @brief Loads an <Objective> element into outObjective and checks it against the registry.
 *
 * id and type are required, count (default 1, must not be 0) and optional are
 * not; every other attribute becomes a filter. Fails if type is not a
 * registered event or a filter names a field that event does not expose.
 */
asge::BoolResult LoadObjective(
    asge::formats::xml::XMLNode const& inNode, asge::game::quest::ObjectiveDef& outObjective,
    asge::game::quest::QuestEventRegistry const& inRegistry
) {
    using namespace asge::game::quest;

    auto result = LoadXMLAttributes( inNode, outObjective,
        MakeField( k_AttributeId,       &ObjectiveDef::m_Id,       k_AsString ),
        MakeField( k_AttributeType,     &ObjectiveDef::m_Type,     k_AsString ),
        MakeField( k_AttributeCount,    &ObjectiveDef::m_Count,    k_AsUInt, false, 1u ),
        MakeField( k_AttributeOptional, &ObjectiveDef::m_Optional, k_AsBool, false )
    );
    if ( !result ) return result;

    if ( outObjective.m_Count == 0 )
        return Fail( Loader_InvalidAttributeValue, outObjective.m_Id + ".count=\"0\"" );

    auto const* fields = inRegistry.Fields( outObjective.m_Type );
    if ( !fields ) return Fail( Loader_UnknownEvent, outObjective.m_Id + ": " + outObjective.m_Type );

    for ( auto const& [ name, attr ] : inNode.Attributes() )
    {
        if ( std::ranges::contains( k_ObjectiveReserved, asge::str::StringView( name ) ) ) continue;

        bool const known = std::ranges::any_of( *fields, [&]( auto const& f ) { return f.Name() == name; } );
        if ( !known ) return Fail( Loader_UnknownEventField, outObjective.m_Type + "." + name );

        outObjective.m_Filters.emplace_back( name, asge::str::String( attr.Value() ) );
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Loads a <Stage> element and appends it to outQuest.m_Stages.
 *
 * Reads id and final, the <Description> text and every <Objective>. Fails on
 * a duplicate stage id and unknown children. next and objective id
 * uniqueness are left to Loader, once every stage exists.
 */
asge::BoolResult LoadStage(
    asge::formats::xml::XMLNode const& inNode, asge::game::quest::QuestDef& outQuest,
    asge::game::quest::QuestEventRegistry const& inRegistry
) {
    using namespace asge;
    using namespace asge::game::quest;

    StageDef stage;

    auto result = LoadXMLAttributes( inNode, stage,
        MakeField( k_AttributeId,    &StageDef::m_Name,  k_AsString ),
        MakeField( k_AttributeFinal, &StageDef::m_Final, k_AsBool, false )
    );
    if ( !result ) return result;

    if ( std::ranges::contains( outQuest.m_Stages, stage.m_Name, &StageDef::m_Name ) )
        return Fail( Loader_DuplicateId, stage.m_Name );

    for ( auto const& child : inNode )
    {
        str::StringView childName = child.Name();

        if ( childName == k_DescriptionNode )
        {
            stage.m_Description = child.Text();
        }
        else if ( childName == k_ObjectiveNode )
        {
            ObjectiveDef objective;
            if ( auto r = LoadObjective( child, objective, inRegistry ); !r ) return r;

            stage.m_Objectives.push_back( std::move( objective ) );
        }
        else
        {
            return Fail( Loader_InvalidChildName, "parent is " + inNode.Name() + " child " + child.Name() );
        }
    }

    outQuest.m_Stages.push_back( std::move( stage ) );
    return asge::BoolResult::Ok();
}

}

asge::Result<asge::game::quest::QuestDef> asge::game::quest::Loader(
    filesystem::Path const &inPath, QuestEventRegistry const &inRegistry)
{
    auto xmlResult = formats::xml::Parse( inPath );
    if ( !xmlResult ) return LoadRetType::Err( xmlResult.Error() );
    formats::xml::XMLNode const& rootNode = xmlResult.Value();

    // First we need to check the name of the rootNode which must be Quest
    if ( str::StringView(rootNode.Name()) != k_QuestRootNode )
    {
        return Error(
            Loader_InvalidXmlNodeName ,
            "expected " + str::String(k_QuestRootNode) + " got " + rootNode.Name()
        );
    }

    QuestDef quest; // Initialize the returning quest

    if ( auto r = LoadQuestAttributes( rootNode, quest ); !r )
    {
        return LoadRetType::Err( r.Error() );
    }

    // Unknown quest attributes are ignored

    for ( auto const& child : rootNode )
    {
        if ( !std::ranges::contains( k_KnownQuestChildren, str::StringView( child.Name() ) ) )
        {
            return Error(
                Loader_InvalidChildName,
                "parent is " + rootNode.Name() + " child " + child.Name()
            );
        }

        if ( auto r = LoadStage( child, quest, inRegistry ); !r )
        {
            return LoadRetType::Err( r.Error() );
        }
    }

    // Resolve next ids to stage indices now that every stage exists.
    // Stage i was loaded from child i, so the raw next is read back from the XML.
    for ( std::size_t i = 0; i < quest.m_Stages.size(); ++i )
    {
        auto const* next = rootNode.Child( i ).Value().get().Find( k_AttributeNext );
        if ( !next ) continue;

        auto it = std::ranges::find( quest.m_Stages, next->Value(), &StageDef::m_Name );
        if ( it == quest.m_Stages.end() )
        {
            return Error( Loader_UnknownStage,
                quest.m_Stages[i].m_Name + " -> " + str::String( next->Value() ) );
        }

        quest.m_Stages[i].m_Next = static_cast<std::uint32_t>( it - quest.m_Stages.begin() );
    }

    // Objective ids are unique across the whole quest
    std::unordered_set<str::String> objectiveIds;
    for ( StageDef const& stage : quest.m_Stages )
    {
        for ( ObjectiveDef const& objective : stage.m_Objectives )
        {
            if ( !objectiveIds.insert( objective.m_Id ).second ) 
                return Error( Loader_DuplicateId, objective.m_Id );
        }
    }

    if ( std::ranges::none_of( quest.m_Stages, &StageDef::m_Final ) )
    {
        return Error( Loader_NoFinalStage, quest.m_Id );
    }

    quest.m_Stages.front().m_Initial = true;
    return LoadRetType::Ok( std::move(quest) );
}
