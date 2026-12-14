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

constexpr std::array<std::pair<StringView, QuestState>, 5> k_StateNames = { {
    { "Locked",    QuestState::Locked    },
    { "Available", QuestState::Available },
    { "Active",    QuestState::Active    },
    { "Completed", QuestState::Completed },
    { "Failed",    QuestState::Failed    },
} };

/**
 * @brief The save-file name of inState.
 */
StringView StateName( QuestState inState ) noexcept
{
    return std::ranges::find( k_StateNames, inState, &std::pair<StringView, QuestState>::second )->first;
}

/**
 * @brief The state saved as inName; nullopt for an unknown name.
 */
std::optional<QuestState> StateFromName( StringView inName ) noexcept
{
    auto it = std::ranges::find( k_StateNames, inName, &std::pair<StringView, QuestState>::first );
    if ( it == k_StateNames.end() ) return std::nullopt;
    return it->second;
}

/**
 * @brief A quest's runtime state read from a save, applied once the whole save is valid.
 */
struct SavedQuest
{
    std::size_t                m_Instance; // Index into QuestManager::m_Instancies
    QuestState                 m_State;    // Saved state
    StageId                    m_Stage;    // Saved stage; k_NullStageNext if not started
    std::vector<std::uint32_t> m_Progress; // Saved counters of that stage
};

/**
 * @brief Builds a failed result of type R carrying Manager_InvalidSave and a detail.
 */
template<typename R>
R InvalidSave( asge::str::String inDetail )
{
    return R::Err( make_error_code( Manager_InvalidSave ), std::move( inDetail ) );
}

/**
 * @brief Reads one saved quest against its definition.
 */
asge::Result<SavedQuest> ReadSavedQuest( XMLNode const& inNode, QuestDef const& inDef )
{
    using RetType = asge::Result<SavedQuest>;
    asge::str::String const& questId = inDef.m_Id;

    auto const* stateAttr = inNode.Find( "state" );
    auto const  state     = stateAttr ? StateFromName( stateAttr->Value() ) : std::nullopt;
    if ( !state ) return InvalidSave<RetType>( questId + ".state" );

    SavedQuest saved{ inDef.m_Instance, *state, k_NullStageNext, {} };
    if ( *state == QuestState::Locked || *state == QuestState::Available ) return RetType::Ok( std::move( saved ) );

    auto const* stageAttr = inNode.Find( "stage" );
    if ( !stageAttr ) return InvalidSave<RetType>( questId + ".stage" );

    auto stageIt = std::ranges::find( inDef.m_Stages, stageAttr->Value(), &StageDef::m_Name );
    if ( stageIt == inDef.m_Stages.end() )
        return InvalidSave<RetType>( questId + ".stage=\"" + asge::str::String( stageAttr->Value() ) + "\"" );

    auto const& objectives = stageIt->m_Objectives;
    saved.m_Stage = static_cast<StageId>( stageIt - inDef.m_Stages.begin() );
    saved.m_Progress.assign( objectives.size(), 0 );

    for ( XMLNode const& objectiveNode : inNode )
    {
        if ( StringView( objectiveNode.Name() ) != k_SaveObjective )
            return InvalidSave<RetType>( questId + ": unexpected " + objectiveNode.Name() );

        auto const* idAttr = objectiveNode.Find( "id" );
        auto objectiveIt = idAttr
            ? std::ranges::find( objectives, idAttr->Value(), &ObjectiveDef::m_Id )
            : objectives.end();
        if ( objectiveIt == objectives.end() ) return InvalidSave<RetType>( questId + ": unknown objective" );

        asge::str::String const progressDetail = questId + "." + objectiveIt->m_Id + ".progress";

        auto const* progressAttr = objectiveNode.Find( "progress" );
        if ( !progressAttr ) return InvalidSave<RetType>( progressDetail );

        auto const progress = progressAttr->AsUInt();
        if ( !progress ) return InvalidSave<RetType>( progressDetail );

        saved.m_Progress[ objectiveIt - objectives.begin() ] = std::min( progress.Value(), objectiveIt->m_Count );
    }

    return RetType::Ok( std::move( saved ) );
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
        else if ( auto const* callback = m_Registry.FindAction( std::get<Action>( step ).m_Action ) )
        {
            (*callback)( context );
        }
    }

    m_Registry.m_OnQuestStageEntered.Emit( context );
    if ( inStage.m_Final ) m_Registry.m_OnQuestCompleted.Emit( context );
}

void asge::game::quest::QuestManager::AdvanceStage( QuestInstance& ioInstance ) noexcept
{
    auto const& stages = ioInstance.m_Quest->m_Stages;

    ioInstance.m_Stage = stages[ ioInstance.m_Stage ].m_Next;
    ioInstance.m_Progress.assign( stages[ ioInstance.m_Stage ].m_Objectives.size(), 0 );

    if ( stages[ ioInstance.m_Stage ].m_Final ) ioInstance.m_State = QuestState::Completed;
}

void asge::game::quest::QuestManager::HandleQuestEvent(
    str::String const &inEventName, reflect::ObjectRef inObjRef)
{
    // Run OnEnter and hooks only after the loop: an event emitted by them must
    // not move a quest that has yet to see this one
    struct Advance { std::size_t m_Instance; StageId m_From; StageId m_To; };
    std::vector<Advance> advanced;

    for ( QuestInstance& instance : m_Instancies )
    {
        if ( instance.m_State != QuestState::Active ) continue;

        // For all objective of the current stage compute check filters
        StageDef const& qStage = instance.m_Quest->m_Stages[instance.m_Stage];
        bool progressed { false };
        for ( std::size_t ii = 0; ii < qStage.m_Objectives.size(); ++ii )
        {
            ObjectiveDef const& sObjective = qStage.m_Objectives[ii];
            std::uint32_t&      progress   = instance.m_Progress[ii];

            if ( progress >= sObjective.m_Count ) continue; // Already completed
            if ( !m_Registry.Matches( sObjective, inEventName, inObjRef ) ) continue;

            ++progress;
            progressed = true;
        }

        if ( progressed && IsStageComplete(instance) )
        {
            StageId const from = instance.m_Stage;
            AdvanceStage( instance );
            advanced.push_back( { instance.m_Quest->m_Instance, from, instance.m_Stage } );
        }
    }

    for ( auto const& [ index, from, to ] : advanced )
    {
        QuestInstance const& instance = m_Instancies[index];
        auto const& stages = instance.m_Quest->m_Stages;

        m_Registry.m_OnQuestStageCompleted.Emit( { instance, stages[from], m_QuestSet.m_Flags } );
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

    instance.m_Stage = def->GetInitialStage();
    instance.m_State = QuestState::Active;

    std::size_t nObjectives = def->m_Stages[ instance.m_Stage ].m_Objectives.size();
    instance.m_Progress.assign( nObjectives, 0 );

    StageDef const& stage = def->m_Stages[ instance.m_Stage ];
    m_Registry.m_OnQuestEntered.Emit( { instance, stage, m_QuestSet.m_Flags } );
    EnterStage( instance, stage );

    return BoolResult::Ok();
}

asge::formats::xml::XMLNode asge::game::quest::QuestManager::SaveProgress() const
{
    XMLNode root( k_SaveRoot );

    FlagStore const& flags = m_QuestSet.m_Flags;
    for ( FlagId id = 0; id < flags.Count(); ++id )
    {
        XMLNode& flagNode = root.AddChild();
        flagNode.SetName( k_SaveFlag );
        (void)flagNode.AddAttribute( "name", flags.NameOf( id ) );
        (void)flagNode.AddAttribute( "value", flags.Get( id ) ? "true" : "false" );
    }

    for ( QuestDef const& def : m_QuestSet.m_Quests )
    {
        auto const&          id       = def.m_Id;
        QuestInstance const& instance = m_Instancies[ def.m_Instance ];

        // Attributes cannot fail here: names are fixed and unique, values are non-empty
        XMLNode& questNode = root.AddChild();
        questNode.SetName( k_SaveQuest );
        (void)questNode.AddAttribute( "id", id );
        (void)questNode.AddAttribute( "state", StateName( instance.m_State ) );

        if ( instance.m_Stage == k_NullStageNext ) continue;

        StageDef const& stage = def.m_Stages[ instance.m_Stage ];
        (void)questNode.AddAttribute( "stage", stage.m_Name );

        for ( std::size_t i = 0; i < stage.m_Objectives.size(); ++i )
        {
            XMLNode& objectiveNode = questNode.AddChild();
            objectiveNode.SetName( k_SaveObjective );
            (void)objectiveNode.AddAttribute( "id", stage.m_Objectives[i].m_Id );
            (void)objectiveNode.AddAttribute( "progress", std::to_string( instance.m_Progress[i] ) );
        }
    }

    return root;
}

asge::BoolResult asge::game::quest::QuestManager::LoadProgress( formats::xml::XMLNode const& inSave )
{
    if ( StringView( inSave.Name() ) != k_SaveRoot )
        return InvalidSave<BoolResult>( "expected " + str::String( k_SaveRoot ) + " got " + inSave.Name() );

    // Read everything first, so a bad save changes nothing
    std::vector<SavedQuest> savedQuests;
    std::vector<std::pair<FlagId, bool>> savedFlags;

    for ( XMLNode const& questNode : inSave )
    {
        if ( StringView( questNode.Name() ) == k_SaveFlag )
        {
            auto const* name  = questNode.Find( "name" );
            auto const* value = questNode.Find( "value" );
            if ( !name || !value ) return InvalidSave<BoolResult>( "Flag needs name and value" );

            FlagId const id = m_QuestSet.m_Flags.Find( name->Value() );
            auto const flag = value->AsBool();
            if ( id == k_InvalidFlag || !flag )
                return InvalidSave<BoolResult>( "flag " + str::String( name->Value() ) );

            savedFlags.emplace_back( id, flag.Value() );
            continue;
        }

        if ( StringView( questNode.Name() ) != k_SaveQuest )
            return InvalidSave<BoolResult>( "unexpected " + questNode.Name() );

        auto const* idAttr = questNode.Find( "id" );
        if ( !idAttr ) return InvalidSave<BoolResult>( "Quest.id" );

        QuestDef const* def = m_QuestSet.GetQuestByName( idAttr->Value() );
        if ( !def ) return Fail( Manager_NoSuchQuest, str::String( idAttr->Value() ) );

        bool const duplicate = std::ranges::contains( savedQuests, def->m_Instance, &SavedQuest::m_Instance );
        if ( duplicate ) return InvalidSave<BoolResult>( def->m_Id + " saved twice" );

        auto saved = ReadSavedQuest( questNode, *def );
        if ( !saved ) return BoolResult::Err( saved.Error() );

        savedQuests.push_back( std::move( saved ).Value() );
    }

    // ponytail: every flag defaults to false; keep the declared defaults if the XML gains them
    for ( FlagId id = 0; id < m_QuestSet.m_Flags.Count(); ++id )
        m_QuestSet.m_Flags.Set( id, false );
    for ( auto const& [ id, value ] : savedFlags )
        m_QuestSet.m_Flags.Set( id, value );

    // Quests missing from the save start over as Available
    for ( QuestInstance& instance : m_Instancies )
    {
        instance.m_State = QuestState::Available;
        instance.m_Stage = k_NullStageNext;
        instance.m_Progress.clear();
    }

    for ( SavedQuest& saved : savedQuests )
    {
        QuestInstance& instance = m_Instancies[ saved.m_Instance ];
        instance.m_State    = saved.m_State;
        instance.m_Stage    = saved.m_Stage;
        instance.m_Progress = std::move( saved.m_Progress );
    }

    return BoolResult::Ok();
}
