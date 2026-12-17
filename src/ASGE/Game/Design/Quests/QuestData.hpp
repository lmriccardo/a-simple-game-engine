#pragma once

#include <cstdint>
#include <vector>
#include <limits>
#include <utility>
#include <variant>
#include <optional>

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
 * @brief Where a quest is in its lifecycle.
 */
enum class QuestState { Locked, Available, Active, Completed, Failed };

/**
 * @brief How a condition group combines its children.
 */
enum class GroupType { All, Any };

/**
 * @brief The name of inState, as written in quest files and saves.
 */
str::StringView StateName( QuestState inState ) noexcept;

/**
 * @brief The state named inName; nullopt for an unknown name.
 */
std::optional<QuestState> StateFromName( str::StringView inName ) noexcept;

/**
 * @brief The named boolean world flags of a quest set.
 */
class FlagStore
{
    std::vector<bool>            m_Values;      // All the flags defined by the quest set
    str::StringMapLookup<FlagId> m_FlagNames;   // Names -> id mapping
    std::vector<str::String>     m_Names;       // For id -> name mapping
public:
    /**
     * @brief Adds a flag and returns its id.
     *
     * k_InvalidFlag if the name is already declared.
     */
    FlagId Declare( str::StringView inName, bool inDefault=false );
    /**
     * @brief Id of the flag named inFlagName; k_InvalidFlag if unknown.
     */
    FlagId Find( str::StringView inFlagName ) const noexcept;
    /**
     * @brief Name of flag inId; empty if unknown.
     */
    str::StringView NameOf( FlagId inId ) const noexcept;
    /**
     * @brief Value of the flag named inFlagName; false if unknown.
     */
    bool GetByName( str::StringView inFlagName ) const noexcept;
    /**
     * @brief Value of flag inId; false if unknown.
     */
    bool Get( FlagId inId ) const noexcept;
    /**
     * @brief Sets flag inId; an unknown id is ignored.
     */
    void Set( FlagId inId, bool inValue ) noexcept;
    /**
     * @brief Number of declared flags.
     */
    std::size_t Count() const noexcept;
};

/**
 * @brief One objective of a stage.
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

/**
 * @brief A <SetFlag> step of a stage's OnEnter.
 *
 * The loader resolves m_Name to m_Id.
 */
struct FlagChange
{
    str::String m_Name;                     // The name of the flag
    FlagId      m_Id     { k_InvalidFlag }; // The id of the flag that will be set
    bool        m_Value  { true };          // The value put into the flag
};

/** @brief (name, value) attributes of an <Action> or <Condition>. */
using QuestArgs = std::vector<std::pair<str::String, str::String>>;

/**
 * @brief An <Action> step of a stage's OnEnter: a registered action.
 */
struct ActionStep
{
    ActionId  m_Action { k_InvalidIndex }; // Id in the registry
    QuestArgs m_Args;                      // Its arguments
};

/**
 * @brief One OnEnter step.
 */
using ActionDef = std::variant<FlagChange, ActionStep>;

/**
 * @brief A condition on the state of a quest in the set.
 */
struct QuestStatusDef
{
    std::size_t m_QuestIndex { k_InvalidIndex };        // Index in QuestSet::m_Quests
    QuestState  m_Status     { QuestState::Completed }; // State it must be in
};

/**
 * @brief A condition on the value of a flag.
 */
struct FlagSetDef
{
    FlagId m_Flag  { k_InvalidFlag }; // Flag to read
    bool   m_Value { true };          // Value it must have
};

/**
 * @brief A condition answered by a callback registered by the game.
 */
struct GameConditionDef
{
    std::size_t     m_Condition { k_InvalidIndex }; // Id in the registry
    QuestArgs       m_Args;                         // Its arguments
};

struct ConditionDef;
/**
 * @brief An AllOf or AnyOf of conditions.
 */
struct ConditionGroupDef
{
    GroupType                 m_Type { GroupType::All };     // All or any
    std::vector<ConditionDef> m_Children;                    // Grouped conditions
};

/**
 * @brief One condition, possibly negated.
 */
struct ConditionDef
{
    using ConditionType = std::variant< QuestStatusDef, 
                                        FlagSetDef, 
                                        GameConditionDef, 
                                        ConditionGroupDef>;

    ConditionType m_Condition;              // What is tested
    bool          m_Negated     { false };  // Inverts the result
};

/**
 * @brief A conditional jump to another stage.
 */
struct TransitionDef
{
    std::vector<ConditionDef> m_Conditions;                        // All must hold
    StageId                   m_Target      { k_NullStageNext };   // Stage to jump to
};

/**
 * @brief One stage of a quest.
 */
struct StageDef
{
    str::String                 m_Name;        // Stage name
    str::String                 m_Description; // Text shown to the player
    std::vector<ObjectiveDef>   m_Objectives;  // Objectives to complete
    std::vector<ActionDef>      m_OnEnter;     // What runs when the quest enters this stage
    std::vector<TransitionDef>  m_Transitions; // Checked in order before m_Next

    StageId         m_Next    {k_NullStageNext}; // Index of the next stage in QuestDef::m_Stages
    bool            m_Final   {false};      // Completing it completes the quest
    bool            m_Initial {false};      // The stage the quest starts in
};

/**
 * @brief A quest definition.
 */
struct QuestDef
{
    str::String               m_Id;            // Unique quest id
    str::String               m_Title;         // Title shown to the player
    std::vector<StageDef>     m_Stages;        // Every stage of the quest
    std::vector<ConditionDef> m_Prerequisites; // All must hold to start
    std::vector<ObjectiveDef> m_FailIf;        // Any match fails it; only type and filters
    std::vector<std::size_t>  m_Excludes;      // Quests locked when it starts, by index

    // Runtime
    std::size_t m_Instance{0}; // The position of the quest instance

    /**
     * @brief Index of the initial stage; k_NullStageNext if there is none.
     */
    StageId GetInitialStage() const noexcept;
};

/**
 * @brief Everything loaded from one <QuestSet> file: its flags and quests.
 */
struct QuestSet
{
    FlagStore                          m_Flags;       // All flags defined by the quest XML file
    std::vector<QuestDef>              m_Quests;      // All the quest definition vector
    str::StringMapLookup<std::size_t>  m_QuestLookup; // Quest lookup table

    /**
     * @brief The quest with id inQuestName; nullptr if the set has none.
     */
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

/**
 * @brief What an action or lifecycle hook is given.
 *
 * Holds references into the manager: do not keep it past the call.
 */
struct QuestContext
{
    QuestInstance const& m_Instance;    // def pointer, state, current stage, progress
    StageDef const&      m_StageDef;    // the stage this hook is about (entered, completed, or the final one)
    FlagStore&           m_Flags;       // world flags

    /**
     * @brief Shortcuts to the quest definition, its id and the stage name.
     */
    inline QuestDef const&  Quest()   const { return *m_Instance.m_Quest; }
    inline str::StringView  QuestId() const { return Quest().m_Id; }
    inline str::StringView  StageName() const { return m_StageDef.m_Name; }
};

}
