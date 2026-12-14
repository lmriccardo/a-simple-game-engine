#include "QuestLoader.hpp"
#include "QuestErrors.hpp"

#include <algorithm>
#include <unordered_set>
#include <ASGE/Core/Traits.hpp>

using enum asge::errors::QuestError;

namespace
{

inline constexpr asge::str::StringView k_QuestRootNode   = "Quest";
inline constexpr asge::str::StringView k_StageNode       = "Stage";
inline constexpr asge::str::StringView k_ObjectiveNode   = "Objective";
inline constexpr asge::str::StringView k_DescriptionNode = "Description";
inline constexpr asge::str::StringView k_FlagSetNode     = "Flags";
inline constexpr asge::str::StringView k_FlagNode        = "Flag";
inline constexpr asge::str::StringView k_QuestSetNode    = "QuestSet";
inline constexpr asge::str::StringView k_OnEnterNode     = "OnEnter";
inline constexpr asge::str::StringView k_SetFlagNode     = "SetFlag";
inline constexpr asge::str::StringView k_ActionNode      = "Action";

inline constexpr asge::str::StringView k_AttributeId       = "id";
inline constexpr asge::str::StringView k_AttributeTitle    = "title";
inline constexpr asge::str::StringView k_AttributeType     = "type";
inline constexpr asge::str::StringView k_AttributeCount    = "count";
inline constexpr asge::str::StringView k_AttributeOptional = "optional";
inline constexpr asge::str::StringView k_AttributeNext     = "next";
inline constexpr asge::str::StringView k_AttributeFinal    = "final";
inline constexpr asge::str::StringView k_AttributeInitial  = "initial";
inline constexpr asge::str::StringView k_AttributeName     = "name";
inline constexpr asge::str::StringView k_AttributeValue    = "value";

inline constexpr std::array<asge::str::StringView, 1> k_KnownQuestChildren = { k_StageNode };
inline constexpr std::array<asge::str::StringView, 2> k_KnownQuestSetChildren = { k_QuestRootNode, k_FlagSetNode };
inline constexpr std::array<asge::str::StringView, 2> k_KnownOnEnterChildre = { k_SetFlagNode, k_ActionNode };

// Objective attributes that are not filters
inline constexpr std::array<asge::str::StringView, 4> k_ObjectiveReserved = {
    k_AttributeId, k_AttributeType, k_AttributeCount, k_AttributeOptional
};

/**
 * @brief Builds a failed BoolResult carrying a QuestError and a detail.
 */
asge::BoolResult Fail( asge::errors::QuestError inE, asge::str::StringCRef inD )
{
    return asge::BoolResult::Err( make_error_code( inE ), inD );
}

asge::BoolResult Fail( asge::errors::_internal::ErrorInfo const& inErrInfo )
{
    return asge::BoolResult::Err( inErrInfo );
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
 * registered event, a filter names a field that event does not expose, or
 * the field's filter type rejects the filter text.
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

        auto field = std::ranges::find( *fields, name, &asge::reflect::FieldInfo::Name );
        if ( field == fields->end() ) return Fail( Loader_UnknownEventField, outObjective.m_Type + "." + name );

        // Register guarantees every field type has a filter type
        auto const& validate = inRegistry.FindFilterType( field->Type() )->m_Validate;
        if ( validate && !validate( attr.Value() ) )
        {
            return Fail( Loader_InvalidFilterValue,
                outObjective.m_Id + "." + name + "=\"" + asge::str::String( attr.Value() ) + "\"" );
        }

        outObjective.m_Filters.emplace_back( name, asge::str::String( attr.Value() ) );
    }

    return asge::BoolResult::Ok();
}

// ─── Stage loading and validation ────────────────────────────────────────────

using namespace asge::game::quest;
using asge::formats::xml::XMLNode;

asge::BoolResult LoadStageOnEnter( 
    XMLNode const& inNode, StageDef& inStage, QuestSet const& inQuestSet, 
    QuestEventRegistry const& inRegistry )
{
    for ( auto const& child : inNode )
    {
        asge::str::StringView childName = child.Name();

        if ( !std::ranges::contains( k_KnownOnEnterChildre, childName ) )
            return Fail( Loader_InvalidChildName, "parent is " + inNode.Name() + " child " + child.Name() );

        if ( childName == k_SetFlagNode )
        {
            FlagChange change;

            if ( auto r = LoadXMLAttributes( child, change,
                MakeField( k_AttributeName,  &FlagChange::m_Name,  k_AsString ),
                MakeField( k_AttributeValue, &FlagChange::m_Value, k_AsBool, true)
            ); !r ) return r;

            change.m_Id = inQuestSet.m_Flags.Find( change.m_Name );
            if ( change.m_Id == k_InvalidFlag )
                return Fail( Loader_InvalidFlagName, change.m_Name );

            inStage.m_OnEnter.emplace_back( std::move( change ) );
            continue;
        }
        
        if ( childName == k_ActionNode )
        {
            auto nResult = child[k_AttributeName];
            if ( !nResult ) return Fail( nResult.Error() );

            asge::str::StringView actionName = nResult.Value().get().Value();
            Action action { .m_Action = inRegistry.FindActionId( actionName ) };
            if ( action.m_Action == k_InvalidIndex )
                return Fail( Loader_InvalidActionName, asge::str::String(actionName) );
            
            inStage.m_OnEnter.emplace_back( std::move(action) );
            continue;
        }
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Loads a <Stage> element and appends it to outQuest.m_Stages.
 *
 * Reads id, initial and final, the <Description> text and every <Objective>.
 * Fails on a duplicate stage id and unknown children. Everything that needs
 * the other stages (next, objective ids, stage rules) is left to ValidateQuest.
 */
asge::BoolResult LoadStage( XMLNode const&              inNode, 
                            QuestDef&                   outQuest, 
                            QuestSet const&             inQuestSet, 
                            QuestLoaderContext const&   inCtx
) {
    StageDef stage;

    if ( auto result = LoadXMLAttributes( inNode, stage,
        MakeField( k_AttributeId,      &StageDef::m_Name,    k_AsString ),
        MakeField( k_AttributeInitial, &StageDef::m_Initial, k_AsBool, false ),
        MakeField( k_AttributeFinal,   &StageDef::m_Final,   k_AsBool, false )
    ); !result ) return result;

    if ( std::ranges::contains( outQuest.m_Stages, stage.m_Name, &StageDef::m_Name ) )
        return Fail( Loader_DuplicateId, stage.m_Name );

    for ( XMLNode const& child : inNode )
    {
        asge::str::StringView childName = child.Name();

        if ( childName == k_DescriptionNode ) stage.m_Description = child.Text();
        else if ( childName == k_ObjectiveNode )
        {
            ObjectiveDef objective;
            if ( auto r = LoadObjective( child, objective, inCtx.m_Registry ); !r ) return r;
            stage.m_Objectives.push_back( std::move( objective ) );
        }
        else if ( childName == k_OnEnterNode )
        {
            if ( auto r = LoadStageOnEnter( child, stage, inQuestSet, inCtx.m_Registry ); !r )
                return r;
        }
        else
        {
            return Fail( Loader_InvalidChildName, "parent is " + inNode.Name() + " child " + child.Name() );
        }
    }

    outQuest.m_Stages.push_back( std::move( stage ) );
    return asge::BoolResult::Ok();
}

/**
 * @brief Resolves every stage's next id to its index in ioQuest.m_Stages.
 *
 * Stage i was loaded from child i of inRoot, so the raw next id is read back
 * from the XML. Fails with Loader_UnknownStage when no stage has that id.
 */
asge::BoolResult ResolveNextStages( XMLNode const& inRoot, QuestDef& ioQuest )
{
    auto& stages = ioQuest.m_Stages;

    for ( std::size_t i = 0; i < stages.size(); ++i )
    {
        auto const* next = inRoot.Child( i ).Value().get().Find( k_AttributeNext );
        if ( !next ) continue;

        auto it = std::ranges::find( stages, next->Value(), &StageDef::m_Name );
        if ( it == stages.end() )
            return Fail( Loader_UnknownStage, stages[i].m_Name + " -> " + asge::str::String( next->Value() ) );

        stages[i].m_Next = static_cast<std::uint32_t>( it - stages.begin() );
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Fails with Loader_DuplicateId if two objectives of the quest share an id.
 */
asge::BoolResult CheckUniqueObjectiveIds( QuestDef const& inQuest )
{
    std::unordered_set<asge::str::String> ids;

    for ( StageDef const& stage : inQuest.m_Stages )
    {
        for ( ObjectiveDef const& objective : stage.m_Objectives )
        {
            if ( !ids.insert( objective.m_Id ).second ) return Fail( Loader_DuplicateId, objective.m_Id );
        }
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Checks that the quest has at least one final stage and exactly one initial stage.
 */
asge::BoolResult CheckStageCounts( QuestDef const& inQuest )
{
    if ( std::ranges::none_of( inQuest.m_Stages, &StageDef::m_Final ) )
        return Fail( Loader_NoFinalStage, inQuest.m_Id );

    auto const initialCount = std::ranges::count_if( inQuest.m_Stages, &StageDef::m_Initial );
    if ( initialCount == 0 ) return Fail( Loader_NoInitialStage, inQuest.m_Id );
    if ( initialCount > 1 )  return Fail( Loader_MultipleInitialStages, inQuest.m_Id );

    return asge::BoolResult::Ok();
}

/**
 * @brief Checks the rules a single stage must follow on its own.
 *
 * A final stage ends the quest: it has no next, no objectives and is not
 * initial. Any other stage must lead somewhere (a next) and have at least
 * one non-optional objective, or it would complete as soon as it starts.
 */
asge::BoolResult CheckStageShape( StageDef const& inStage )
{
    bool const hasNext = inStage.m_Next != k_NullStageNext;

    if ( inStage.m_Final )
    {
        if ( inStage.m_Initial )                return Fail( Loader_InitialStageIsFinal,     inStage.m_Name );
        if ( hasNext )                          return Fail( Loader_FinalStageHasNext,       inStage.m_Name );
        if ( !inStage.m_Objectives.empty() )    return Fail( Loader_FinalStageHasObjectives, inStage.m_Name );

        return asge::BoolResult::Ok();
    }

    if ( !hasNext ) return Fail( Loader_StageHasNoNext, inStage.m_Name );

    bool const hasRequired = std::ranges::any_of( inStage.m_Objectives,
        []( ObjectiveDef const& o ) { return !o.m_Optional; } );
    if ( !hasRequired ) return Fail( Loader_StageHasNoRequiredObjectives, inStage.m_Name );

    return asge::BoolResult::Ok();
}

/**
 * @brief Follows next from the initial stage and fails with Loader_StageCycle on a revisit.
 *
 * Expects CheckStageCounts and CheckStageShape to have passed: there is one
 * initial stage and every non-final stage has a next, so the walk either
 * reaches a final stage or loops.
 */
asge::BoolResult CheckNoCycle( QuestDef const& inQuest )
{
    auto const& stages = inQuest.m_Stages;
    std::vector<bool> visited( stages.size(), false );

    auto current = static_cast<std::size_t>(
        std::ranges::find_if( stages, &StageDef::m_Initial ) - stages.begin() );

    while ( !stages[current].m_Final )
    {
        if ( visited[current] ) return Fail( Loader_StageCycle, stages[current].m_Name );

        visited[current] = true;
        current = stages[current].m_Next;
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Runs every check that needs the whole quest, in order, stopping at the first failure.
 */
asge::BoolResult ValidateQuest( XMLNode const& inRoot, QuestDef& ioQuest )
{
    if ( auto r = ResolveNextStages( inRoot, ioQuest ); !r ) return r;
    if ( auto r = CheckUniqueObjectiveIds( ioQuest );   !r ) return r;
    if ( auto r = CheckStageCounts( ioQuest );          !r ) return r;

    for ( StageDef const& stage : ioQuest.m_Stages )
    {
        if ( auto r = CheckStageShape( stage ); !r ) return r;
    }

    return CheckNoCycle( ioQuest );
}

}

asge::BoolResult asge::game::quest::QuestLoader(
    filesystem::Path const &inPath, QuestLoaderContext const& inCtx,
    QuestSet const& inQuestSet, QuestDef& outQuest )
{
    auto xmlResult = formats::xml::Parse( inPath );
    if ( !xmlResult ) return BoolResult::Err( xmlResult.Error() );
    formats::xml::XMLNode const& rootNode = xmlResult.Value();

    if ( str::StringView( rootNode.Name() ) != k_QuestRootNode )
    {
        return Fail( Loader_InvalidXmlNodeName,
            "expected " + str::String( k_QuestRootNode ) + " got " + rootNode.Name() );
    }

    if ( auto r = LoadQuestAttributes( rootNode, outQuest ); !r ) return r;

    // Check that the quest name has been registered by the quest set
    if ( inQuestSet.GetQuestByName( outQuest.m_Id ) == nullptr )
        return Fail( Loader_InvalidQuestName, outQuest.m_Id );

    // Unknown quest attributes are ignored
    for ( auto const& child : rootNode )
    {
        if ( !std::ranges::contains( k_KnownQuestChildren, str::StringView( child.Name() ) ) )
        {
            return Fail( Loader_InvalidChildName, "parent is " + rootNode.Name() + " child " + child.Name() );
        }

        if ( auto r = LoadStage( child, outQuest, inQuestSet, inCtx ); !r ) return r;
    }

    return ValidateQuest( rootNode, outQuest );
}

namespace
{

using enum asge::errors::QuestError;

asge::BoolResult LoadFlags( asge::formats::xml::XMLNode const& inNode, asge::game::quest::QuestSet& outSet )
{
    for ( auto const& child : inNode )
    {
        if ( child.Name() != k_FlagNode )
            return Fail( Loader_InvalidChildName, "Child " + child.Name() + " invalid for parent Flags" );

        auto aResult = child["name"];
        if ( !aResult ) return asge::BoolResult::Err( aResult.Error() );

        asge::str::String fName = asge::str::String( aResult.Value().get().Value() );
        if ( auto r = outSet.m_Flags.Declare( fName ); r == k_InvalidFlag )
            return Fail( Loader_DuplicateId, "flag " + fName );
    }

    return asge::BoolResult::Ok();
}

asge::BoolResult LoadSingleQuest(   asge::formats::xml::XMLNode const&              inNode, 
                                    asge::game::quest::QuestLoaderContext const&    inCtx,
                                    asge::game::quest::QuestSet const&              inSet,
                                    asge::game::quest::QuestDef&                    outQuest )
{
    // We need to check that the node has two attributes name and path
    auto nResult = inNode["name"];
    auto pResult = inNode["path"];

    if ( ! ( nResult && pResult ) )
        return static_cast<bool>( nResult ) ? Fail( pResult.Error() ) : Fail( nResult.Error() );

    // Resolve the path of the XML quest file
    auto pathResolutionResult = inCtx.m_Vfs.Resolve( pResult.Value().get().Value() );
    if ( !pathResolutionResult ) return Fail( pathResolutionResult.Error() );

    // Load the XML single quest file
    if ( auto r = asge::game::quest::QuestLoader( pathResolutionResult.Value(), inCtx, inSet, outQuest ); !r )
        return r;

    // The quest file must declare the name the set gave it
    if ( outQuest.m_Id != nResult.Value().get().Value() )
        return Fail( Loader_InvalidQuestName, outQuest.m_Id );

    return asge::BoolResult::Ok();
}

}

asge::Result<QuestSet> asge::game::quest::QuestSetLoader(str::String const &inPath, QuestLoaderContext &inCtx)
{
    filesystem::Path xmlPath;
    if ( auto r = inCtx.m_Vfs.Resolve( inPath ); !r )
        return Result<QuestSet>::Err( r.Error() );
    else {
        xmlPath = r.Value();
    }

    auto xmlResult = formats::xml::Parse( xmlPath );
    if ( !xmlResult ) return Result<QuestSet>::Err( xmlResult.Error() );
    auto const& xmlRoot = xmlResult.Value();

    // The XML node must be named QuestSet
    if ( xmlRoot.Name() != k_QuestSetNode )
        return Result<QuestSet>::Err( make_error_code( Loader_InvalidXmlNodeName ), xmlRoot.Name() );

    QuestSet result;

    bool flagDefined{ false };
    std::vector<formats::xml::XMLNode const*> questNodes{};

    for ( auto const& child : xmlRoot )
    {
        if ( !std::ranges::contains( k_KnownQuestSetChildren, str::StringView( child.Name() ) ) )
        {
            return Result<QuestSet>::Err( make_error_code(Loader_InvalidChildName), 
                "parent is " + xmlRoot.Name() + " child " + child.Name() );
        }

        if ( child.Name() == k_FlagSetNode )
        {
            if ( flagDefined ) 
                return Result<QuestSet>::Err( make_error_code(Loader_MultipleFlagsetDefined) );

            if ( auto r = LoadFlags( child, result ); !r )
                return Result<QuestSet>::Err( r.Error() );
        
            flagDefined = true;
            continue;
        }

        if ( child.Name() == k_QuestRootNode )
        {
            // We first need to load all quest ids so that they can be used after
            auto nResult = child["name"];
            if ( !nResult ) return Result<QuestSet>::Err( nResult.Error() );
            str::String questName = str::String( nResult.Value().get().Value() );
            if ( !result.m_QuestLookup.try_emplace( questName, result.m_Quests.size() ).second )
                return Result<QuestSet>::Err( make_error_code(Loader_DuplicateId), "quest " + questName );

            // The slot LoadSingleQuest fills in place
            result.m_Quests.emplace_back();
            questNodes.push_back( &child );
        }
    }

    for ( std::size_t ii = 0; ii < questNodes.size(); ++ii )
    {
        if ( auto r = LoadSingleQuest( *questNodes[ii], inCtx, result, result.m_Quests[ii] ); !r )
            return Result<QuestSet>::Err( r.Error() );
    }

    return Result<QuestSet>::Ok( std::move(result) );
}
