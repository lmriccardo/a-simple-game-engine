#pragma once

#include <memory>
#include <unordered_map>
#include <vector>
#include <initializer_list>

#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Meta/Reflection/FieldInfo.hpp>

#include "QuestErrors.hpp"

namespace asge::game::quest
{

/**
 * @brief Bridges typed game events on the EventBus to the name-based quest layer.
 *
 * The game registers each quest-visible event struct once, under the name
 * quest files use, with the fields quests may filter on. Every emitted
 * registered event is then re-published on OnEvent as (name, ObjectRef), so
 * the quest layer can read fields by name without knowing the C++ type.
 * Handlers stop when the registry is destroyed; it must not outlive the bus.
 */
class QuestEventRegistry
{
    using EntryFields = std::vector<reflect::FieldInfo>;
    using EventSignal = events::Signal<str::String const&, reflect::ObjectRef>;

    asge::events::EventBus&                      m_EventBus; // The event bus on which registers quest events
    std::unordered_map<str::String, EntryFields> m_Entries;  // Event name -> its quest-visible fields
    std::shared_ptr<void>                        m_Alive;    // Lifetime token for the bus subscriptions

public:
    EventSignal OnEvent; // Fired for every emitted registered event

    /**
     * @brief Creates an empty registry that subscribes to inBus.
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
    EntryFields const* Fields( str::String const& inEventName ) const noexcept
    {
        auto it = m_Entries.find( inEventName );
        return it == m_Entries.end() ? nullptr : &it->second;
    }

    /**
     * @brief Registers event type T under inEventName with the fields quests may filter on.
     *
     * Fails with Registry_EventAlreadyExists if the name is taken, Registry_FieldOwnerMismatch if a field is 
     * not a member of T, or Registry_DuplicateFieldName if two fields share a name; nothing is registered on 
     * failure. On success every Emit<T> on the bus fires OnEvent( inEventName, event ). The returned 
     * connection is only needed to unregister early; it is dropped with the registry anyway.
     */
    template<typename T>
    Result<events::Connection<T const&>> Register( str::String const& inEventName, 
        std::initializer_list<reflect::FieldInfo> inEntries )
    {
        using RetType = Result<events::Connection<T const&>>;
        using errors::QuestError;

        auto fail = []( QuestError inError, str::String inDetail ) {
            return RetType::Err( make_error_code( inError ), std::move( inDetail ) );
        };

        if ( m_Entries.contains( inEventName ) )
        {
            return fail( QuestError::Registry_EventAlreadyExists, inEventName );
        }

        if ( !reflect::AllFieldInfoMatchOwner<T>( inEntries ) )
        {
            return fail( QuestError::Registry_FieldOwnerMismatch, inEventName );
        }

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

        auto [ entry, _ ] = m_Entries.emplace( inEventName, inEntries );

        auto conn = m_EventBus.Subscribe<T>(
            [this, name = &entry->first]( T const& inEvent ) { OnEvent.Emit( *name, inEvent ); },
            m_Alive
        );

        return RetType::Ok( conn );
    }
};

}
