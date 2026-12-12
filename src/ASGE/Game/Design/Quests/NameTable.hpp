#pragma once

#include <unordered_map>
#include <type_traits>
#include <ASGE/Core/Strings.hpp>

namespace asge::game::quest
{

template< typename Id >
concept NameId = requires( Id id ) 
{ 
    { id.mValue } -> std::convertible_to<std::uint32_t>; 
    Id{ std::uint32_t{} }; 
};

template< NameId Id >
class NameTable
{
    str::StringMapLookup<std::uint32_t> m_Ids;
    std::vector<std::string>            m_Names;

public:
    NameTable( std::initializer_list< std::pair<std::string, Id> > inEntries )
    {
        for( auto const& [ name, id ] : inEntries )
        {
            [[maybe_unused]] bool const added = Add( name, id );
            assert( added && "duplicate name or id in NameTable" );
        }
    }

    // Registers a name with an id. Returns false if the name or the id already exists.
    bool Add( str::String inName, Id inId )
    {
        if( m_Ids.contains( inName ) ) return false;
        if( m_Names.size() <= inId.mValue ) m_Names.resize( inId.mValue + 1 );
        if( !m_Names[ inId.mValue ].empty() ) return false;
        m_Names[ inId.mValue ] = inName;
        m_Ids.emplace( std::move( inName ), inId.mValue );
        return true;
    }

    bool Contains( str::StringView inName ) const 
    { return m_Ids.find( inName ) != m_Ids.end(); }

    // The name stored for an id, or an empty view when the id is unknown.
    str::StringView NameOf( Id inId ) const
    {
        return inId.mValue < m_Names.size() ? 
                str::StringView( m_Names[ inId.mValue ] ) 
            :   str::StringView{};
    }
};

}