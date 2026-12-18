#include "QuestLoader.hpp"
#include "QuestErrors.hpp"

#include <algorithm>
#include <span>
#include <unordered_set>
#include <ASGE/Core/Traits.hpp>

using enum asge::errors::QuestError;

namespace
{

inline constexpr asge::str::StringView k_QuestRootNode   = "Quest";
inline constexpr asge::str::StringView k_StageNode       = "Stage";
inline constexpr asge::str::StringView k_PrerequisitesNode  = "Prerequisites";
inline constexpr asge::str::StringView k_ExcludesNode       = "Excludes";
inline constexpr asge::str::StringView k_FailIfNode         = "FailIf";
inline constexpr asge::str::StringView k_EventNode          = "Event";
inline constexpr asge::str::StringView k_ObjectiveNode   = "Objective";
inline constexpr asge::str::StringView k_DescriptionNode = "Description";
inline constexpr asge::str::StringView k_FlagSetNode     = "Flags";
inline constexpr asge::str::StringView k_FlagNode        = "Flag";
inline constexpr asge::str::StringView k_QuestSetNode    = "QuestSet";
inline constexpr asge::str::StringView k_OnEnterNode     = "OnEnter";
inline constexpr asge::str::StringView k_SetFlagNode     = "SetFlag";
inline constexpr asge::str::StringView k_ActionNode      = "Action";
inline constexpr asge::str::StringView k_ConditionNode   = "Condition";
inline constexpr asge::str::StringView k_TransitionNode     = "Transition";
inline constexpr asge::str::StringView k_NotNode            = "Not";
inline constexpr asge::str::StringView k_AllOfNode          = "AllOf";
inline constexpr asge::str::StringView k_AnyOfNode          = "AnyOf";
inline constexpr asge::str::StringView k_QuestCompletedNode = "QuestCompleted";
inline constexpr asge::str::StringView k_QuestStatusNode    = "QuestStatus";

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
inline constexpr asge::str::StringView k_AttributePath     = "path";
inline constexpr asge::str::StringView k_AttributeGoto     = "goto";
inline constexpr asge::str::StringView k_AttributeQuest    = "quest";
inline constexpr asge::str::StringView k_AttributeIs       = "is";

// Objective attributes that are not filters
inline constexpr std::array<asge::str::StringView, 4> k_ObjectiveReserved = {
    k_AttributeId, k_AttributeType, k_AttributeCount, k_AttributeOptional
};

// FailIf event attributes that are not filters
inline constexpr std::array<asge::str::StringView, 1> k_EventReserved = { k_AttributeType };

/**
 * @brief Builds a failed BoolResult carrying a QuestError and a detail.
 */
asge::BoolResult Fail( asge::errors::QuestError inE, asge::str::StringCRef inD )
{
    return asge::BoolResult::Err( make_error_code( inE ), inD );
}

/**
 * @brief Builds a failed BoolResult from another error.
 */
asge::BoolResult Fail( asge::errors::_internal::ErrorInfo const& inErrInfo )
{
    return asge::BoolResult::Err( inErrInfo );
}

/**
 * @brief Converts an XML attribute into outObj.*inMember.
 *
 * Ok(false) if the attribute is missing, Ok(true) once stored.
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
 * @brief Checks the event type and loads every non-reserved attribute as a filter.
 */
asge::BoolResult LoadFilters(
    asge::formats::xml::XMLNode const& inNode, asge::game::quest::ObjectiveDef& ioObjective,
    std::span<asge::str::StringView const> inReserved,
    asge::game::quest::QuestCatalog const& inRegistry
) {
    if ( !inRegistry.HasEvent( ioObjective.m_Type ) )
        return Fail( Loader_UnknownEvent, ioObjective.m_Id + ": " + ioObjective.m_Type );

    for ( auto const& [ name, attr ] : inNode.Attributes() )
    {
        if ( std::ranges::contains( inReserved, asge::str::StringView( name ) ) ) continue;

        if ( !inRegistry.HasEventField( ioObjective.m_Type, name ) )
            return Fail( Loader_UnknownEventField, ioObjective.m_Type + "." + name );

        if ( !inRegistry.IsValidFilter( ioObjective.m_Type, name, attr.Value() ) )
        {
            return Fail( Loader_InvalidFilterValue,
                ioObjective.m_Id + "." + name + "=\"" + asge::str::String( attr.Value() ) + "\"" );
        }

        ioObjective.m_Filters.emplace_back( name, asge::str::String( attr.Value() ) );
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Loads an objective and checks it against the registry.
 */
asge::BoolResult LoadObjective(
    asge::formats::xml::XMLNode const& inNode, asge::game::quest::ObjectiveDef& outObjective,
    asge::game::quest::QuestCatalog const& inRegistry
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

    return LoadFilters( inNode, outObjective, k_ObjectiveReserved, inRegistry );
}

// ─── Small helpers ───────────────────────────────────────────────────────────

using namespace asge::game::quest;
using asge::formats::xml::XMLNode;
using asge::str::String;
using asge::str::StringView;

/**
 * @brief What conditions, OnEnter steps and transitions are resolved against.
 */
struct StageScope
{
    QuestSet const&             m_Set;        // Flags and quest names
    QuestCatalog const&      m_Registry;   // Events, actions and conditions
    std::vector<String> const&  m_StageNames; // Stage ids of the quest, by index
};

/**
 * @brief The value of an attribute that must be present.
 */
asge::Result<StringView> Require( XMLNode const& inNode, StringView inName )
{
    if ( auto const* attr = inNode.Find( inName ) ) return asge::Result<StringView>::Ok( attr->Value() );

    return asge::Result<StringView>::Err(
        make_error_code( Loader_RequiredAttributeNotFound ), inNode.Name() + "." + String( inName ) );
}

/**
 * @brief Fails because inChild is not allowed under inParent.
 */
asge::BoolResult InvalidChild( XMLNode const& inParent, XMLNode const& inChild )
{
    return Fail( Loader_InvalidChildName, "parent is " + inParent.Name() + " child " + inChild.Name() );
}

// ─── Conditions ──────────────────────────────────────────────────────────────

asge::BoolResult LoadCondition( XMLNode const& inNode, ConditionDef& outCondition, StageScope const& inScope );

/**
 * @brief Loads every child of inNode as a condition; there must be at least one.
 */
asge::BoolResult LoadConditions(
    XMLNode const& inNode, std::vector<ConditionDef>& outConditions, StageScope const& inScope )
{
    for ( XMLNode const& child : inNode )
    {
        ConditionDef condition;
        if ( auto r = LoadCondition( child, condition, inScope ); !r ) return r;
        outConditions.push_back( std::move( condition ) );
    }

    if ( outConditions.empty() ) return Fail( Loader_InvalidConditionGroup, inNode.Name() + " is empty" );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads a Not: its single condition, negated.
 */
asge::BoolResult LoadNot( XMLNode const& inNode, ConditionDef& outCondition, StageScope const& inScope )
{
    std::vector<ConditionDef> inner;
    if ( auto r = LoadConditions( inNode, inner, inScope ); !r ) return r;
    if ( inner.size() != 1 ) return Fail( Loader_InvalidConditionGroup, "Not takes one condition" );

    outCondition = std::move( inner.front() );
    outCondition.m_Negated = !outCondition.m_Negated;
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads an AllOf or AnyOf.
 */
asge::BoolResult LoadGroup(
    XMLNode const& inNode, GroupType inType, ConditionDef& outCondition, StageScope const& inScope )
{
    ConditionGroupDef group{ .m_Type = inType };
    if ( auto r = LoadConditions( inNode, group.m_Children, inScope ); !r ) return r;

    outCondition.m_Condition = std::move( group );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads a Flag condition.
 */
asge::BoolResult LoadFlagCondition( XMLNode const& inNode, ConditionDef& outCondition, StageScope const& inScope )
{
    auto const name = Require( inNode, k_AttributeName );
    if ( !name ) return Fail( name.Error() );

    FlagSetDef flag{ .m_Flag = inScope.m_Set.m_Flags.Find( name.Value() ) };
    if ( flag.m_Flag == k_InvalidFlag ) return Fail( Loader_InvalidFlagName, String( name.Value() ) );

    if ( auto r = LoadXMLAttributes( inNode, flag,
        MakeField( k_AttributeValue, &FlagSetDef::m_Value, k_AsBool, false, true )
    ); !r ) return r;

    outCondition.m_Condition = flag;
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads QuestCompleted, or QuestStatus, which also names the status.
 */
asge::BoolResult LoadQuestCondition( XMLNode const& inNode, ConditionDef& outCondition, StageScope const& inScope )
{
    auto const quest = Require( inNode, k_AttributeQuest );
    if ( !quest ) return Fail( quest.Error() );

    auto const it = inScope.m_Set.m_QuestLookup.find( quest.Value() );
    if ( it == inScope.m_Set.m_QuestLookup.end() )
        return Fail( Loader_InvalidQuestName, String( quest.Value() ) );

    QuestStatusDef status{ .m_QuestIndex = it->second };

    if ( StringView( inNode.Name() ) == k_QuestStatusNode )
    {
        auto const is = Require( inNode, k_AttributeIs );
        if ( !is ) return Fail( is.Error() );

        auto const state = StateFromName( is.Value() );
        if ( !state ) return Fail( Loader_InvalidAttributeValue, "is=\"" + String( is.Value() ) + "\"" );
        status.m_Status = *state;
    }

    outCondition.m_Condition = status;
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads a Condition answered by the game.
 */
asge::BoolResult LoadGameCondition( XMLNode const& inNode, ConditionDef& outCondition, StageScope const& inScope )
{
    auto const name = Require( inNode, k_AttributeName );
    if ( !name ) return Fail( name.Error() );

    GameConditionDef condition{ .m_Condition = inScope.m_Registry.FindConditionId( name.Value() ) };
    if ( condition.m_Condition == k_InvalidIndex )
        return Fail( Loader_UnknownCondition, String( name.Value() ) );

    // Every other attribute is an argument of the callback
    for ( auto const& [ key, attr ] : inNode.Attributes() )
    {
        if ( StringView( key ) == k_AttributeName ) continue;
        if ( !inScope.m_Registry.IsValidConditionArg( condition.m_Condition, key, attr.Value() ) )
            return Fail( Loader_InvalidArgument, String( name.Value() ) + "." + String( key ) );
        condition.m_Args.emplace_back( key, String( attr.Value() ) );
    }

    outCondition.m_Condition = std::move( condition );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads one condition element.
 */
asge::BoolResult LoadCondition( XMLNode const& inNode, ConditionDef& outCondition, StageScope const& inScope )
{
    StringView const name = inNode.Name();

    if ( name == k_NotNode )        return LoadNot( inNode, outCondition, inScope );
    if ( name == k_AllOfNode )      return LoadGroup( inNode, GroupType::All, outCondition, inScope );
    if ( name == k_AnyOfNode )      return LoadGroup( inNode, GroupType::Any, outCondition, inScope );
    if ( name == k_FlagNode )       return LoadFlagCondition( inNode, outCondition, inScope );
    if ( name == k_ConditionNode )  return LoadGameCondition( inNode, outCondition, inScope );
    if ( name == k_QuestCompletedNode || name == k_QuestStatusNode )
        return LoadQuestCondition( inNode, outCondition, inScope );

    return Fail( Loader_InvalidChildName, "unknown condition " + inNode.Name() );
}

// ─── OnEnter ─────────────────────────────────────────────────────────────────

/**
 * @brief Loads a SetFlag step into ioStage.
 */
asge::BoolResult LoadSetFlag( XMLNode const& inNode, StageDef& ioStage, StageScope const& inScope )
{
    FlagChange change;
    if ( auto r = LoadXMLAttributes( inNode, change,
        MakeField( k_AttributeName,  &FlagChange::m_Name,  k_AsString ),
        MakeField( k_AttributeValue, &FlagChange::m_Value, k_AsBool )
    ); !r ) return r;

    change.m_Id = inScope.m_Set.m_Flags.Find( change.m_Name );
    if ( change.m_Id == k_InvalidFlag ) return Fail( Loader_InvalidFlagName, change.m_Name );

    ioStage.m_OnEnter.emplace_back( std::move( change ) );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads an Action step into ioStage.
 */
asge::BoolResult LoadAction( XMLNode const& inNode, StageDef& ioStage, StageScope const& inScope )
{
    auto const name = Require( inNode, k_AttributeName );
    if ( !name ) return Fail( name.Error() );

    ActionStep action{ .m_Action = inScope.m_Registry.FindActionId( name.Value() ) };
    if ( action.m_Action == k_InvalidIndex ) return Fail( Loader_InvalidActionName, String( name.Value() ) );

    for ( auto const& [ key, attr ] : inNode.Attributes() )
    {
        if ( StringView( key ) == k_AttributeName ) continue;
        if ( !inScope.m_Registry.IsValidActionArg( action.m_Action, key, attr.Value() ) )
            return Fail( Loader_InvalidArgument, String( name.Value() ) + "." + String( key ) );
        action.m_Args.emplace_back( key, String( attr.Value() ) );
    }

    ioStage.m_OnEnter.emplace_back( std::move( action ) );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads every OnEnter step into ioStage.
 */
asge::BoolResult LoadOnEnter( XMLNode const& inNode, StageDef& ioStage, StageScope const& inScope )
{
    for ( XMLNode const& child : inNode )
    {
        StringView const name = child.Name();

        auto result = name == k_SetFlagNode ? LoadSetFlag( child, ioStage, inScope )
                    : name == k_ActionNode  ? LoadAction( child, ioStage, inScope )
                                            : InvalidChild( inNode, child );
        if ( !result ) return result;
    }

    return asge::BoolResult::Ok();
}

// ─── Stages ──────────────────────────────────────────────────────────────────

/**
 * @brief Turns the stage id inName into its index; inFrom is the referring stage.
 */
asge::BoolResult ResolveStage(
    StageScope const& inScope, StringView inName, String const& inFrom, StageId& outId )
{
    auto it = std::ranges::find( inScope.m_StageNames, inName );
    if ( it == inScope.m_StageNames.end() )
        return Fail( Loader_UnknownStage, inFrom + " -> " + String( inName ) );

    outId = static_cast<StageId>( it - inScope.m_StageNames.begin() );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads a Transition into ioStage.
 */
asge::BoolResult LoadTransition( XMLNode const& inNode, StageDef& ioStage, StageScope const& inScope )
{
    auto const target = Require( inNode, k_AttributeGoto );
    if ( !target ) return Fail( target.Error() );

    TransitionDef transition;
    if ( auto r = ResolveStage( inScope, target.Value(), ioStage.m_Name, transition.m_Target ); !r ) return r;
    if ( auto r = LoadConditions( inNode, transition.m_Conditions, inScope ); !r ) return r;

    ioStage.m_Transitions.push_back( std::move( transition ) );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads one child element of a stage.
 */
asge::BoolResult LoadStageChild( XMLNode const& inStage, XMLNode const& inChild,
                                 StageDef& ioStage, StageScope const& inScope )
{
    StringView const name = inChild.Name();

    if ( name == k_OnEnterNode )    return LoadOnEnter( inChild, ioStage, inScope );
    if ( name == k_TransitionNode ) return LoadTransition( inChild, ioStage, inScope );

    if ( name == k_DescriptionNode )
    {
        ioStage.m_Description = inChild.Text();
        return asge::BoolResult::Ok();
    }

    if ( name == k_ObjectiveNode )
    {
        ObjectiveDef objective;
        if ( auto r = LoadObjective( inChild, objective, inScope.m_Registry ); !r ) return r;
        ioStage.m_Objectives.push_back( std::move( objective ) );
        return asge::BoolResult::Ok();
    }

    return InvalidChild( inStage, inChild );
}

/**
 * @brief Loads a stage and appends it to outQuest.
 */
asge::BoolResult LoadStage( XMLNode const& inNode, QuestDef& outQuest, StageScope const& inScope )
{
    StageDef stage;

    if ( auto r = LoadXMLAttributes( inNode, stage,
        MakeField( k_AttributeId,      &StageDef::m_Name,    k_AsString ),
        MakeField( k_AttributeInitial, &StageDef::m_Initial, k_AsBool, false ),
        MakeField( k_AttributeFinal,   &StageDef::m_Final,   k_AsBool, false )
    ); !r ) return r;

    if ( std::ranges::contains( outQuest.m_Stages, stage.m_Name, &StageDef::m_Name ) )
        return Fail( Loader_DuplicateId, stage.m_Name );

    if ( auto const* next = inNode.Find( k_AttributeNext ) )
    {
        if ( auto r = ResolveStage( inScope, next->Value(), stage.m_Name, stage.m_Next ); !r ) return r;
    }

    for ( XMLNode const& child : inNode )
    {
        if ( auto r = LoadStageChild( inNode, child, stage, inScope ); !r ) return r;
    }

    outQuest.m_Stages.push_back( std::move( stage ) );
    return asge::BoolResult::Ok();
}

// ─── Quest children ──────────────────────────────────────────────────────────

/**
 * @brief Loads an Excludes element: another quest of the set.
 */
asge::BoolResult LoadExcludes( XMLNode const& inNode, QuestDef& ioQuest, StageScope const& inScope )
{
    auto const quest = Require( inNode, k_AttributeQuest );
    if ( !quest ) return Fail( quest.Error() );

    auto const it = inScope.m_Set.m_QuestLookup.find( quest.Value() );
    if ( it == inScope.m_Set.m_QuestLookup.end() || quest.Value() == ioQuest.m_Id )
        return Fail( Loader_InvalidQuestName, String( quest.Value() ) );

    ioQuest.m_Excludes.push_back( it->second );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads the Event elements of a FailIf block; there must be at least one.
 */
asge::BoolResult LoadFailIf( XMLNode const& inNode, QuestDef& ioQuest, StageScope const& inScope )
{
    for ( XMLNode const& child : inNode )
    {
        if ( StringView( child.Name() ) != k_EventNode ) return InvalidChild( inNode, child );

        auto const type = Require( child, k_AttributeType );
        if ( !type ) return Fail( type.Error() );

        // The id only labels errors
        ObjectiveDef event{ .m_Id = String( k_FailIfNode ), .m_Type = String( type.Value() ) };
        if ( auto r = LoadFilters( child, event, k_EventReserved, inScope.m_Registry ); !r ) return r;
        ioQuest.m_FailIf.push_back( std::move( event ) );
    }

    if ( ioQuest.m_FailIf.empty() ) return Fail( Loader_InvalidConditionGroup, "FailIf is empty" );
    return asge::BoolResult::Ok();
}

/**
 * @brief Loads one child element of a quest.
 */
asge::BoolResult LoadQuestChild(
    XMLNode const& inRoot, XMLNode const& inChild, QuestDef& ioQuest, StageScope const& inScope )
{
    StringView const name = inChild.Name();

    if ( name == k_StageNode )    return LoadStage( inChild, ioQuest, inScope );
    if ( name == k_ExcludesNode ) return LoadExcludes( inChild, ioQuest, inScope );

    // A loaded block is never empty, so these catch a second one
    if ( name == k_PrerequisitesNode && ioQuest.m_Prerequisites.empty() )
        return LoadConditions( inChild, ioQuest.m_Prerequisites, inScope );
    if ( name == k_FailIfNode && ioQuest.m_FailIf.empty() )
        return LoadFailIf( inChild, ioQuest, inScope );

    return InvalidChild( inRoot, inChild );
}

// ─── Whole quest checks ──────────────────────────────────────────────────────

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
 */
asge::BoolResult CheckStageShape( StageDef const& inStage )
{
    bool const hasNext = inStage.m_Next != k_NullStageNext;

    if ( inStage.m_Final )
    {
        if ( inStage.m_Initial )                return Fail( Loader_InitialStageIsFinal,     inStage.m_Name );
        if ( hasNext )                          return Fail( Loader_FinalStageHasNext,       inStage.m_Name );
        if ( !inStage.m_Objectives.empty() )    return Fail( Loader_FinalStageHasObjectives, inStage.m_Name );
        if ( !inStage.m_Transitions.empty() )   return Fail( Loader_FinalStageHasTransitions, inStage.m_Name );

        return asge::BoolResult::Ok();
    }

    if ( !hasNext ) return Fail( Loader_StageHasNoNext, inStage.m_Name );

    bool const hasRequired = std::ranges::any_of( inStage.m_Objectives,
        []( ObjectiveDef const& o ) { return !o.m_Optional; } );
    if ( !hasRequired ) return Fail( Loader_StageHasNoRequiredObjectives, inStage.m_Name );

    return asge::BoolResult::Ok();
}

/**
 * @brief Fails if inStage can be reached again from itself.
 *
 * ioMarks holds, per stage: 0 unvisited, 1 on the current path, 2 done.
 */
asge::BoolResult CheckNoCycleFrom( QuestDef const& inQuest, StageId inStage, std::vector<std::uint8_t>& ioMarks )
{
    StageDef const& stage = inQuest.m_Stages[inStage];
    if ( ioMarks[inStage] == 1 ) return Fail( Loader_StageCycle, stage.m_Name );
    if ( ioMarks[inStage] == 2 ) return asge::BoolResult::Ok();

    ioMarks[inStage] = 1;

    for ( TransitionDef const& transition : stage.m_Transitions )
    {
        if ( auto r = CheckNoCycleFrom( inQuest, transition.m_Target, ioMarks ); !r ) return r;
    }

    if ( !stage.m_Final )
    {
        if ( auto r = CheckNoCycleFrom( inQuest, stage.m_Next, ioMarks ); !r ) return r;
    }

    ioMarks[inStage] = 2;
    return asge::BoolResult::Ok();
}

/**
 * @brief Runs every check that needs the whole quest, stopping at the first failure.
 */
asge::BoolResult ValidateQuest( QuestDef const& inQuest )
{
    if ( auto r = CheckUniqueObjectiveIds( inQuest ); !r ) return r;
    if ( auto r = CheckStageCounts( inQuest );        !r ) return r;

    for ( StageDef const& stage : inQuest.m_Stages )
    {
        if ( auto r = CheckStageShape( stage ); !r ) return r;
    }

    std::vector<std::uint8_t> marks( inQuest.m_Stages.size(), 0 );
    return CheckNoCycleFrom( inQuest, inQuest.GetInitialStage(), marks );
}

// ─── Quest set ───────────────────────────────────────────────────────────────

/**
 * @brief Declares the flags of a Flags block.
 */
asge::BoolResult LoadFlags( XMLNode const& inNode, QuestSet& outSet )
{
    for ( XMLNode const& child : inNode )
    {
        if ( child.Name() != k_FlagNode ) return InvalidChild( inNode, child );

        auto const name = Require( child, k_AttributeName );
        if ( !name ) return Fail( name.Error() );

        if ( outSet.m_Flags.Declare( name.Value() ) == k_InvalidFlag )
            return Fail( Loader_DuplicateId, "flag " + String( name.Value() ) );
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Loads the quest file of one <Quest name path> entry into outQuest.
 */
asge::BoolResult LoadSetEntry( XMLNode const& inNode, QuestLoaderContext const& inCtx,
                               QuestSet const& inSet, QuestDef& outQuest )
{
    auto const name = Require( inNode, k_AttributeName );
    if ( !name ) return Fail( name.Error() );

    auto const path = Require( inNode, k_AttributePath );
    if ( !path ) return Fail( path.Error() );

    auto const resolved = inCtx.m_Vfs.Resolve( path.Value() );
    if ( !resolved ) return Fail( resolved.Error() );

    if ( auto r = QuestLoader( resolved.Value(), inCtx, inSet, outQuest ); !r ) return r;

    // The quest file must declare the name the set gave it
    if ( outQuest.m_Id != name.Value() ) return Fail( Loader_InvalidQuestName, outQuest.m_Id );

    return asge::BoolResult::Ok();
}

/**
 * @brief Reads the flags and quest names, then loads the quest files.
 *
 * Every name is registered first, so quests can refer to each other.
 */
asge::BoolResult LoadSet( XMLNode const& inRoot, QuestLoaderContext const& inCtx, QuestSet& outSet )
{
    bool flagsDefined { false };
    std::vector<XMLNode const*> entries;

    for ( XMLNode const& child : inRoot )
    {
        if ( child.Name() == k_FlagSetNode )
        {
            if ( flagsDefined ) return Fail( Loader_MultipleFlagsetDefined, inRoot.Name() );
            if ( auto r = LoadFlags( child, outSet ); !r ) return r;
            flagsDefined = true;
        }
        else if ( child.Name() == k_QuestRootNode )
        {
            auto const name = Require( child, k_AttributeName );
            if ( !name ) return Fail( name.Error() );

            if ( !outSet.m_QuestLookup.try_emplace( String( name.Value() ), entries.size() ).second )
                return Fail( Loader_DuplicateId, "quest " + String( name.Value() ) );

            entries.push_back( &child );
        }
        else
        {
            return InvalidChild( inRoot, child );
        }
    }

    outSet.m_Quests.resize( entries.size() );

    for ( std::size_t i = 0; i < entries.size(); ++i )
    {
        if ( auto r = LoadSetEntry( *entries[i], inCtx, outSet, outSet.m_Quests[i] ); !r ) return r;
    }

    return asge::BoolResult::Ok();
}

}

asge::BoolResult asge::game::quest::QuestLoader(
    filesystem::Path const &inPath, QuestLoaderContext const& inCtx,
    QuestSet const& inQuestSet, QuestDef& outQuest )
{
    auto xmlResult = formats::xml::Parse( inPath );
    if ( !xmlResult ) return BoolResult::Err( xmlResult.Error() );
    XMLNode const& root = xmlResult.Value();

    if ( StringView( root.Name() ) != k_QuestRootNode )
    {
        return Fail( Loader_InvalidXmlNodeName,
            "expected " + String( k_QuestRootNode ) + " got " + root.Name() );
    }

    if ( auto r = LoadQuestAttributes( root, outQuest ); !r ) return r;

    // Check that the quest name has been registered by the quest set
    if ( inQuestSet.GetQuestByName( outQuest.m_Id ) == nullptr )
        return Fail( Loader_InvalidQuestName, outQuest.m_Id );

    // Stage ids come first, so next and goto can point forward. One per stage, so indices match
    std::vector<String> stageNames;
    for ( XMLNode const& child : root )
    {
        if ( StringView( child.Name() ) != k_StageNode ) continue;

        auto const* id = child.Find( k_AttributeId );
        stageNames.emplace_back( id ? id->Value() : StringView{} );
    }

    StageScope const scope{ inQuestSet, inCtx.m_Registry, stageNames };

    // Unknown quest attributes are ignored
    for ( XMLNode const& child : root )
    {
        if ( auto r = LoadQuestChild( root, child, outQuest, scope ); !r ) return r;
    }

    return ValidateQuest( outQuest );
}

asge::Result<QuestSet> asge::game::quest::QuestSetLoader(str::String const &inPath, QuestLoaderContext &inCtx)
{
    auto const resolved = inCtx.m_Vfs.Resolve( inPath );
    if ( !resolved ) return Result<QuestSet>::Err( resolved.Error() );

    auto const xmlResult = formats::xml::Parse( resolved.Value() );
    if ( !xmlResult ) return Result<QuestSet>::Err( xmlResult.Error() );
    XMLNode const& root = xmlResult.Value();

    if ( root.Name() != k_QuestSetNode )
        return Result<QuestSet>::Err( make_error_code( Loader_InvalidXmlNodeName ), root.Name() );

    QuestSet set;
    if ( auto r = LoadSet( root, inCtx, set ); !r ) return Result<QuestSet>::Err( r.Error() );

    return Result<QuestSet>::Ok( std::move( set ) );
}
