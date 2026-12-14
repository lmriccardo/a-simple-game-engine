#pragma once 

#include <unordered_map>

#include "QuestData.hpp"
#include "QuestEventRegistry.hpp"
#include "QuestErrors.hpp"

#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Core/Meta/RTTI/TypeInfo.hpp>
#include <ASGE/Core/Formats/XML/XML.hpp>

namespace asge::game::quest
{

/**
 * @brief Loads quest definitions and drives their progress from game events.
 *
 * Setup order: through Registry(), RegisterFilterType for custom field types and
 * Register for every quest-visible event, then LoadQuestSet for the quest set file (its
 * quests are validated against the registered events). A loaded quest is Available until Start
 * makes it Active at its initial stage; from then on every registered event
 * emitted on the bus advances matching objectives, then stages, until the
 * quest reaches a final stage and is Completed. Not movable: the bus and
 * registry handlers point at this instance.
 */
class QuestManager
{
    using VirtualFileSystemRef = filesystem::VirtualFileSystem const&;
    using EventBusRef = events::EventBus &;

    QuestEventRegistry          m_Registry;     // Quest-visible events and filter types
    VirtualFileSystemRef        m_Vfs;          // Resolves quest file paths
    QuestSet                    m_QuestSet;     // Loaded flags and quest definitions
    std::vector<QuestInstance>  m_Instancies;   // One instance per loaded quest
    std::shared_ptr<void>       m_Alive;        // Lifetime token

    /**
     * @brief True when every non-optional objective of the instance's current stage reached its count.
     */
    bool IsStageComplete( QuestInstance const& inInstance ) const noexcept;

    /**
     * @brief Moves the instance to its stage's next and resets the objective counters.
     *
     * The loader guarantees a non-final stage has a next, and final stages
     * have no objectives, so reaching a final stage completes the quest.
     */
    void AdvanceStage( QuestInstance& ioInstance ) noexcept;

    /**
     * @brief Counts a registered event toward every active quest's current stage.
     *
     * Each matching, not yet complete objective gains one; the stage then
     * advances if complete. An event counts only for the stage it arrived
     * in: after advancing, the new stage's objectives do not see it, so one
     * event moves a quest forward at most one stage.
     */
    void HandleQuestEvent( str::String const& inEventName, reflect::ObjectRef inObjRef ) noexcept;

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
     * @brief Loads the QuestSet file at inVirtualPath; every quest in it becomes Available.
     *
     * The path is resolved through the VFS and the file goes through
     * QuestSetLoader, so register every event the quests use first. Replaces
     * any previously loaded set and resets all quest progress. Fails with the
     * VFS or loader error, leaving the current set untouched.
     */
    [[nodiscard]] BoolResult LoadQuestSet( str::StringView inVirtualPath );

    /**
     * @brief Returns the runtime state of the quest with id inQuestId; nullptr if not loaded.
     *
     * The pointer is invalidated by the next LoadQuestSet.
     */
    [[nodiscard]] QuestInstance const* Find( str::StringView inQuestId ) const noexcept;

    /**
     * @brief The registry of quest-visible events, filter types and actions.
     *
     * Register everything the quests use here before LoadQuestSet. Events
     * registered on it start advancing quests as soon as they are emitted.
     */
    [[nodiscard]] QuestEventRegistry& Registry() noexcept { return m_Registry; }

    /** @brief Read-only access to the registry. */
    [[nodiscard]] QuestEventRegistry const& Registry() const noexcept { return m_Registry; }

    /**
     * @brief Makes an Available quest Active at its initial stage, with zeroed progress.
     *
     * Fails with Manager_NoSuchQuest for an unknown id and Manager_LockedQuest
     * for a Locked quest. Starting an Active, Completed or Failed quest does
     * nothing and succeeds (no repeatable quests yet).
     */
    BoolResult Start( str::StringView inQuestId ) noexcept;

    /**
     * @brief Writes every quest's runtime state to a <QuestSave> node.
     *
     * One <Quest id state stage> per loaded quest, with one <Objective id
     * progress> per objective of its current stage; stage is omitted before
     * Start. Only runtime state is written: definitions come from the quest
     * files. Embed the node in a save file or write it with SaveToFile.
     */
    [[nodiscard]] formats::xml::XMLNode SaveProgress() const;

    /**
     * @brief Restores quest runtime state from a node written by SaveProgress.
     *
     * Load the quest files first: stages and objectives are matched by id,
     * so a save survives reordering them. Quests missing from the save
     * return to Available; saved counters above an objective's count are
     * clamped. Fails with Manager_NoSuchQuest for a quest that is not loaded
     * and Manager_InvalidSave for anything malformed, changing nothing.
     */
    [[nodiscard]] BoolResult LoadProgress( formats::xml::XMLNode const& inSave );
};

}