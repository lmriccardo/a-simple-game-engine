#pragma once 

#include <unordered_map>

#include "QuestData.hpp"
#include "QuestEventRegistry.hpp"
#include "QuestErrors.hpp"

#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Core/Formats/XML/XML.hpp>

namespace asge::game::quest
{

/**
 * @brief Loads quests and drives their progress from game events.
 *
 * Register events and actions through Registry() before LoadQuestSet.
 */
class QuestManager
{
    using VirtualFileSystemRef = filesystem::VirtualFileSystem const&;
    using EventBusRef = events::EventBus &;
    using HookCallback = std::function<void( QuestContext const& )>;
    using HookSignal = events::Signal<QuestContext const&>;
    using HookConnection = events::Connection<QuestContext const&>;

    QuestEventRegistry          m_Registry;     // Quest-visible events and filter types
    VirtualFileSystemRef        m_Vfs;          // Resolves quest file paths
    QuestSet                    m_QuestSet;     // Loaded flags and quest definitions
    std::vector<QuestInstance>  m_Instancies;   // One instance per loaded quest
    std::shared_ptr<void>       m_Alive;        // Lifetime token

    HookSignal  m_OnQuestEntered;          // A quest started
    HookSignal  m_OnQuestStageEntered;     // A quest entered a stage
    HookSignal  m_OnQuestStageCompleted;   // A stage was completed
    HookSignal  m_OnQuestCompleted;        // A quest completed
    HookSignal  m_OnQuestFailed;           // A quest failed

    /**
     * @brief True when every non-optional objective of the instance's current stage reached its count.
     */
    bool IsStageComplete( QuestInstance const& inInstance ) const noexcept;

    /**
     * @brief Runs inStage's OnEnter, then the stage hooks.
     *
     * Actions and hooks must not call LoadQuestSet.
     */
    void EnterStage( QuestInstance const& inInstance, StageDef const& inStage );

    /**
     * @brief True if inCondition currently holds.
     */
    bool Holds( ConditionDef const& inCondition, QuestContext const& inContext ) const;

    /**
     * @brief True if every condition currently holds; true for none.
     */
    bool AllHold( std::vector<ConditionDef> const& inConditions, QuestContext const& inContext ) const;

    /**
     * @brief The stage that follows the instance's completed one.
     *
     * The first transition that holds, else the stage's next.
     */
    StageId NextStage( QuestInstance const& inInstance );

    /**
     * @brief Adds one to every objective of the current stage the event matches.
     *
     * True if any progressed.
     */
    bool CountEvent( QuestInstance& ioInstance, str::String const& inEventName, reflection::ConstObjectRef inObjRef ) const;

    /**
     * @brief True if the event matches any of the quest's FailIf events.
     */
    bool IsFailedBy( QuestDef const& inQuest, str::String const& inEventName, reflection::ConstObjectRef inObjRef ) const;

    /**
     * @brief Moves the instance on from its completed stage and resets its progress.
     */
    void AdvanceStage( QuestInstance& ioInstance );

    /**
     * @brief Counts an event toward every active quest.
     *
     * One event moves a quest forward at most one stage. A quest it fails
     * does not progress.
     */
    void HandleQuestEvent( str::String const& inEventName, reflection::ConstObjectRef inObjRef );

public:
    /**
     * @brief Creates a manager with no quests, listening to registered events on inBus.
     *
     * inVfs resolves LoadQuestSet paths; both must outlive the manager.
     */
    QuestManager( VirtualFileSystemRef inVfs, EventBusRef inBus );

    QuestManager( QuestManager const& )            = delete;
    QuestManager& operator=( QuestManager const& ) = delete;
    QuestManager( QuestManager&& )                 = delete;
    QuestManager& operator=( QuestManager&& )      = delete;

    ~QuestManager() = default;

    /**
     * @brief Calls inCallback when a quest starts.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    HookConnection ConnectOnQuestEntered( HookCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a quest enters a stage.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    HookConnection ConnectOnQuestStageEntered( HookCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a stage's required objectives are done.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    HookConnection ConnectOnQuestStageCompleted( HookCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a quest completes.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    HookConnection ConnectOnQuestCompleted( HookCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a quest fails.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    HookConnection ConnectOnQuestFailed( HookCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Loads a quest set, replacing the current one and resetting progress.
     *
     * Fails leaving the current set untouched.
     */
    [[nodiscard]] BoolResult LoadQuestSet( str::StringView inVirtualPath );

    /**
     * @brief Returns the runtime state of the quest with id inQuestId; nullptr if not loaded.
     *
     * The pointer is invalidated by the next LoadQuestSet.
     */
    [[nodiscard]] QuestInstance const* Find( str::StringView inQuestId ) const noexcept;

    /**
     * @brief The registry of quest events, filter types and actions.
     */
    [[nodiscard]] QuestEventRegistry& Registry() noexcept { return m_Registry; }

    /** @brief Read-only access to the registry. */
    [[nodiscard]] QuestEventRegistry const& Registry() const noexcept { return m_Registry; }

    /** @brief The world flags of the loaded set, shared by all its quests. */
    [[nodiscard]] FlagStore& Flags() noexcept { return m_QuestSet.m_Flags; }

    /** @brief Read-only access to the flags. */
    [[nodiscard]] FlagStore const& Flags() const noexcept { return m_QuestSet.m_Flags; }

    /**
     * @brief True if the quest is Available and its prerequisites hold.
     *
     * False for an unknown id. Runs the game conditions on every call.
     */
    [[nodiscard]] bool CanStart( str::StringView inQuestId );

    /**
     * @brief Starts an Available quest.
     *
     * Fails if the quest is unknown, Locked or its prerequisites do not hold;
     * does nothing if already started. Locks the Available quests it excludes.
     */
    BoolResult Start( str::StringView inQuestId );

    /**
     * @brief Returns the flags and every quest's runtime state as an XML node.
     *
     * Quest definitions are not included. Embed the node in a save file or
     * write it with SaveToFile.
     */
    [[nodiscard]] formats::xml::XMLNode SaveProgress() const;

    /**
     * @brief Restores the state written by SaveProgress.
     *
     * Load the quest set first. Anything missing from the save is reset, and
     * OnEnter and hooks do not run. Fails on an invalid save, changing nothing.
     */
    [[nodiscard]] BoolResult LoadProgress( formats::xml::XMLNode const& inSave );
};

}