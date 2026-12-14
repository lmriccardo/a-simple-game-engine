#pragma once

#include <cstdint>
#include <vector>
#include <limits>
#include <utility>
#include <variant>

#include <ASGE/Core/Strings.hpp>

namespace asge::game::quest
{

using StageId  = std::uint32_t;
using FlagId   = std::uint32_t;
using ActionId = std::size_t;

/** @brief Sentinel for StageDef::m_Next: the stage has no successor. */
inline constexpr StageId     k_NullStageNext = std::numeric_limits<std::uint32_t>::max();
inline constexpr FlagId      k_InvalidFlag   = std::numeric_limits<std::uint32_t>::max();
inline constexpr std::size_t k_InvalidIndex  = std::numeric_limits<std::size_t>::max();
    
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

struct FlagChange
{
    str::String m_Name;                     // The name of the flag
    FlagId      m_Id     { k_InvalidFlag }; // The id of the flag that will be set
    bool        m_Value  { true };          // The value put into the flag
};

struct Action { ActionId m_Action { k_InvalidIndex }; };

using ActionDef = std::variant<FlagChange, Action>;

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
    std::vector<ActionDef>      m_OnEnter;     // What runs when the quest enters this stage

    StageId         m_Next    {k_NullStageNext}; // Index of the next stage in QuestDef::m_Stages
    bool            m_Final   {false};      // Completing it completes the quest
    bool            m_Initial {false};      // The stage the quest starts in
};

enum class QuestState { Locked, Available, Active, Completed, Failed };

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

    StageId GetInitialStage() const noexcept;
};

class FlagStore
{
    std::vector<bool>            m_Values;      // All the flags defined by the quest set
    str::StringMapLookup<FlagId> m_FlagNames;   // Names -> id mapping
    std::vector<str::String>     m_Names;       // For id -> name mapping
public:
    FlagId Declare( str::StringView inName, bool inDefault=false );
    FlagId Find( str::StringView inFlagName ) const noexcept;
    str::StringView NameOf( FlagId inId ) const noexcept;
    bool GetByName( str::StringView inFlagName ) const noexcept;
    bool Get( FlagId inId ) const noexcept;
    void Set( FlagId inId, bool inValue ) noexcept;
    std::size_t Count() const noexcept;
};

struct QuestSet
{
    FlagStore                          m_Flags;       // All flags defined by the quest XML file
    std::vector<QuestDef>              m_Quests;      // All the quest definition vector
    str::StringMapLookup<std::size_t>  m_QuestLookup; // Quest lookup table

    QuestDef const* GetQuestByName( str::StringView inQuestName ) const noexcept;
};

/**
 * @brief Runtime state of one loaded quest.
 */
struct QuestInstance
{
    QuestDef const*            m_Quest {nullptr};                   // The quest definition, owned by the manager
    QuestState                 m_State { QuestState::Available };   // Current state
    StageId                    m_Stage { k_NullStageNext };         // Current stage; k_NullStageNext before Start
    std::vector<std::uint32_t> m_Progress;                          // Per-objective counters of the current stage
};

struct QuestContext
{
    QuestInstance const& m_Instance;    // def pointer, state, current stage, progress
    StageDef const&      m_StageDef;    // the stage this hook is about (entered, completed, or the final one)
    FlagStore&           m_Flags;       // world flags

    inline QuestDef const&  Quest()   const { return *m_Instance.m_Quest; }
    inline str::StringView  QuestId() const { return Quest().m_Id; }
    inline str::StringView  StageName() const { return m_StageDef.m_Name; }
};

}
