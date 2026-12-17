#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include <ASGE/Core/Events/EventBus.hpp>
#include <ASGE/Core/Filesystem/FileData.hpp>
#include <ASGE/Core/Meta/Reflection/Reflect.hpp>

#include "QuestData.hpp"
#include "QuestErrors.hpp"
#include "NameTable.hpp"
#include "QuestCatalog.hpp"
#include "QuestTypes.hpp"

namespace asge::game::quest
{

template<typename T, typename Tuple> inline constexpr bool k_InTuple = false;
template<typename T, typename... Ts>
inline constexpr bool k_InTuple<T, std::tuple<Ts...>> = ( std::is_same_v<T, Ts> || ... );

/** @brief A struct reflected with ASGE_REFLECT_DERIVED over Base, so the editor can tell what it is. */
template<typename T, typename Base>
concept ReflectedAs = reflection::HasReflector<T> && std::derived_from<T, Base>
    && k_InTuple<Base, typename reflection::AncestorsOf<T>::type>;

/**
 * @brief Holds the events, filter types, actions and hooks quests can use.
 *
 * Must not outlive the bus.
 */
class QuestEventRegistry : public QuestCatalog
{
public:
    /**
     * @brief How quest filters compare against fields of one C++ type.
     */
    struct FilterType
    {
        std::function<bool( void const*, str::StringView )> m_Match;    // (field value, filter text) -> matches
        std::function<bool( str::StringView )>              m_Validate; // Filter text is usable; empty: any text
        std::function<bool( void*, str::StringView )>       m_Parse;    // Writes the text into a field; empty: no arguments
    };

private:
    /** @brief One quest-visible field of an event. */
    struct EventField
    {
        str::String          m_Name; // Name quest files use
        reflection::FieldRef m_Ref;  // The reflected field
    };

    using EntryFields = std::vector<EventField>;
    using EventSignal = events::Signal<str::String const&, reflection::ConstObjectRef>;
    using ActionCallback = std::function<void( QuestContext const&, QuestArgs const& )>;
    using ConditionCallback = std::function<bool( QuestContext const&, QuestArgs const& )>;

    /** @brief A registered action or condition. */
    template<typename Callback>
    struct Command
    {
        EntryFields m_Fields;   // Its arguments
        Callback    m_Callback; // Game behaviour
    };
    asge::events::EventBus&                         m_EventBus;    // The event bus on which registers quest events
    std::unordered_map<str::String, EntryFields>    m_Entries;     // Event name -> its quest-visible fields
    std::unordered_map<rtti::TypeId, FilterType>    m_FilterTypes; // Field type -> how filters match it
    std::vector<Command<ActionCallback>>            m_Actions;     // Action id -> action
    str::StringMapLookup<std::size_t>               m_ActionNames; // Action names -> action id
    std::vector<Command<ConditionCallback>>         m_Conditions;     // Condition id -> condition
    str::StringMapLookup<std::size_t>               m_ConditionNames; // Condition names -> condition id
    std::shared_ptr<void>                           m_Alive;       // Lifetime token for the bus subscriptions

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
     * inValidate, if given, rejects filter text at load time. Without inParse
     * a T cannot be an action or condition argument. Register before the types
     * that use T.
     */
    template<typename T, typename Match>
    void RegisterFilterType( 
        Match&& inMatch, std::function<bool( str::StringView )> inValidate = {},
        std::function<bool( void*, str::StringView )> inParse = {}
    ) {
        m_FilterTypes[ rtti::TypeIdOf<T>() ] = FilterType{
            [ match = std::forward<Match>( inMatch ) ]( void const* inValue, str::StringView inFilter ) {
                return match( *static_cast<T const*>( inValue ), inFilter );
            },
            std::move( inValidate ),
            std::move( inParse )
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
            { return inTable.Contains( inFilter ); },
            [ &inTable ]( void* outValue, str::StringView inText )
            {
                auto const id = inTable.Find( inText );
                if ( id ) *static_cast<Id*>( outValue ) = *id;
                return id.has_value();
            }
        );
    }

    /**
     * @brief Makes action type T available to quest files as <Action name="T">.
     *
     * Its reflected fields are the attributes. Fails on an already registered
     * name, keeping the first. Register before loading the quests that use it.
     */
    template<ReflectedAs<Action> T>
    [[nodiscard]] BoolResult RegisterAction( std::function<void( T const&, QuestContext const& )> inCallback )
    {
        auto const name = QuestTypeName( rtti::TypeName<T>() );
        auto fields = ArgFields( name, reflection::FieldRefsOf<T>() );
        if ( !fields ) return BoolResult::Err( fields.Error() );

        auto const callback = [ this, fields = fields.Value(), call = std::move( inCallback ) ](
            QuestContext const& inContext, QuestArgs const& inArgs )
        {
            T args{};
            Fill( fields, reflection::MakeRef( args ), inArgs );
            call( args, inContext );
        };
        if ( !m_ActionNames.emplace( name, m_Actions.size() ).second ) return BoolResult::Err(
            make_error_code( errors::QuestError::Registry_CommandAlreadyExists ), name );
        m_Actions.push_back( { std::move( fields.Value() ), callback } );
        return BoolResult::Ok();
    }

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
     * @brief Makes condition type T available to quest files as <Condition name="T">.
     *
     * As RegisterAction; the check should only query state.
     */
    template<ReflectedAs<Condition> T>
    [[nodiscard]] BoolResult RegisterCondition( std::function<bool( T const&, QuestContext const& )> inCheck )
    {
        auto const name = QuestTypeName( rtti::TypeName<T>() );
        auto fields = ArgFields( name, reflection::FieldRefsOf<T>() );
        if ( !fields ) return BoolResult::Err( fields.Error() );

        auto const callback = [ this, fields = fields.Value(), check = std::move( inCheck ) ](
            QuestContext const& inContext, QuestArgs const& inArgs )
        {
            T args{};
            Fill( fields, reflection::MakeRef( args ), inArgs );
            return check( args, inContext );
        };
        if ( !m_ConditionNames.emplace( name, m_Conditions.size() ).second ) return BoolResult::Err(
            make_error_code( errors::QuestError::Registry_CommandAlreadyExists ), name );
        m_Conditions.push_back( { std::move( fields.Value() ), callback } );
        return BoolResult::Ok();
    }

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

    /** @brief True if action inId takes an argument inName with the value inValue. */
    bool IsValidActionArg( std::size_t inId, str::StringView inName, str::StringView inValue ) const override;

    /** @brief True if condition inId takes an argument inName with the value inValue. */
    bool IsValidConditionArg( std::size_t inId, str::StringView inName, str::StringView inValue ) const override;

    /**
     * @brief True if inEvent, emitted as inEventName, satisfies inObjective.
     */
    bool Matches( ObjectiveDef const& inObjective, str::String const& inEventName,
        reflection::ConstObjectRef inEvent ) const;

    /**
     * @brief Registers event type T; quests may filter on its reflected fields.
     *
     * A field is named without "m_" and with a lowercase first letter (m_Target -> target).
     * Fields with no filter type are left out. Registers nothing on failure.
     */
    template<reflection::HasReflector T>
    [[nodiscard]] Result<events::Connection<T const&>> Register( str::String const& inEventName )
    {
        using RetType = Result<events::Connection<T const&>>;

        auto name = AddEvent( inEventName, reflection::FieldRefsOf<T>() );
        if ( !name ) return RetType::Err( name.Error() );

        return RetType::Ok( m_EventBus.Subscribe<T>(
            [this, name = name.Value()]( T const& inEvent ) { OnEvent.Emit( *name, reflection::MakeRef( inEvent ) ); },
            m_Alive
        ) );
    }

    /**
     * @brief Registers every event type of a std::tuple, each under its type name.
     *
     * Stops at the first failure.
     */
    template<typename Tuple>
    [[nodiscard]] BoolResult RegisterAll()
    {
        return [this]<typename... Ts>( std::type_identity<std::tuple<Ts...>> )
        {
            auto result = BoolResult::Ok();
            [[maybe_unused]] auto const add = [&]<typename T>( std::type_identity<T> )
            {
                auto added = Register<T>( QuestTypeName( rtti::TypeName<T>() ) );
                if ( !added ) result = BoolResult::Err( added.Error() );
                return static_cast<bool>( added );
            };
            (void)( add( std::type_identity<Ts>{} ) && ... );
            return result;
        }( std::type_identity<Tuple>{} );
    }

private:
    /**
     * @brief Stores the filterable fields of an event; returns the stored event name.
     *
     * Fails, storing nothing, on a taken event name or two fields with one quest name.
     */
    Result<str::String const*> AddEvent(
        str::String const& inEventName, std::vector<reflection::FieldRef> const& inFields );

    /**
     * @brief The fields of an action or condition that can be read from text.
     *
     * Fails on two fields with one quest name.
     */
    Result<EntryFields> ArgFields(
        str::String const& inTypeName, std::vector<reflection::FieldRef> const& inFields ) const;

    /** @brief True if inValue is usable for the field inName of inFields. */
    bool IsValidValue( EntryFields const& inFields, str::StringView inName, str::StringView inValue ) const;

    /** @brief Writes each argument into its field of inObject. */
    void Fill( EntryFields const& inFields, reflection::ObjectRef inObject, QuestArgs const& inArgs ) const;
};

}
