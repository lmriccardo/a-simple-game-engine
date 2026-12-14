#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>
#include <initializer_list>

#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Meta/Reflection/FieldInfo.hpp>

#include "QuestData.hpp"
#include "QuestErrors.hpp"
#include "NameTable.hpp"

namespace asge::game::quest
{

/**
 * @brief Bridges typed game events on the EventBus to the name-based quest layer.
 *
 * The game registers each quest-visible event struct once, under the name
 * quest files use, with the fields quests may filter on. Every emitted
 * registered event is then re-published on OnEvent as (name, ObjectRef), so
 * the quest layer can read fields by name without knowing the C++ type.
 * Every field type needs a filter type (RegisterFilterType) that decides
 * whether a field value matches the filter text written in a quest file.
 * Handlers stop when the registry is destroyed; it must not outlive the bus.
 */
class QuestEventRegistry
{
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
    using EntryFields = std::vector<reflect::FieldInfo>;
    using EventSignal = events::Signal<str::String const&, reflect::ObjectRef>;
    using ActionCallback = std::function<void( QuestContext const& )>;

    asge::events::EventBus&                         m_EventBus;    // The event bus on which registers quest events
    std::unordered_map<str::String, EntryFields>    m_Entries;     // Event name -> its quest-visible fields
    std::unordered_map<rtti::TypeId, FilterType>    m_FilterTypes; // Field type -> how filters match it
    std::vector<ActionCallback>                     m_Actions;     // Action name -> callback
    str::StringMapLookup<std::size_t>               m_ActionNames; // Action names -> action id
    std::shared_ptr<void>                           m_Alive;       // Lifetime token for the bus subscriptions

public:
    EventSignal OnEvent; // Fired for every emitted registered event

    /**
     * @brief Creates a registry that subscribes to inBus, with the built-in filter types.
     *
     * Built-in: str::String (exact text), bool ("true"/"false"), every
     * standard integer type, float and double (parsed, compared with ==).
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
     * @brief Makes fields of type T filterable, replacing any previous filter type for T.
     *
     * inMatch( T const& value, StringView filter ) -> bool decides a match at
     * event time, so it may capture game state (e.g. an ecs::Registry to
     * compare an EntityId's Name against the filter). inValidate, if given,
     * rejects filter text at load time; leave it empty when any text may be
     * valid. Register filter types before the events that use them.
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

    void RegisterAction( str::String inName, ActionCallback inCallback );

    ActionCallback const* FindAction( str::StringView inName ) const noexcept;

    ActionId FindActionId( str::StringView inName ) const noexcept;

    /**
     * @brief True if inEvent, emitted as inEventName, satisfies inObjective.
     *
     * The event name must equal the objective type and every filter must
     * match its field through the field's filter type. An objective without
     * filters matches every event of its type; fields without a filter are
     * ignored. Count and progress are left to the caller.
     */
    bool Matches( ObjectiveDef const& inObjective, str::String const& inEventName,
        reflect::ObjectRef inEvent ) const;

    /**
     * @brief Registers event type T with the fields quests may filter on.
     *
     * Fails with Registry_EventAlreadyExists if the name is taken, Registry_FieldOwnerMismatch if a field is
     * not a member of T, Registry_DuplicateFieldName if two fields share a name, or Registry_NoFilterType if a
     * field's type has no filter type; nothing is registered on failure. On success every Emit<T> on the bus
     * fires OnEvent( inEventName, event ). The returned connection is only needed to unregister early; it is
     * dropped with the registry anyway.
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

        for ( reflect::FieldInfo const& field : inEntries )
        {
            if ( !FindFilterType( field.Type() ) ) return fail(
                QuestError::Registry_NoFilterType,
                inEventName + "." + field.Name()
            );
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
