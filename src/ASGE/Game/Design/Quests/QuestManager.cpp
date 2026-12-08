#include "QuestManager.hpp"

#include "QuestLoader.hpp"

#include <ASGE/Core/Functools.hpp>

using enum asge::errors::QuestError;

namespace
{

asge::BoolResult Fail( asge::errors::QuestError inE, asge::str::StringCRef inD )
{
    return asge::BoolResult::Err( make_error_code( inE ), inD );
}

}

bool asge::game::quest::QuestManager::IsStageComplete(QuestInstance const &inInstance) const noexcept
{
    auto const& objectives = inInstance.m_QuestRef.m_Stages[ inInstance.m_Stage ].m_Objectives;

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

void asge::game::quest::QuestManager::AdvanceStage( QuestInstance& ioInstance ) noexcept
{
    auto const& stages = ioInstance.m_QuestRef.m_Stages;

    ioInstance.m_Stage = stages[ ioInstance.m_Stage ].m_Next;
    ioInstance.m_Progress.assign( stages[ ioInstance.m_Stage ].m_Objectives.size(), 0 );

    if ( stages[ ioInstance.m_Stage ].m_Final ) ioInstance.m_State = QuestState::Completed;
}

void asge::game::quest::QuestManager::HandleQuestEvent(
    str::String const &inEventName, reflect::ObjectRef inObjRef) noexcept
{
    for ( QuestInstance& instance : m_Instancies )
    {
        if ( instance.m_State != QuestState::Active ) continue;

        // For all objective of the current stage compute check filters
        StageDef const& qStage = instance.m_QuestRef.m_Stages[instance.m_Stage];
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
            AdvanceStage( instance );
    }
}

asge::game::quest::QuestManager::QuestManager(VirtualFileSystemRef inVfs, EventBusRef inBus)
    : m_Registry(inBus), m_Vfs(inVfs), m_Alive( std::make_shared<char>() )
{
    // Here the manager must connect to the OnEvent of the registry.
    m_Registry.OnEvent.Connect( functools::MakeCallback( &QuestManager::HandleQuestEvent, this ), m_Alive);
}

asge::BoolResult asge::game::quest::QuestManager::LoadQuest(str::StringView inVirtualPath) 
{
    auto r = m_Vfs.Resolve( inVirtualPath );
    if ( !r ) return BoolResult::Err( r.Error() );

    auto loadResult = Loader( r.Value(), m_Registry );
    if ( !loadResult ) return BoolResult::Err( loadResult.Error() );
    
    QuestDef questDef = std::move( loadResult ).Value();
    if ( m_Quests.find(questDef.m_Id) != m_Quests.end() )
        return Fail( Manager_DuplicatedQuestId, questDef.m_Id);

    auto [it, _] = m_Quests.emplace( questDef.m_Id, std::move(questDef) );
    it->second.m_Instance = m_Instancies.size();

    // Stage and progress are set by Start
    m_Instancies.push_back( QuestInstance{ it->second, QuestState::Available, k_NullNext, {} } );
    
    return BoolResult::Ok();
}

asge::game::quest::QuestManager::QuestInstance const*
asge::game::quest::QuestManager::Find( str::StringView inQuestId ) const noexcept
{
    auto questIt = m_Quests.find( inQuestId );
    if ( questIt == m_Quests.end() ) return nullptr;

    return &m_Instancies[ questIt->second.m_Instance ];
}

asge::BoolResult asge::game::quest::QuestManager::Start(str::StringView inQuestId) noexcept
{
    auto questIt = m_Quests.find( inQuestId );
    if ( questIt == m_Quests.end() )
        return Fail( Manager_NoSuchQuest, str::String(inQuestId) );
    
    QuestInstance& instance = m_Instancies[questIt->second.m_Instance];

    // No repeatable quest until Phase 4
    if ( instance.m_State == QuestState::Locked )
        return Fail( Manager_LockedQuest, str::String(inQuestId) );

    if ( instance.m_State != QuestState::Available ) return BoolResult::Ok();

    instance.m_Stage = questIt->second.GetInitialStage();
    instance.m_State = QuestState::Active;

    std::size_t nObjectives = questIt->second.m_Stages[ instance.m_Stage ].m_Objectives.size();
    instance.m_Progress.assign( nObjectives, 0 );

    return BoolResult::Ok();
}