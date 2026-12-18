#pragma once

#include <functional>
#include <unordered_map>

#include <ASGE/Core/Meta/RTTI/RTTI.hpp>
#include <ASGE/Core/Strings.hpp>

#include "NameTable.hpp"

namespace asge::game::quest
{

/**
 * @brief How quest filters compare against fields of one C++ type.
 */
struct FilterType
{
    std::function<bool( void const*, str::StringView )> m_Match;    // (field value, filter text) -> matches
    std::function<bool( str::StringView )>              m_Validate; // Filter text is usable; empty: any text
    std::function<bool( void*, str::StringView )>       m_Parse;    // Writes the text into a field; empty: no arguments
};

/**
 * @brief The field types quests can filter on, found by type id.
 *
 * Starts with strings, bools and numbers.
 */
class QuestFilterTypes
{
    std::unordered_map<rtti::TypeId, FilterType> m_Types; // Field type -> its filter type

public:
    QuestFilterTypes();

    /**
     * @brief The filter type of inType; nullptr if it has none.
     */
    [[nodiscard]] FilterType const* Find( rtti::TypeId inType ) const noexcept;

    /**
     * @brief Makes fields of type T filterable.
     *
     * inValidate, if given, rejects filter text at load time. Without inParse
     * a T cannot be an action or condition argument.
     */
    template<typename T, typename Match>
    void Register(
        Match&& inMatch, std::function<bool( str::StringView )> inValidate = {},
        std::function<bool( void*, str::StringView )> inParse = {}
    ) {
        m_Types[ rtti::TypeIdOf<T>() ] = FilterType{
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
     * The table is referenced, so it must outlive this.
     */
    template< NameId Id >
    void RegisterNames( NameTable<Id> const& inTable )
    {
        Register<Id>(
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
};

}
