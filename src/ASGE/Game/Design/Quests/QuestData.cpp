#include "QuestData.hpp"

asge::game::quest::FlagId asge::game::quest::FlagStore::Declare(str::StringView inName, bool inDefault)
{
    if( m_FlagNames.contains( inName ) ) return k_InvalidFlag;

    FlagId const id = static_cast<FlagId>( m_Names.size() );
    m_Names.emplace_back( inName );
    m_Values.push_back( inDefault );
    m_FlagNames.emplace( m_Names.back(), id );
    return id;
}

asge::game::quest::FlagId asge::game::quest::FlagStore::Find(str::StringView inFlagName) const noexcept
{
    auto it = m_FlagNames.find( inFlagName );
    if ( it == m_FlagNames.end() ) return k_InvalidFlag;
    return it->second;
}

asge::str::StringView asge::game::quest::FlagStore::NameOf(FlagId inId) const noexcept
{
    return inId < m_Names.size() ? str::StringView( m_Names[ inId ] ) : str::StringView{};
}

bool asge::game::quest::FlagStore::GetByName(str::StringView inFlagName) const noexcept
{
    FlagId flagId = Find( inFlagName );
    return Get( flagId );
}

bool asge::game::quest::FlagStore::Get(FlagId inId) const noexcept
{
    if ( inId >= m_Names.size() ) return false;
    return m_Values[inId];
}

void asge::game::quest::FlagStore::Set(FlagId inId, bool inValue) noexcept
{
    if ( inId >= m_Names.size() ) return;
    m_Values[inId] = inValue;
}

std::size_t asge::game::quest::FlagStore::Count() const noexcept
{
    return m_Names.size();
}

asge::game::quest::QuestDef const * 
asge::game::quest::QuestSet::GetQuestByName(str::StringView inQuestName) const noexcept
{
    auto it = m_QuestLookup.find( inQuestName );
    if ( it == m_QuestLookup.end() ) return nullptr;
    return &m_Quests[it->second];
}

asge::game::quest::StageId asge::game::quest::QuestDef::GetInitialStage() const noexcept
{
    for ( StageId ii = 0; ii < static_cast<StageId>(m_Stages.size()); ++ii )
    {
        if ( m_Stages[ii].m_Initial ) return ii;
    }
    
    return k_NullStageNext;
}
