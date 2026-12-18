#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ASGE/Core/Errors.hpp>
#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Formats/XML/XML.hpp>
#include <ASGE/Core/Meta/RTTI/RTTI.hpp>
#include <ASGE/Game/Design/Quests/QuestCatalog.hpp>
#include <ASGE/Game/Design/Quests/QuestEventRegistry.hpp>

/** @brief Attribute (name, value) pairs of an element that the editor does not interpret. */
using QuestAttrs = std::vector<std::pair<std::string, std::string>>;

/** @brief A condition element: Flag, Condition, QuestCompleted, Not, AnyOf... with its children. */
struct QuestCondDoc
{
    std::string               m_Kind;     // Element name
    QuestAttrs                m_Attrs;    // Its attributes
    std::vector<QuestCondDoc> m_Children; // Nested conditions (Not, AllOf, AnyOf)
};

/** @brief One <Objective> of a stage. */
struct QuestObjectiveDoc
{
    std::string   m_Id;               // Objective id
    std::string   m_Type;             // Event name
    std::uint32_t m_Count    = 1;     // Matches needed
    bool          m_Optional = false; // Does not block the stage
    QuestAttrs    m_Filters;          // Every other attribute
};

/** @brief One step of a stage's OnEnter: SetFlag or Action. */
struct QuestStepDoc
{
    std::string m_Kind;  // Element name
    QuestAttrs  m_Attrs; // Its attributes
};

/** @brief One <Transition> of a stage. */
struct QuestTransitionDoc
{
    std::string               m_Goto;       // Target stage id
    std::vector<QuestCondDoc> m_Conditions; // All must hold
};

/** @brief One <Stage> of a quest. */
struct QuestStageDoc
{
    std::string                     m_Id;                 // Stage id
    std::string                     m_Next;               // Default next stage id; empty = none
    bool                            m_Initial = false;    // Where the quest starts
    bool                            m_Final   = false;    // Completes the quest
    std::string                     m_Description;        // Text shown to the player
    std::vector<QuestObjectiveDoc>  m_Objectives;         // Things to do
    std::vector<QuestStepDoc>       m_OnEnter;            // Run when the stage starts
    std::vector<QuestTransitionDoc> m_Transitions;        // Checked in order
};

/** @brief One <Event> of a quest's FailIf. */
struct QuestFailEventDoc
{
    std::string m_Type;    // Event name
    QuestAttrs  m_Filters; // Every other attribute
};

/**
 * @brief The editor's own copy of a quest file.
 *
 * Plain data edited freely, by name. The engine's loader is the only judge of
 * what is valid, so a half-finished quest still opens.
 */
struct QuestDoc
{
    std::string                    m_Id;            // Quest id
    std::string                    m_Title;         // Quest title
    std::vector<QuestCondDoc>      m_Prerequisites; // All must hold to start
    std::vector<std::string>       m_Excludes;      // Quests locked when this one starts
    std::vector<QuestFailEventDoc> m_FailIf;        // Events that fail the quest
    std::vector<QuestStageDoc>     m_Stages;        // Stages in document order
};

/** @brief One <Quest> entry of a quest set. */
struct QuestRefDoc
{
    std::string m_Name; // Quest name
    std::string m_Path; // Virtual path of its file
};

/** @brief The editor's own copy of a quest set file. */
struct QuestSetDoc
{
    std::vector<std::string> m_Flags;  // Flag names
    std::vector<QuestRefDoc> m_Quests; // Quests in document order
};

/** @brief An event, action or condition type of the game module. */
struct QuestTypeDoc
{
    std::string              m_Name;   // Type name, without namespaces
    std::vector<std::string> m_Fields; // Event filters, or action/condition arguments
    std::vector<asge::rtti::TypeId> m_FieldTypes = {}; // Type of each field; may be shorter, then unchecked
};

/** @brief The quest types the game module registers. */
struct QuestTypesDoc
{
    std::vector<QuestTypeDoc> m_Events;     // Every other type
    std::vector<QuestTypeDoc> m_Actions;    // Derived from quest::Action
    std::vector<QuestTypeDoc> m_Conditions; // Derived from quest::Condition
};

/**
 * @brief Loads the game module at inPath, lists its quest types and unloads it.
 *
 * Fails if the module cannot be loaded.
 */
[[nodiscard]] asge::Result<QuestTypesDoc> ReadModuleTypes( std::filesystem::path const& inPath );

/**
 * @brief Answers the loader's questions from the module's types.
 *
 * Values are checked against the engine's built-in filter types; fields of any
 * other type accept any text. Action and condition ids are positions in the
 * lists. inTypes must outlive it.
 */
class DocCatalog : public asge::game::quest::QuestCatalog
{
    QuestTypesDoc const&                  m_Types;   // The types answered from
    asge::events::EventBus                m_Bus;     // Only so the registry can exist
    asge::game::quest::QuestEventRegistry m_Filters; // Built-in filter types only

    bool FieldAccepts( std::vector<QuestTypeDoc> const& inTypes, std::size_t inId,
                       std::string_view inName, std::string_view inValue ) const;

public:
    explicit DocCatalog( QuestTypesDoc const& inTypes ) : m_Types( inTypes ), m_Filters( m_Bus ) {}

    bool HasEvent( std::string const& inEventName ) const noexcept override;
    bool HasEventField( std::string const& inEventName, std::string_view inField ) const noexcept override;
    bool IsValidFilter( std::string const& inEventName, std::string_view inField,
                        std::string_view inValue ) const override;
    std::size_t FindActionId( std::string_view inName ) const noexcept override;
    std::size_t FindConditionId( std::string_view inName ) const noexcept override;
    bool IsValidActionArg( std::size_t inId, std::string_view inName, std::string_view inValue ) const override;
    bool IsValidConditionArg( std::size_t inId, std::string_view inName, std::string_view inValue ) const override;
};

/**
 * @brief Reads a quest set XML file into the editor's model.
 *
 * Does not judge the content. Fails only if the file cannot be read or parsed.
 */
[[nodiscard]] asge::Result<QuestSetDoc> ReadQuestSet( std::filesystem::path const& inPath );

/**
 * @brief Reads a quest XML file into the editor's model; same rules as ReadQuestSet.
 */
[[nodiscard]] asge::Result<QuestDoc> ReadQuest( std::filesystem::path const& inPath );

/** @brief Builds the XML tree of a quest set; empty values are left out so the engine reports them. */
[[nodiscard]] asge::formats::xml::XMLNode BuildQuestSetXml( QuestSetDoc const& inDoc );

/** @brief Builds the XML tree of a quest; empty values are left out so the engine reports them. */
[[nodiscard]] asge::formats::xml::XMLNode BuildQuestXml( QuestDoc const& inDoc );

/**
 * @brief Checks a quest with the engine's loader.
 *
 * Names and flags come from inSet and events, actions and conditions from
 * inTypes. The loader stops at the first error, so there is one per quest.
 */
[[nodiscard]] asge::BoolResult ValidateQuest(
    QuestSetDoc const& inSet, QuestTypesDoc const& inTypes, QuestDoc const& inQuest );
