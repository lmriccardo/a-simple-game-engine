#include "QuestManager.hpp"

#include "QuestLoader.hpp"

#include <ASGE/Core/Functools.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <string>

using enum asge::errors::QuestError;

namespace
{

/**
 * @brief Builds a failed BoolResult carrying a QuestError and a detail.
 */
asge::BoolResult Fail( asge::errors::QuestError inE, asge::str::StringCRef inD )
{
    return asge::BoolResult::Err( make_error_code( inE ), inD );
}

// ─── Progress save format ────────────────────────────────────────────────────

using namespace asge::game::quest;
using asge::formats::xml::XMLNode;
using asge::str::StringView;

constexpr StringView k_SaveRoot      = "QuestSave";
constexpr StringView k_SaveQuest     = "Quest";
constexpr StringView k_SaveObjective = "Objective";
constexpr StringView k_SaveFlag      = "Flag";

/**
 * @brief Builds a failed BoolResult carrying Manager_InvalidSave and a detail.
 */
asge::BoolResult InvalidSave( asge::str::String inDetail )
{
    return Fail( Manager_InvalidSave, std::move( inDetail ) );
}

/**
 * @brief Adds one Flag node per flag to ioRoot.
 */
void WriteFlags( FlagStore const& inFlags, XMLNode& ioRoot )
{
    // Attributes cannot fail here or below: names are fixed and unique, values are non-empty
    for ( FlagId id = 0; id < inFlags.Count(); ++id )
    {
        XMLNode& node = ioRoot.AddChild();
        node.SetName( k_SaveFlag );
        (void)node.AddAttribute( "name", inFlags.NameOf( id ) );
        (void)node.AddAttribute( "value", inFlags.Get( id ) ? "true" : "false" );
    }
}

/**
 * @brief Adds the runtime state of one quest to ioRoot.
 */
void WriteQuest( QuestInstance const& inInstance, XMLNode& ioRoot )
{
    XMLNode& node = ioRoot.AddChild();
    node.SetName( k_SaveQuest );
    (void)node.AddAttribute( "id", inInstance.m_Quest->m_Id );
    (void)node.AddAttribute( "state", StateName( inInstance.m_State ) );

    if ( inInstance.m_Stage == k_NullStageNext ) return;

    StageDef const& stage = inInstance.m_Quest->m_Stages[ inInstance.m_Stage ];
    (void)node.AddAttribute( "stage", stage.m_Name );

    for ( std::size_t i = 0; i < stage.m_Objectives.size(); ++i )
    {
        XMLNode& objective = node.AddChild();
        objective.SetName( k_SaveObjective );
        (void)objective.AddAttribute( "id", stage.m_Objectives[i].m_Id );
        (void)objective.AddAttribute( "progress", std::to_string( inInstance.m_Progress[i] ) );
    }
}

/**
 * @brief Reads one saved flag into ioFlags.
 */
asge::BoolResult ReadFlag( XMLNode const& inNode, FlagStore& ioFlags )
{
    auto const* name  = inNode.Find( "name" );
    auto const* value = inNode.Find( "value" );
    if ( !name || !value ) return InvalidSave( "Flag needs name and value" );

    FlagId const id = ioFlags.Find( name->Value() );
    auto const flag = value->AsBool();
    if ( id == k_InvalidFlag || !flag ) return InvalidSave( "flag " + asge::str::String( name->Value() ) );

    ioFlags.Set( id, flag.Value() );
    return asge::BoolResult::Ok();
}

/**
 * @brief Reads the saved counters of inStage's objectives into ioInstance.
 */
asge::BoolResult ReadObjectives( XMLNode const& inNode, StageDef const& inStage, QuestInstance& ioInstance )
{
    asge::str::String const& questId = ioInstance.m_Quest->m_Id;
    auto const& objectives = inStage.m_Objectives;

    for ( XMLNode const& node : inNode )
    {
        if ( StringView( node.Name() ) != k_SaveObjective )
            return InvalidSave( questId + ": unexpected " + node.Name() );

        auto const* id = node.Find( "id" );
        auto const it = id ? std::ranges::find( objectives, id->Value(), &ObjectiveDef::m_Id ) : objectives.end();
        if ( it == objectives.end() ) return InvalidSave( questId + ": unknown objective" );

        auto const* attr = node.Find( "progress" );
        auto const progress = attr ? std::optional( attr->AsUInt() ) : std::nullopt;
        if ( !progress || !*progress ) return InvalidSave( questId + "." + it->m_Id + ".progress" );

        ioInstance.m_Progress[ it - objectives.begin() ] = std::min( progress->Value(), it->m_Count );
    }

    return asge::BoolResult::Ok();
}

/**
 * @brief Reads one saved quest into a freshly reset instance of it.
 */
asge::BoolResult ReadQuest( XMLNode const& inNode, QuestInstance& ioInstance )
{
    QuestDef const& def = *ioInstance.m_Quest;

    auto const* stateAttr = inNode.Find( "state" );
    auto const  state     = stateAttr ? StateFromName( stateAttr->Value() ) : std::nullopt;
    if ( !state ) return InvalidSave( def.m_Id + ".state" );

    ioInstance.m_State = *state;
    if ( *state == QuestState::Locked || *state == QuestState::Available ) return asge::BoolResult::Ok();

    auto const* stageAttr = inNode.Find( "stage" );
    if ( !stageAttr ) return InvalidSave( def.m_Id + ".stage" );

    auto const stage = std::ranges::find( def.m_Stages, stageAttr->Value(), &StageDef::m_Name );
    if ( stage == def.m_Stages.end() )
        return InvalidSave( def.m_Id + ".stage=\"" + asge::str::String( stageAttr->Value() ) + "\"" );

    ioInstance.m_Stage = static_cast<StageId>( stage - def.m_Stages.begin() );
    ioInstance.m_Progress.assign( stage->m_Objectives.size(), 0 );

    return ReadObjectives( inNode, *stage, ioInstance );
}

}

bool asge::game::quest::QuestManager::IsStageComplete(QuestInstance const &inInstance) const noexcept
{
    auto const& objectives = inInstance.m_Quest->m_Stages[ inInstance.m_Stage ].m_Objectives;

    for ( std::size_t i = 0; i < objectives.size(); ++i )
    {
        if (   !objectives[i].m_Optional 
            && inInstance.m_Progress[i] < objectives[i].m_Count )
        {
            return false;
        }
    }

    return true;
}

void asge::game::quest::QuestManager::EnterStage(
    QuestInstance const& inInstance, StageDef const& inStage )
{
    QuestContext const context{ inInstance, inStage, m_QuestSet.m_Flags };

    for ( ActionDef const& step : inStage.m_OnEnter )
    {
        if ( auto const* change = std::get_if<FlagChange>( &step ) )
        {
            m_QuestSet.m_Flags.Set( change->m_Id, change->m_Value );
        }
        else if ( auto const& action = std::get<ActionStep>( step );
                  auto const* callback = m_Registry.FindAction( action.m_Action ) )
        {
            (*callback)( context, action.m_Args );
        }
    }

    m_OnQuestStageEntered.Emit( context );
    if ( inStage.m_Final ) m_OnQuestCompleted.Emit( context );
}

bool asge::game::quest::QuestManager::Holds(
    ConditionDef const& inCondition, QuestContext const& inContext ) const
{
    auto const holds = [&]( ConditionDef const& inChild ) { return Holds( inChild, inContext ); };
    bool result { false };

    if ( auto const* status = std::get_if<QuestStatusDef>( &inCondition.m_Condition ) )
    {
        result = m_Instancies[ status->m_QuestIndex ].m_State == status->m_Status;
    }
    else if ( auto const* flag = std::get_if<FlagSetDef>( &inCondition.m_Condition ) )
    {
        result = m_QuestSet.m_Flags.Get( flag->m_Flag ) == flag->m_Value;
    }
    else if ( auto const* group = std::get_if<ConditionGroupDef>( &inCondition.m_Condition ) )
    {
        result = group->m_Type == GroupType::Any
            ? std::ranges::any_of( group->m_Children, holds )
            : std::ranges::all_of( group->m_Children, holds );
    }
    else
    {
        auto const& condition = std::get<GameConditionDef>( inCondition.m_Condition );
        auto const* callback  = m_Registry.FindCondition( condition.m_Condition );
        result = callback && (*callback)( inContext, condition.m_Args );
    }

    return result != inCondition.m_Negated;
}

bool asge::game::quest::QuestManager::AllHold(
    std::vector<ConditionDef> const& inConditions, QuestContext const& inContext ) const
{
    return std::ranges::all_of( inConditions,
        [&]( ConditionDef const& inCondition ) { return Holds( inCondition, inContext ); } );
}

asge::game::quest::StageId asge::game::quest::QuestManager::NextStage( QuestInstance const& inInstance )
{
    StageDef const& completed = inInstance.m_Quest->m_Stages[ inInstance.m_Stage ];
    QuestContext const context{ inInstance, completed, m_QuestSet.m_Flags };

    for ( TransitionDef const& transition : completed.m_Transitions )
    {
        if ( AllHold( transition.m_Conditions, context ) ) return transition.m_Target;
    }

    return completed.m_Next;
}

void asge::game::quest::QuestManager::AdvanceStage( QuestInstance& ioInstance )
{
    ioInstance.m_Stage = NextStage( ioInstance );

    StageDef const& stage = ioInstance.m_Quest->m_Stages[ ioInstance.m_Stage ];
    ioInstance.m_Progress.assign( stage.m_Objectives.size(), 0 );
    if ( stage.m_Final ) ioInstance.m_State = QuestState::Completed;
}

bool asge::game::quest::QuestManager::IsFailedBy(
    QuestDef const& inQuest, str::String const& inEventName, reflection::ConstObjectRef inObjRef ) const
{
    return std::ranges::any_of( inQuest.m_FailIf,
        [&]( ObjectiveDef const& inFailure ) { return m_Registry.Matches( inFailure, inEventName, inObjRef ); } );
}

bool asge::game::quest::QuestManager::CountEvent(
    QuestInstance& ioInstance, str::String const& inEventName, reflection::ConstObjectRef inObjRef ) const
{
    auto const& objectives = ioInstance.m_Quest->m_Stages[ ioInstance.m_Stage ].m_Objectives;
    bool progressed { false };

    for ( std::size_t i = 0; i < objectives.size(); ++i )
    {
        std::uint32_t& progress = ioInstance.m_Progress[i];

        if ( progress >= objectives[i].m_Count ) continue; // Already completed
        if ( !m_Registry.Matches( objectives[i], inEventName, inObjRef ) ) continue;

        ++progress;
        progressed = true;
    }

    return progressed;
}

void asge::game::quest::QuestManager::HandleQuestEvent(
    str::String const &inEventName, reflection::ConstObjectRef inObjRef)
{
    // Run OnEnter and hooks only after the loop: an event emitted by them must
    // not move a quest that has yet to see this one
    struct Advance { std::size_t m_Instance; StageId m_From; StageId m_To; };
    std::vector<Advance> advanced;
    std::vector<std::size_t> failed;

    for ( QuestInstance& instance : m_Instancies )
    {
        if ( instance.m_State != QuestState::Active ) continue;

        if ( IsFailedBy( *instance.m_Quest, inEventName, inObjRef ) )
        {
            instance.m_State = QuestState::Failed;
            failed.push_back( instance.m_Quest->m_Instance );
            continue;
        }

        if ( CountEvent( instance, inEventName, inObjRef ) && IsStageComplete( instance ) )
        {
            StageId const from = instance.m_Stage;
            AdvanceStage( instance );
            advanced.push_back( { instance.m_Quest->m_Instance, from, instance.m_Stage } );
        }
    }

    for ( std::size_t const index : failed )
    {
        QuestInstance const& instance = m_Instancies[index];
        StageDef const& stage = instance.m_Quest->m_Stages[ instance.m_Stage ];

        m_OnQuestFailed.Emit( { instance, stage, m_QuestSet.m_Flags } );
    }

    for ( auto const& [ index, from, to ] : advanced )
    {
        QuestInstance const& instance = m_Instancies[index];
        auto const& stages = instance.m_Quest->m_Stages;

        m_OnQuestStageCompleted.Emit( { instance, stages[from], m_QuestSet.m_Flags } );
        EnterStage( instance, stages[to] );
    }
}

asge::game::quest::QuestManager::QuestManager(VirtualFileSystemRef inVfs, EventBusRef inBus)
    : m_Registry(inBus), m_Vfs(inVfs), m_Alive( std::make_shared<char>() )
{
    // Here the manager must connect to the OnEvent of the registry.
    m_Registry.OnEvent.Connect( functools::MakeCallback( &QuestManager::HandleQuestEvent, this ), m_Alive);
}

asge::BoolResult asge::game::quest::QuestManager::LoadQuestSet(str::StringView inVirtualPath) 
{
    QuestLoaderContext ctx{ m_Registry, m_Vfs };

    auto loadResult = QuestSetLoader( str::String( inVirtualPath ), ctx );
    if ( !loadResult ) return BoolResult::Err( loadResult.Error() );

    m_QuestSet = std::move( loadResult ).Value();
    m_Instancies.clear();

    // Stage and progress are set by Start
    for ( std::size_t ii = 0; ii < m_QuestSet.m_Quests.size(); ++ii )
    {
        QuestDef& def = m_QuestSet.m_Quests[ii];
        def.m_Instance = ii;
        m_Instancies.push_back( QuestInstance{ &def, QuestState::Available, k_NullStageNext, {} } );
    }

    return BoolResult::Ok();
}

asge::game::quest::QuestInstance const*
asge::game::quest::QuestManager::Find( str::StringView inQuestId ) const noexcept
{
    QuestDef const* def = m_QuestSet.GetQuestByName( inQuestId );
    if ( !def ) return nullptr;

    return &m_Instancies[ def->m_Instance ];
}

bool asge::game::quest::QuestManager::CanStart( str::StringView inQuestId )
{
    QuestInstance const* instance = Find( inQuestId );
    if ( !instance || instance->m_State != QuestState::Available ) return false;

    QuestDef const& def = *instance->m_Quest;
    StageDef const& stage = def.m_Stages[ def.GetInitialStage() ];
    return AllHold( def.m_Prerequisites, { *instance, stage, m_QuestSet.m_Flags } );
}

asge::BoolResult asge::game::quest::QuestManager::Start(str::StringView inQuestId)
{
    QuestDef const* def = m_QuestSet.GetQuestByName( inQuestId );
    if ( !def )
        return Fail( Manager_NoSuchQuest, str::String(inQuestId) );
    
    QuestInstance& instance = m_Instancies[def->m_Instance];

    // No repeatable quest until Phase 4
    if ( instance.m_State == QuestState::Locked )
        return Fail( Manager_LockedQuest, str::String(inQuestId) );

    if ( instance.m_State != QuestState::Available ) return BoolResult::Ok();

    if ( !CanStart( inQuestId ) ) return Fail( Manager_LockedQuest, str::String(inQuestId) );

    StageId const initial = def->GetInitialStage();
    StageDef const& stage = def->m_Stages[ initial ];

    instance.m_Stage = initial;
    instance.m_State = QuestState::Active;
    instance.m_Progress.assign( stage.m_Objectives.size(), 0 );

    for ( std::size_t const index : def->m_Excludes )
    {
        QuestInstance& rival = m_Instancies[index];
        if ( rival.m_State == QuestState::Available ) rival.m_State = QuestState::Locked;
    }

    m_OnQuestEntered.Emit( { instance, stage, m_QuestSet.m_Flags } );
    EnterStage( instance, stage );

    return BoolResult::Ok();
}

asge::formats::xml::XMLNode asge::game::quest::QuestManager::SaveProgress() const
{
    XMLNode root( k_SaveRoot );

    WriteFlags( m_QuestSet.m_Flags, root );
    for ( QuestInstance const& instance : m_Instancies ) WriteQuest( instance, root );

    return root;
}

asge::BoolResult asge::game::quest::QuestManager::LoadProgress( formats::xml::XMLNode const& inSave )
{
    if ( StringView( inSave.Name() ) != k_SaveRoot )
        return InvalidSave( "expected " + str::String( k_SaveRoot ) + " got " + inSave.Name() );

    // Read into reset copies, so a bad save changes nothing
    FlagStore flags = m_QuestSet.m_Flags;
    // ponytail: every flag defaults to false; keep the declared defaults if the XML gains them
    for ( FlagId id = 0; id < flags.Count(); ++id ) flags.Set( id, false );

    std::vector<QuestInstance> instances = m_Instancies;
    for ( QuestInstance& instance : instances ) instance = { instance.m_Quest };

    std::vector<bool> seen( instances.size(), false );

    for ( XMLNode const& node : inSave )
    {
        if ( StringView( node.Name() ) == k_SaveFlag )
        {
            if ( auto r = ReadFlag( node, flags ); !r ) return r;
            continue;
        }

        if ( StringView( node.Name() ) != k_SaveQuest ) return InvalidSave( "unexpected " + node.Name() );

        auto const* id = node.Find( "id" );
        if ( !id ) return InvalidSave( "Quest.id" );

        QuestDef const* def = m_QuestSet.GetQuestByName( id->Value() );
        if ( !def ) return Fail( Manager_NoSuchQuest, str::String( id->Value() ) );

        if ( seen[ def->m_Instance ] ) return InvalidSave( def->m_Id + " saved twice" );
        seen[ def->m_Instance ] = true;

        if ( auto r = ReadQuest( node, instances[ def->m_Instance ] ); !r ) return r;
    }

    m_QuestSet.m_Flags = std::move( flags );
    // Element-wise: a running callback may still refer to an instance
    std::ranges::move( instances, m_Instancies.begin() );

    return BoolResult::Ok();
}

asge::game::quest::QuestManager::HookConnection
asge::game::quest::QuestManager::ConnectOnQuestEntered(HookCallback inCallback, std::shared_ptr<void> inToken)
{
    return m_OnQuestEntered.Connect( std::move( inCallback ), std::move( inToken ) );
}

asge::game::quest::QuestManager::HookConnection
asge::game::quest::QuestManager::ConnectOnQuestStageEntered(HookCallback inCallback, std::shared_ptr<void> inToken)
{
    return m_OnQuestStageEntered.Connect( std::move( inCallback ), std::move( inToken ) );
}

asge::game::quest::QuestManager::HookConnection
asge::game::quest::QuestManager::ConnectOnQuestStageCompleted(HookCallback inCallback, std::shared_ptr<void> inToken)
{
    return m_OnQuestStageCompleted.Connect( std::move( inCallback ), std::move( inToken ) );
}

asge::game::quest::QuestManager::HookConnection
asge::game::quest::QuestManager::ConnectOnQuestCompleted(HookCallback inCallback, std::shared_ptr<void> inToken)
{
    return m_OnQuestCompleted.Connect( std::move( inCallback ), std::move( inToken ) );
}

asge::game::quest::QuestManager::HookConnection
asge::game::quest::QuestManager::ConnectOnQuestFailed(HookCallback inCallback, std::shared_ptr<void> inToken)
{
    return m_OnQuestFailed.Connect( std::move( inCallback ), std::move( inToken ) );
}
