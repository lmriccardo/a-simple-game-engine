#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>
#include <initializer_list>

#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Filesystem/FileData.hpp>
#include <ASGE/Core/Meta/Reflection/FieldInfo.hpp>

#include "QuestData.hpp"
#include "QuestErrors.hpp"
#include "NameTable.hpp"
#include "QuestVocabulary.hpp"

namespace asge::game::quest
{

class QuestManager;

/**
 * @brief Holds the events, filter types, actions and hooks quests can use.
 *
 * Must not outlive the bus.
 */
class QuestEventRegistry : public QuestVocabulary
{
    friend class QuestManager;
    
public:
    /**
     * @brief How quest filters compare against fields of one C++ type.
     */
    struct FilterType
    {
        std::function<bool( void const*, str::StringView )> m_Match;    // (field value, filter text) -> matches
        std::function<bool( str::StringView )>              m_Validate; // Filter text is usable; empty: any text
    };

private:
    using EntryFields = std::vector<reflection::FieldInfo>;
    using EventSignal = events::Signal<str::String const&, reflection::ConstObjectRef>;
    using ActionCallback = std::function<void( QuestContext const& )>;
    using ConditionCallback = std::function<bool( QuestContext const&, GameConditionDef::ConditionArgs const& )>;
    using OnEnterSignal = events::Signal<QuestContext const&>;
    using OnEnterConnection = events::Connection<QuestContext const&>;

    asge::events::EventBus&                         m_EventBus;    // The event bus on which registers quest events
    std::unordered_map<str::String, EntryFields>    m_Entries;     // Event name -> its quest-visible fields
    std::unordered_map<rtti::TypeId, FilterType>    m_FilterTypes; // Field type -> how filters match it
    std::vector<ActionCallback>                     m_Actions;     // Action name -> callback
    str::StringMapLookup<std::size_t>               m_ActionNames; // Action names -> action id
    std::vector<ConditionCallback>                  m_Conditions;     // Condition id -> callback
    str::StringMapLookup<std::size_t>               m_ConditionNames; // Condition names -> condition id
    std::shared_ptr<void>                           m_Alive;       // Lifetime token for the bus subscriptions

    OnEnterSignal m_OnQuestEntered;          // A quest started
    OnEnterSignal m_OnQuestStageEntered;     // A quest entered a stage
    OnEnterSignal m_OnQuestStageCompleted;   // A stage was completed
    OnEnterSignal m_OnQuestCompleted;        // A quest completed
    OnEnterSignal m_OnQuestFailed;           // A quest failed

public:
    EventSignal OnEvent; // Fired for every emitted registered event

    /**
     * @brief Creates a registry on inBus, with filter types for strings, bools and numbers.
     */
    QuestEventRegistry( asge::events::EventBus& inBus );

    /**
     * @brief Non-copyable: bus handlers point at this instance.
     */
    QuestEventRegistry( QuestEventRegistry const& ) = delete;

    /**
     * @brief Non-copyable: bus handlers point at this instance.
     */
    QuestEventRegistry& operator=( QuestEventRegistry const& ) = delete;

    /**
     * @brief Returns the quest-visible fields of the event registered as inEventName.
     *
     * nullptr when no event has that name.
     */
    EntryFields const* Fields( str::String const& inEventName ) const noexcept;

    /**
     * @brief Returns how filters match fields of type inType; nullptr if it has no filter type.
     */
    FilterType const* FindFilterType( rtti::TypeId inType ) const noexcept;

    /**
     * @brief Makes fields of type T filterable.
     *
     * inValidate, if given, rejects filter text at load time. Register before
     * the events that use T.
     */
    template<typename T, typename Match>
    void RegisterFilterType( 
        Match&& inMatch, std::function<bool( str::StringView )> inValidate = {} 
    ) {
        m_FilterTypes[ rtti::TypeIdOf<T>() ] = FilterType{
            [ match = std::forward<Match>( inMatch ) ]( void const* inValue, str::StringView inFilter ) {
                return match( *static_cast<T const*>( inValue ), inFilter );
            },
            std::move( inValidate )
        };
    }

    /**
     * @brief Makes Id fields filterable by the names in inTable.
     *
     * The table is referenced, so it must outlive the registry.
     */
    template< NameId Id >
    void RegisterNameFilter( NameTable<Id> const& inTable )
    {
        RegisterFilterType<Id>(
            [ &inTable ]( Id const& inValue, str::StringView inFilter ) 
            { return inTable.NameOf( inValue ) == inFilter; },
            [ &inTable ]( str::StringView inFilter )
            { return inTable.Contains( inFilter ); }
        );
    }

    /**
     * @brief Calls inCallback when a quest starts.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    OnEnterConnection ConnectOnQuestEntered( ActionCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a quest enters a stage.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    OnEnterConnection ConnectOnQuestStageEntered( ActionCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a stage's required objectives are done.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    OnEnterConnection ConnectOnQuestStageCompleted( ActionCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a quest completes.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    OnEnterConnection ConnectOnQuestCompleted( ActionCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Calls inCallback when a quest fails.
     *
     * Dropped once inToken dies, or through the returned connection.
     */
    OnEnterConnection ConnectOnQuestFailed( ActionCallback inCallback, std::shared_ptr<void> inToken = nullptr );

    /**
     * @brief Makes inCallback available to quest files as <Action name>.
     *
     * Register before loading the quests that use it. A name that is
     * already registered keeps its first callback.
     */
    void RegisterAction( str::String inName, ActionCallback inCallback );

    /**
     * @brief The callback of the action named inName; nullptr if unknown.
     *
     * The pointer is invalidated by the next RegisterAction.
     */
    ActionCallback const* FindAction( str::StringView inName ) const noexcept;

    /** @brief The callback of action inId; nullptr for an unknown id. */
    ActionCallback const* FindAction( ActionId inId ) const noexcept;

    /**
     * @brief Id of the action named inName; k_InvalidIndex if unknown.
     */
    ActionId FindActionId( str::StringView inName ) const noexcept override;

    /**
     * @brief Makes inCallback available to quest files as <Condition name>.
     *
     * It should only query state. A name that is already registered keeps
     * its first callback.
     */
    void RegisterCondition( str::String inName, ConditionCallback inCallback );

    /**
     * @brief The callback of condition inId; nullptr for an unknown id.
     */
    ConditionCallback const* FindCondition( std::size_t inId ) const noexcept;

    /**
     * @brief Id of the condition named inName; k_InvalidIndex if unknown.
     */
    std::size_t FindConditionId( str::StringView inName ) const noexcept override;

    /** @brief True if an event is registered as inEventName. */
    bool HasEvent( str::String const& inEventName ) const noexcept override;

    /** @brief True if the event inEventName has a quest-visible field inField. */
    bool HasEventField( str::String const& inEventName, str::StringView inField ) const noexcept override;

    /** @brief True if inValue is usable as a filter on inEventName.inField. */
    bool IsValidFilter(
        str::String const& inEventName, str::StringView inField, str::StringView inValue ) const override;

    /**
     * @brief Writes the names of the events, fields, actions and conditions to a vocabulary file for the editor.
     *
     * Value lists and condition arguments are not known here, so they are left out.
     */
    BoolResult ExportVocabulary( filesystem::Path const& inPath ) const;

    /**
     * @brief True if inEvent, emitted as inEventName, satisfies inObjective.
     */
    bool Matches( ObjectiveDef const& inObjective, str::String const& inEventName,
        reflection::ConstObjectRef inEvent ) const;

    /**
     * @brief Registers event type T with the fields quests may filter on.
     *
     * Registers nothing on failure. The returned connection is only needed to
     * unregister early.
     */
    template<typename T>
    Result<events::Connection<T const&>> Register( str::String const& inEventName, 
        std::initializer_list<reflection::FieldInfo> inEntries )
    {
        using RetType = Result<events::Connection<T const&>>;
        using errors::QuestError;

        auto fail = []( QuestError inError, str::String inDetail ) {
            return RetType::Err( make_error_code( inError ), std::move( inDetail ) );
        };

        if ( m_Entries.contains( inEventName ) )
            return fail( QuestError::Registry_EventAlreadyExists, inEventName );

        if ( !reflection::AllFieldInfoMatchOwner<T>( inEntries ) )
            return fail( QuestError::Registry_FieldOwnerMismatch, inEventName );

        for ( auto it = inEntries.begin(); it != inEntries.end(); ++it )
        {
            for ( auto other = std::next( it ); other != inEntries.end(); ++other )
            {
                if ( it->Name() == other->Name() ) return fail( 
                    QuestError::Registry_DuplicateFieldName, 
                    inEventName + "." + it->Name() 
                );
            }
        }

        for ( reflection::FieldInfo const& field : inEntries )
        {
            if ( !FindFilterType( field.Type() ) ) return fail(
                QuestError::Registry_NoFilterType,
                inEventName + "." + field.Name()
            );
        }

        auto [ entry, _ ] = m_Entries.emplace( inEventName, inEntries );
        auto conn = m_EventBus.Subscribe<T>(
            [this, name = &entry->first]( T const& inEvent ) { OnEvent.Emit( *name, reflection::MakeRef( inEvent ) ); },
            m_Alive
        );

        return RetType::Ok( conn );
    }
};

}
