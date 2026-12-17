#pragma once

#include <cstddef>

#include <ASGE/Core/Strings.hpp>

namespace asge::game::quest
{

/** @brief The quest-file name of a type: game::EnemyKilled -> EnemyKilled. */
[[nodiscard]] str::String QuestTypeName( str::StringView inTypeName );

/** @brief The quest-file name of the member inMember: m_Target -> target. */
[[nodiscard]] str::String QuestFieldName( str::StringView inMember );

/**
 * @brief What the quest loader asks about the game's events, actions and conditions.
 *
 * Implemented by the game's registry and by tools that only know their names.
 */
class QuestCatalog
{
public:
    virtual ~QuestCatalog() = default;

    /** @brief True if an event is registered as inEventName. */
    virtual bool HasEvent( str::String const& inEventName ) const noexcept = 0;

    /** @brief True if the event inEventName has a quest-visible field inField. */
    virtual bool HasEventField( str::String const& inEventName, str::StringView inField ) const noexcept = 0;

    /** @brief True if inValue is usable as a filter on inEventName.inField. */
    virtual bool IsValidFilter(
        str::String const& inEventName, str::StringView inField, str::StringView inValue ) const = 0;

    /** @brief Id of the action named inName; k_InvalidIndex if unknown. */
    virtual std::size_t FindActionId( str::StringView inName ) const noexcept = 0;

    /** @brief Id of the condition named inName; k_InvalidIndex if unknown. */
    virtual std::size_t FindConditionId( str::StringView inName ) const noexcept = 0;

    /** @brief True if action inId takes an argument inName with the value inValue. */
    virtual bool IsValidActionArg( std::size_t inId, str::StringView inName, str::StringView inValue ) const = 0;

    /** @brief True if condition inId takes an argument inName with the value inValue. */
    virtual bool IsValidConditionArg( std::size_t inId, str::StringView inName, str::StringView inValue ) const = 0;
};

}
