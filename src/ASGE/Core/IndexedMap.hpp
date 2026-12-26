#pragma once

#include <unordered_map>
#include <vector>
#include <cstddef>
#include <span>

namespace asge
{

template<typename Key, typename Value>
class IndexedMap
{
    std::unordered_map<Key, std::size_t> m_Map;
    std::vector<Value>                   m_Values;
    std::vector<Key>                     m_Keys;

public:
    std::span<const Value> Values() const noexcept { return m_Values; }
    std::span<const Key>   Keys()   const noexcept { return m_Keys; }

    Value* Insert( Key inKey, Value inValue )
    {
        auto [it, inserted] = m_Map.try_emplace( inKey, m_Values.size() );
        if ( !inserted ) return nullptr;
        m_Values.push_back( std::move( inValue ) );
        m_Keys.push_back( std::move( inKey ) );
        return &m_Values.back();
    }

    bool Contains( Key const& inKey ) const noexcept { return m_Map.contains( inKey ); }

    Value const* Find( Key const& inKey ) const noexcept
    {
        auto it = m_Map.find( inKey );
        return it == m_Map.end() ? nullptr : &m_Values[ it->second ];
    }

    Value* Find( Key const& inKey ) noexcept
    {
        auto it = m_Map.find( inKey );
        return it == m_Map.end() ? nullptr : &m_Values[ it->second ];
    }

    bool Erase( Key const& inKey )
    {
        auto it = m_Map.find( inKey );
        if ( it == m_Map.end() ) return false;

        const std::size_t idx  = it->second;
        const std::size_t last = m_Values.size() - 1;
        m_Map.erase( it );

        if ( idx != last )
        {
            m_Values[idx] = std::move( m_Values[last] );
            m_Keys[idx]   = std::move( m_Keys[last] );
            m_Map[ m_Keys[idx] ] = idx;
        }
        
        m_Values.pop_back();
        m_Keys.pop_back();
        return true;
    }

    void Clear() noexcept
    {
        m_Map.clear(); m_Keys.clear(); m_Values.clear();
    }

    bool Empty() const noexcept { return m_Map.empty(); } 
};

}