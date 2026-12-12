#pragma once

#include <cstdint>
#include <vector>
#include <limits>
#include <utility>
#include <optional>

#include <ASGE/Core/Strings.hpp>

namespace asge::game::quest
{

using StageId = std::uint32_t;
using FlagId  = std::uint32_t;
    
/**
 * @brief One objective of a stage, as loaded from a quest's XML definition.
 *
 * Progresses when a registered event named m_Type is emitted and matches
 * every filter in m_Filters; completes after m_Count matches. Optional objectives do not
 * count toward completing their stage.
 */
struct ObjectiveDef
{
    using Filters = std::vector<std::pair<str::String, str::String>>;

    str::String   m_Id;      // Objective id, unique within its quest
    str::String   m_Type;    // Registered event name that advances it
    Filters       m_Filters; // (field, value) pairs the event must match

    // Optional attributes
    std::uint32_t m_Count   {1};     // Matches needed to complete
    bool          m_Optional{false}; // Excluded from stage completion
};

/** @brief Sentinel for StageDef::m_Next: the stage has no successor. */
inline constexpr StageId k_NullNext = std::numeric_limits<std::uint32_t>::max();
inline constexpr FlagId  k_InvalidFlag = std::numeric_limits<std::uint32_t>::max();

/**
 * @brief One stage of a quest: a set of objectives and the stage that follows.
 *
 * The stage completes when all its non-optional objectives are complete;
 * the quest then moves to m_Next, or ends if the stage is final.
 */
struct StageDef
{
    str::String                 m_Name;        // Stage name
    str::String                 m_Description; // Text shown to the player
    std::vector<ObjectiveDef>   m_Objectives;  // Objectives to complete

    StageId         m_Next    {k_NullNext}; // Index of the next stage in QuestDef::m_Stages
    bool            m_Final   {false};      // Completing it completes the quest
    bool            m_Initial {false};      // The stage the quest starts in
};

/**
 * @brief A whole quest definition: its id, title and stages.
 *
 * Built by the XML loader; stages refer to each other by index into
 * m_Stages.
 */
struct QuestDef
{
    str::String           m_Id;     // Unique quest id
    str::String           m_Title;  // Title shown to the player
    std::vector<StageDef> m_Stages; // Every stage of the quest

    // Runtime
    std::size_t m_Instance{0}; // The position of the quest instance

    inline StageId GetInitialStage() const noexcept
    {
        for ( StageId ii = 0; ii < static_cast<StageId>(m_Stages.size()); ++ii )
        {
            if ( m_Stages[ii].m_Initial ) return ii;
        }
        
        return k_NullNext;
    }
};

enum class QuestState { Locked, Available, Active, Completed, Failed };

struct QuestSet
{
    std::vector<bool>                  m_Flags;       // All the flags defined by the quest set
    str::StringMapLookup<FlagId>       m_FlagNames;   // All flag names
    std::vector<QuestDef>              m_Quests;      // All the quest definition vector
    str::StringMapLookup<std::size_t>  m_QuestLookup; // Quest lookup table

    FlagId GetFlagId( str::StringView inFlagName ) const noexcept;
    std::optional<bool> GetFlagByName( str::StringView inFlagName ) const noexcept;
    QuestDef const* GetQuestByName( str::StringView inQuestName ) const noexcept;
};

}
