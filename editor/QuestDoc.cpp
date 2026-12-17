#include "QuestDoc.hpp"
#include <ASGE/Core/Meta/Reflection/ModuleLoader.hpp>

#include <algorithm>
#include <atomic>
#include <format>
#include <initializer_list>
#include <ranges>

#include <ASGE/Game/Design/Quests/QuestData.hpp>
#include <ASGE/Game/Design/Quests/QuestErrors.hpp>
#include <ASGE/Game/Design/Quests/QuestLoader.hpp>

namespace
{

using asge::formats::xml::XMLNode;

std::string AttrOf( XMLNode const& inNode, std::string_view inName )
{
    auto const* attr = inNode.Find( inName );
    return attr ? std::string( attr->Value() ) : std::string{};
}

bool HasRoot( XMLNode const& inRoot, std::string_view inName )
{
    return inRoot.Name() == inName;
}

/** @brief Adds an attribute unless its value is empty, so the engine reports it as missing. */
void SetAttr( XMLNode& ioNode, std::string_view inName, std::string_view inValue )
{
    if ( inValue.empty() ) return;
    if ( auto added = ioNode.AddAttribute( inName, inValue ); !added ) added.LogError();
}

XMLNode& AddNode( XMLNode& ioParent, std::string_view inName )
{
    XMLNode& node = ioParent.AddChild();
    node.SetName( inName );
    return node;
}

/** @brief Every attribute of inNode except the reserved ones, sorted by name. */
QuestAttrs OtherAttrs( XMLNode const& inNode, std::initializer_list<std::string_view> inReserved = {} )
{
    QuestAttrs out;
    for ( auto const& [ name, attr ] : inNode.Attributes() )
    {
        if ( std::ranges::find( inReserved, std::string_view( name ) ) != inReserved.end() ) continue;
        out.emplace_back( name, std::string( attr.Value() ) );
    }
    std::ranges::sort( out );
    return out;
}

void SetAttrs( XMLNode& ioNode, QuestAttrs const& inAttrs )
{
    for ( auto const& [ name, value ] : inAttrs ) SetAttr( ioNode, name, value );
}

bool IsTrue( XMLNode const& inNode, std::string_view inName )
{
    return AttrOf( inNode, inName ) == "true";
}

/** @brief Names of every `<inItem name>` child of inRoot's child called inList. */
std::vector<std::string> ReadNames( XMLNode const& inRoot, std::string_view inList, std::string_view inItem )
{
    std::vector<std::string> names;
    for ( auto const& list : inRoot )
    {
        if ( list.Name() != inList ) continue;
        for ( auto const& item : list )
        {
            if ( item.Name() == inItem ) names.push_back( AttrOf( item, "name" ) );
        }
    }
    return names;
}

QuestCondDoc ReadCond( XMLNode const& inNode )
{
    QuestCondDoc cond{ .m_Kind = inNode.Name(), .m_Attrs = OtherAttrs( inNode ) };
    for ( auto const& child : inNode ) cond.m_Children.push_back( ReadCond( child ) );
    return cond;
}

std::vector<QuestCondDoc> ReadConds( XMLNode const& inNode )
{
    std::vector<QuestCondDoc> conds;
    for ( auto const& child : inNode ) conds.push_back( ReadCond( child ) );
    return conds;
}

void WriteCond( XMLNode& ioParent, QuestCondDoc const& inCond )
{
    XMLNode& node = AddNode( ioParent, inCond.m_Kind );
    SetAttrs( node, inCond.m_Attrs );
    for ( auto const& child : inCond.m_Children ) WriteCond( node, child );
}

QuestObjectiveDoc ReadObjective( XMLNode const& inNode )
{
    QuestObjectiveDoc out{ .m_Id = AttrOf( inNode, "id" ), .m_Type = AttrOf( inNode, "type" ) };
    out.m_Optional = IsTrue( inNode, "optional" );
    out.m_Filters  = OtherAttrs( inNode, { "id", "type", "count", "optional" } );
    if ( auto const* count = inNode.Find( "count" ) )
    {
        if ( auto value = count->AsUInt() ) out.m_Count = value.Value();
    }
    return out;
}

QuestStageDoc ReadStage( XMLNode const& inNode )
{
    QuestStageDoc stage;
    stage.m_Id      = AttrOf( inNode, "id" );
    stage.m_Next    = AttrOf( inNode, "next" );
    stage.m_Initial = IsTrue( inNode, "initial" );
    stage.m_Final   = IsTrue( inNode, "final" );

    for ( auto const& child : inNode )
    {
        std::string_view const name = child.Name();
        if ( name == "Description" )    stage.m_Description = child.Text();
        else if ( name == "Objective" ) stage.m_Objectives.push_back( ReadObjective( child ) );
        else if ( name == "Transition" )
            stage.m_Transitions.push_back( { .m_Goto = AttrOf( child, "goto" ), .m_Conditions = ReadConds( child ) } );
        else if ( name == "OnEnter" )
        {
            for ( auto const& step : child )
                stage.m_OnEnter.push_back( { .m_Kind = step.Name(), .m_Attrs = OtherAttrs( step ) } );
        }
    }
    return stage;
}

void WriteStage( XMLNode& ioParent, QuestStageDoc const& inStage )
{
    XMLNode& node = AddNode( ioParent, "Stage" );
    SetAttr( node, "id", inStage.m_Id );
    SetAttr( node, "next", inStage.m_Next );
    if ( inStage.m_Initial ) SetAttr( node, "initial", "true" );
    if ( inStage.m_Final )   SetAttr( node, "final", "true" );

    if ( !inStage.m_Description.empty() ) AddNode( node, "Description" ).SetText( inStage.m_Description );

    for ( auto const& objective : inStage.m_Objectives )
    {
        XMLNode& objNode = AddNode( node, "Objective" );
        SetAttr( objNode, "id", objective.m_Id );
        SetAttr( objNode, "type", objective.m_Type );
        if ( objective.m_Count != 1 ) SetAttr( objNode, "count", std::to_string( objective.m_Count ) );
        if ( objective.m_Optional )   SetAttr( objNode, "optional", "true" );
        SetAttrs( objNode, objective.m_Filters );
    }

    if ( !inStage.m_OnEnter.empty() )
    {
        XMLNode& onEnter = AddNode( node, "OnEnter" );
        for ( auto const& step : inStage.m_OnEnter ) SetAttrs( AddNode( onEnter, step.m_Kind ), step.m_Attrs );
    }

    for ( auto const& transition : inStage.m_Transitions )
    {
        XMLNode& transitionNode = AddNode( node, "Transition" );
        SetAttr( transitionNode, "goto", transition.m_Goto );
        for ( auto const& cond : transition.m_Conditions ) WriteCond( transitionNode, cond );
    }
}

bool Contains( std::vector<std::string> const& inList, std::string_view inValue )
{
    return std::ranges::find( inList, inValue ) != inList.end();
}

VocabEventDoc const* FindEvent( VocabularyDoc const& inDoc, std::string_view inName ) noexcept
{
    auto it = std::ranges::find( inDoc.m_Events, inName, &VocabEventDoc::m_Name );
    return it == inDoc.m_Events.end() ? nullptr : &*it;
}

VocabFieldDoc const* FindField( VocabEventDoc const& inEvent, std::string_view inName ) noexcept
{
    auto it = std::ranges::find( inEvent.m_Fields, inName, &VocabFieldDoc::m_Name );
    return it == inEvent.m_Fields.end() ? nullptr : &*it;
}

}

bool DocVocabulary::HasEvent( std::string const& inEventName ) const noexcept
{
    return FindEvent( m_Doc, inEventName ) != nullptr;
}

bool DocVocabulary::HasEventField( std::string const& inEventName, std::string_view inField ) const noexcept
{
    auto const* event = FindEvent( m_Doc, inEventName );
    return event && FindField( *event, inField );
}

bool DocVocabulary::IsValidFilter( std::string const& inEventName, std::string_view inField,
                                   std::string_view inValue ) const
{
    auto const* event = FindEvent( m_Doc, inEventName );
    auto const* field = event ? FindField( *event, inField ) : nullptr;
    return field && ( field->m_Values.empty() || Contains( field->m_Values, inValue ) );
}

std::size_t DocVocabulary::FindActionId( std::string_view inName ) const noexcept
{
    auto it = std::ranges::find( m_Doc.m_Actions, inName );
    return it == m_Doc.m_Actions.end() ? asge::game::quest::k_InvalidIndex
                                       : static_cast<std::size_t>( it - m_Doc.m_Actions.begin() );
}

std::size_t DocVocabulary::FindConditionId( std::string_view inName ) const noexcept
{
    auto it = std::ranges::find( m_Doc.m_Conditions, inName, &VocabConditionDoc::m_Name );
    return it == m_Doc.m_Conditions.end() ? asge::game::quest::k_InvalidIndex
                                          : static_cast<std::size_t>( it - m_Doc.m_Conditions.begin() );
}

asge::Result<VocabularyDoc> ReadVocabulary( std::filesystem::path const& inPath )
{
    auto parsed = asge::formats::xml::Parse( inPath );
    if ( !parsed ) return asge::Result<VocabularyDoc>::Err( parsed.Error() );
    if ( !HasRoot( parsed.Value(), "QuestVocabulary" ) )
        return asge::Result<VocabularyDoc>::Err(
            make_error_code( asge::errors::QuestError::Loader_InvalidXmlNodeName ), parsed.Value().Name() );

    VocabularyDoc doc;
    for ( auto const& child : parsed.Value() )
    {
        std::string_view const name = child.Name();
        if ( name == "Event" )
        {
            VocabEventDoc event{ .m_Name = AttrOf( child, "name" ) };
            for ( auto const& fieldNode : child )
            {
                if ( fieldNode.Name() != "Field" ) continue;

                VocabFieldDoc field{ .m_Name = AttrOf( fieldNode, "name" ) };
                for ( auto value : std::views::split( AttrOf( fieldNode, "values" ), ',' ) )
                {
                    if ( value.empty() ) continue;
                    field.m_Values.emplace_back( value.begin(), value.end() );
                }
                event.m_Fields.push_back( std::move( field ) );
            }
            doc.m_Events.push_back( std::move( event ) );
        }
        else if ( name == "Action" )
        {
            doc.m_Actions.push_back( AttrOf( child, "name" ) );
        }
        else if ( name == "Condition" )
        {
            VocabConditionDoc condition{ .m_Name = AttrOf( child, "name" ) };
            for ( auto const& arg : child )
            {
                if ( arg.Name() == "Arg" ) condition.m_Args.push_back( AttrOf( arg, "name" ) );
            }
            doc.m_Conditions.push_back( std::move( condition ) );
        }
    }
    return asge::Result<VocabularyDoc>::Ok( std::move( doc ) );
}

asge::Result<QuestSetDoc> ReadQuestSet( std::filesystem::path const& inPath )
{
    auto parsed = asge::formats::xml::Parse( inPath );
    if ( !parsed ) return asge::Result<QuestSetDoc>::Err( parsed.Error() );
    if ( !HasRoot( parsed.Value(), "QuestSet" ) )
        return asge::Result<QuestSetDoc>::Err(
            make_error_code( asge::errors::QuestError::Loader_InvalidXmlNodeName ), parsed.Value().Name() );

    QuestSetDoc doc;
    doc.m_Flags = ReadNames( parsed.Value(), "Flags", "Flag" );
    for ( auto const& child : parsed.Value() )
    {
        if ( child.Name() == "Quest" )
            doc.m_Quests.push_back( { .m_Name = AttrOf( child, "name" ), .m_Path = AttrOf( child, "path" ) } );
    }
    return asge::Result<QuestSetDoc>::Ok( std::move( doc ) );
}

asge::Result<QuestDoc> ReadQuest( std::filesystem::path const& inPath )
{
    auto parsed = asge::formats::xml::Parse( inPath );
    if ( !parsed ) return asge::Result<QuestDoc>::Err( parsed.Error() );
    if ( !HasRoot( parsed.Value(), "Quest" ) )
        return asge::Result<QuestDoc>::Err(
            make_error_code( asge::errors::QuestError::Loader_InvalidXmlNodeName ), parsed.Value().Name() );

    auto const& root = parsed.Value();
    QuestDoc doc{ .m_Id = AttrOf( root, "id" ), .m_Title = AttrOf( root, "title" ) };

    for ( auto const& child : root )
    {
        std::string_view const name = child.Name();
        if ( name == "Stage" )              doc.m_Stages.push_back( ReadStage( child ) );
        else if ( name == "Excludes" )      doc.m_Excludes.push_back( AttrOf( child, "quest" ) );
        else if ( name == "Prerequisites" ) doc.m_Prerequisites = ReadConds( child );
        else if ( name == "FailIf" )
        {
            for ( auto const& event : child )
            {
                if ( event.Name() == "Event" )
                    doc.m_FailIf.push_back( { .m_Type = AttrOf( event, "type" ),
                                              .m_Filters = OtherAttrs( event, { "type" } ) } );
            }
        }
    }
    return asge::Result<QuestDoc>::Ok( std::move( doc ) );
}

asge::Result<std::vector<VocabEventDoc>> ReadModuleEvents( std::filesystem::path const& inPath )
{
    using Ret = asge::Result<std::vector<VocabEventDoc>>;

    asge::reflection::TypeRegistry types;
    asge::reflection::ModuleLoader loader( types );
    auto added = loader.Load( inPath );
    if ( !added ) return Ret::Err( added.Error() );

    // Everything is copied out: the module is unloaded when this returns
    std::vector<VocabEventDoc> events;
    for ( auto const id : added.Value() )
    {
        auto const* type = types.Find( id );
        std::string_view name = type->m_Name;
        if ( auto const scope = name.rfind( "::" ); scope != std::string_view::npos ) name.remove_prefix( scope + 2 );

        VocabEventDoc event{ .m_Name = std::string( name ) };
        for ( std::size_t i = 0; i < type->FieldCount(); ++i )
        {
            auto const field = type->FieldAt( i );
            event.m_Fields.push_back( { .m_Name = asge::game::quest::QuestFieldName( field.m_Info->Name() ) } );
        }
        events.push_back( std::move( event ) );
    }
    return Ret::Ok( std::move( events ) );
}

VocabularyDoc WithModuleEvents( VocabularyDoc inFile, std::vector<VocabEventDoc> inEvents )
{
    if ( inEvents.empty() ) return inFile;

    for ( auto& event : inEvents )
    {
        auto const* known = FindEvent( inFile, event.m_Name );
        if ( !known ) continue;

        for ( auto& field : event.m_Fields )
        {
            if ( auto const* old = FindField( *known, field.m_Name ) ) field.m_Values = old->m_Values;
        }
    }
    inFile.m_Events = std::move( inEvents );
    return inFile;
}

XMLNode BuildVocabularyXml( VocabularyDoc const& inDoc )
{
    XMLNode root( "QuestVocabulary" );

    for ( auto const& event : inDoc.m_Events )
    {
        XMLNode& eventNode = AddNode( root, "Event" );
        SetAttr( eventNode, "name", event.m_Name );
        for ( auto const& field : event.m_Fields )
        {
            XMLNode& fieldNode = AddNode( eventNode, "Field" );
            SetAttr( fieldNode, "name", field.m_Name );

            std::string values;
            for ( auto const& value : field.m_Values ) values += ( values.empty() ? "" : "," ) + value;
            SetAttr( fieldNode, "values", values );
        }
    }

    for ( auto const& action : inDoc.m_Actions ) SetAttr( AddNode( root, "Action" ), "name", action );

    for ( auto const& condition : inDoc.m_Conditions )
    {
        XMLNode& conditionNode = AddNode( root, "Condition" );
        SetAttr( conditionNode, "name", condition.m_Name );
        for ( auto const& arg : condition.m_Args ) SetAttr( AddNode( conditionNode, "Arg" ), "name", arg );
    }
    return root;
}

VocabularyDoc StarterVocabulary()
{
    return {
        .m_Events     = { { .m_Name = "EnemyKilled", .m_Fields = { { .m_Name = "target", .m_Values = { "wolf", "bear" } } } } },
        .m_Actions    = { "give_reward" },
        .m_Conditions = { { .m_Name = "MinLevel", .m_Args = { "value" } } },
    };
}

XMLNode BuildQuestSetXml( QuestSetDoc const& inDoc )
{
    XMLNode root( "QuestSet" );

    if ( !inDoc.m_Flags.empty() )
    {
        XMLNode& flags = AddNode( root, "Flags" );
        for ( auto const& flag : inDoc.m_Flags ) SetAttr( AddNode( flags, "Flag" ), "name", flag );
    }

    for ( auto const& quest : inDoc.m_Quests )
    {
        XMLNode& node = AddNode( root, "Quest" );
        SetAttr( node, "name", quest.m_Name );
        SetAttr( node, "path", quest.m_Path );
    }
    return root;
}

XMLNode BuildQuestXml( QuestDoc const& inDoc )
{
    XMLNode root( "Quest" );
    SetAttr( root, "id", inDoc.m_Id );
    SetAttr( root, "title", inDoc.m_Title );

    if ( !inDoc.m_Prerequisites.empty() )
    {
        XMLNode& prerequisites = AddNode( root, "Prerequisites" );
        for ( auto const& cond : inDoc.m_Prerequisites ) WriteCond( prerequisites, cond );
    }

    for ( auto const& quest : inDoc.m_Excludes ) SetAttr( AddNode( root, "Excludes" ), "quest", quest );

    if ( !inDoc.m_FailIf.empty() )
    {
        XMLNode& failIf = AddNode( root, "FailIf" );
        for ( auto const& event : inDoc.m_FailIf )
        {
            XMLNode& node = AddNode( failIf, "Event" );
            SetAttr( node, "type", event.m_Type );
            SetAttrs( node, event.m_Filters );
        }
    }

    for ( auto const& stage : inDoc.m_Stages ) WriteStage( root, stage );
    return root;
}

asge::BoolResult ValidateQuest(
    QuestSetDoc const& inSet, VocabularyDoc const& inVocabulary, QuestDoc const& inQuest )
{
    using namespace asge::game::quest;

    static std::atomic<unsigned> s_Counter{ 0 };
    auto const tmp = std::filesystem::temp_directory_path()
        / std::format( "asge_quest_check_{}_{}.xml", reinterpret_cast<std::uintptr_t>( &s_Counter ), s_Counter++ );
    if ( auto saved = BuildQuestXml( inQuest ).SaveToFile( tmp ); !saved ) return saved;

    QuestSet set;
    for ( auto const& flag : inSet.m_Flags ) set.m_Flags.Declare( flag );
    for ( auto const& quest : inSet.m_Quests )
    {
        set.m_QuestLookup.emplace( quest.m_Name, set.m_Quests.size() );
        set.m_Quests.emplace_back();
    }

    DocVocabulary const vocabulary( inVocabulary );
    asge::filesystem::VirtualFileSystem const vfs;
    QuestDef loaded;
    auto result = QuestLoader( tmp, QuestLoaderContext{ vocabulary, vfs }, set, loaded );

    std::error_code ec;
    std::filesystem::remove( tmp, ec );
    return result;
}
