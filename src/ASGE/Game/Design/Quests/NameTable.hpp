#pragma once

#include <cassert>
#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <unordered_map>
#include <type_traits>
#include <ASGE/Core/Strings.hpp>

namespace asge::game::quest
{

/**
 * @brief A small strong id type: a uint32 mValue it can be built from.
 */
template< typename Id >
concept NameId = requires( Id id ) 
{ 
    { id.mValue } -> std::convertible_to<std::uint32_t>; 
    Id{ std::uint32_t{} }; 
};

/**
 * @brief Two-way mapping between the names quest files use and game ids.
 *
 * Names and ids are both unique. Ids index a vector, so keep them small.
 */
template< NameId Id >
class NameTable
{
    str::StringMapLookup<std::uint32_t> m_Ids;   // Name -> id value
    std::vector<std::string>            m_Names; // Id value -> name; empty: unused

public:
    /**
     * @brief Builds the table from (name, id) pairs; asserts on a duplicate.
     */
    NameTable( std::initializer_list< std::pair<std::string, Id> > inEntries )
    {
        for( auto const& [ name, id ] : inEntries )
        {
            [[maybe_unused]] bool const added = Add( name, id );
            assert( added && "duplicate name or id in NameTable" );
        }
    }

    /**
     * @brief Registers inName with inId; false if either already exists.
     */
    bool Add( str::String inName, Id inId )
    {
        if( m_Ids.contains( inName ) ) return false;
        if( m_Names.size() <= inId.mValue ) m_Names.resize( inId.mValue + 1 );
        if( !m_Names[ inId.mValue ].empty() ) return false;
        m_Names[ inId.mValue ] = inName;
        m_Ids.emplace( std::move( inName ), inId.mValue );
        return true;
    }

    /**
     * @brief True if inName is registered.
     */
    bool Contains( str::StringView inName ) const 
    { return m_Ids.find( inName ) != m_Ids.end(); }

    /**
     * @brief The id named inName; nullopt if unknown.
     */
    std::optional<Id> Find( str::StringView inName ) const
    {
        auto it = m_Ids.find( inName );
        if ( it == m_Ids.end() ) return std::nullopt;
        return Id{ it->second };
    }

    /**
     * @brief The name of inId; empty if unknown.
     */
    str::StringView NameOf( Id inId ) const
    {
        return inId.mValue < m_Names.size() ? 
                str::StringView( m_Names[ inId.mValue ] ) 
            :   str::StringView{};
    }
};

}