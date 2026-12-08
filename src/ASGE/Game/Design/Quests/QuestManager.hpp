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
 * Setup order: RegisterFilterType for custom field types, RegisterEvent for
 * every quest-visible event, then LoadQuest for each quest file (validated
 * against the registered events). A loaded quest is Available until Start
 * makes it Active at its initial stage; from then on every registered event
 * emitted on the bus advances matching objectives, then stages, until the
 * quest reaches a final stage and is Completed. Not movable: the bus and
 * registry handlers point at this instance.
 */
class QuestManager
{
public:
    /**
     * @brief Runtime state of one loaded quest.
     */
    struct QuestInstance
    {
        QuestDef const&            m_QuestRef; // The quest definition, owned by the manager
        QuestState                 m_State;    // Current state
        StageId                    m_Stage;    // Current stage; k_NullNext before Start
        std::vector<std::uint32_t> m_Progress; // Per-objective counters of the current stage
    };

private:
    using VirtualFileSystemRef = filesystem::VirtualFileSystem const&;
    using EventBusRef = events::EventBus &;
    using QuestLookup = std::unordered_map<str::String, QuestDef, 
        formats::xml::TransparentHash, std::equal_to<>>;

    // Do I need Disconnectors? IDK Ill crete them
    struct IDisconnector 
    { 
        virtual ~IDisconnector() = default;
        virtual void Disconnect() noexcept = 0;
    };

    template<typename T>
    struct Disconnector : public IDisconnector
    {
        events::Connection<T const&> m_C; // The event's bus connection

        /** @brief Takes ownership of inC. */
        explicit Disconnector( events::Connection<T const&> inC ) : m_C( std::move( inC ) ) {}

        void Disconnect() noexcept override { m_C.Disconnect(); }
    };

    using DisconnectorLookup = 
        std::unordered_map<rtti::TypeId, std::unique_ptr<IDisconnector>>;

    QuestEventRegistry          m_Registry;     // Quest-visible events and filter types
    VirtualFileSystemRef        m_Vfs;          // Resolves quest file paths
    QuestLookup                 m_Quests;       // Loaded quest definitions by id
    std::vector<QuestInstance>  m_Instancies;   // One instance per loaded quest
    DisconnectorLookup          m_Disconnector; // Event connections by event type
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
     * inVfs resolves LoadQuest paths; both must outlive the manager.
     */
    QuestManager( VirtualFileSystemRef inVfs, EventBusRef inBus );

    QuestManager( QuestManager const& )            = delete;
    QuestManager& operator=( QuestManager const& ) = delete;
    QuestManager( QuestManager&& )                 = delete;
    QuestManager& operator=( QuestManager&& )      = delete;

    ~QuestManager() = default;

    /**
     * @brief Loads the quest file at inVirtualPath and adds it as an Available quest.
     *
     * The path is resolved through the VFS, then the file goes through the
     * quest Loader, so register every event it uses first. Fails with the
     * VFS or loader error, or with Manager_DuplicatedQuestId if a quest with
     * the same id is already loaded.
     */
    [[nodiscard]] BoolResult LoadQuest( str::StringView inVirtualPath );

    /**
     * @brief Returns the runtime state of the quest with id inQuestId; nullptr if not loaded.
     *
     * The pointer is invalidated by the next LoadQuest.
     */
    [[nodiscard]] QuestInstance const* Find( str::StringView inQuestId ) const noexcept;

    /**
     * @brief Makes event fields of type T filterable; forwards to QuestEventRegistry::RegisterFilterType.
     *
     * Call it before RegisterEvent for any event with a T field. inMatch may
     * capture game state (e.g. an ecs::Registry), which must outlive the manager.
     */
    template<typename T, typename Match>
    void RegisterFilterType( Match&& inMatch, std::function<bool( str::StringView )> inValidate = {} )
    {
        m_Registry.RegisterFilterType<T>( std::forward<Match>( inMatch ), std::move( inValidate ) );
    }

    /**
     * @brief Registers event type Event under inEventName with its quest-visible fields.
     *
     * Forwards to QuestEventRegistry::Register and fails with its errors.
     * From then on every Emit<Event> on the bus is matched against active
     * quests. Call it before loading quests that use the event.
     */
    template<typename Event>
    [[nodiscard]] BoolResult RegisterEvent( 
        str::String const& inEventName, 
        std::initializer_list<reflect::FieldInfo> inEntries
    ) {
        if ( auto r = m_Registry.Register<Event>( inEventName, inEntries ); !r )
            return BoolResult::Err( r.Error() );
        else {
            m_Disconnector[ rtti::TypeIdOf<Event>() ] = 
                std::make_unique<Disconnector<Event>>( std::move(r).Value() );
            return BoolResult::Ok();
        }
    }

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