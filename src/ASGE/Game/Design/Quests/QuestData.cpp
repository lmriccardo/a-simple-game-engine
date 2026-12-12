#include "QuestData.hpp"

asge::game::quest::FlagId asge::game::quest::QuestSet::GetFlagId(str::StringView inFlagName) const noexcept
{
    auto it = m_FlagNames.find( inFlagName );
    if ( it == m_FlagNames.end() ) return k_InvalidFlag;
    return it->second;
}

std::optional<bool> asge::game::quest::QuestSet::GetFlagByName(str::StringView inFlagName) const noexcept
{
    FlagId flagId = GetFlagId( inFlagName );
    if ( flagId == k_InvalidFlag) return std::nullopt;
    return m_Flags[flagId];
}

asge::game::quest::QuestDef const * 
asge::game::quest::QuestSet::GetQuestByName(str::StringView inQuestName) const noexcept
{
    auto it = m_QuestLookup.find( inQuestName );
    if ( it == m_QuestLookup.end() ) return nullptr;
    return &m_Quests[it->second];
}
