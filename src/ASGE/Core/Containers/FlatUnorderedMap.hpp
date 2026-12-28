#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace asge::containers
{

/** @brief Default hash, spreading the bits of an integer key */
struct MixHash
{
    std::uint64_t operator()( std::uint64_t x ) const noexcept
    {
        x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull;
        x ^= x >> 27; x *= 0x94d049bb133111ebull;
        x ^= x >> 31; return x;
    }
};

/**
 * @brief Hash map kept in one flat array, probed linearly.
 *
 * Key and Value must be default constructible. Inserting, reserving or erasing
 * invalidates pointers and references to values. Not thread safe.
 */
template<typename Key, typename Value, typename Hash = MixHash>
requires std::is_default_constructible_v<Key> && std::is_default_constructible_v<Value>
class FlatUnorderedMap
{
private:
    /** @brief One entry of the table */
    struct Slot { Key m_Key{}; Value m_Value{}; };

    std::vector<Slot>           m_Table;    // Vector with all entries
    std::vector<std::uint8_t>   m_Ctrl;     // Control vector ( 0 empty, 1 used )
    std::size_t                 m_Size{0};  // The entire size of the map
    std::size_t                 m_Mask{0};  // Mask ( capacity - 1 )

    static constexpr std::size_t k_None = std::size_t( -1 );

    /** @brief The slot where probing for inKey starts */
    std::size_t Home( Key const& inKey ) const noexcept
    {
        return static_cast<std::size_t>( Hash{}( inKey ) ) & m_Mask;
    }

    /** @brief The slot holding inKey, or k_None */
    std::size_t FindSlot( Key const& inKey ) const
    {
        if ( m_Table.empty() ) return k_None;
        for ( std::size_t i = Home( inKey ); m_Ctrl[i]; i = ( i + 1 ) & m_Mask )
            if ( m_Table[i].m_Key == inKey ) return i;
        return k_None;
    }

    /** @brief The table size, a power of two, that holds inCount entries */
    static std::size_t CapacityFor( std::size_t inCount ) noexcept
    {
        return std::bit_ceil( std::max( std::size_t{ 8 }, inCount * 4 / 3 + 1 ) );
    }

    /** @brief Moves every entry into a table of inNewCap slots */
    void Rehash( std::size_t inNewCap )
    {
        auto oldCtrl  = std::move( m_Ctrl );
        auto oldSlots = std::move( m_Table );

        m_Ctrl .assign( inNewCap, 0 );
        m_Table.assign( inNewCap, Slot{} );
        m_Mask = inNewCap - 1;

        for ( std::size_t k = 0; k < oldCtrl.size(); ++k )
        {
            if ( !oldCtrl[k] ) continue;
            std::size_t i = Home( oldSlots[k].m_Key );
            while ( m_Ctrl[i] ) i = ( i + 1 ) & m_Mask;
            m_Ctrl[i] = 1;
            m_Table[i] = std::move( oldSlots[k] );
        }
    }

public:
    using value_type = std::pair<Key, Value>;
    using size_type  = std::size_t;

    /** @brief Builds an empty map with room for inInitialCapacity entries */
    FlatUnorderedMap( std::size_t inInitialCapacity = 1024u )
    {
        const std::size_t cap = CapacityFor( inInitialCapacity );
        m_Table.resize( cap );
        m_Ctrl.resize( cap );
        m_Mask = cap - 1;
    }

    /** @brief The number of entries */
    size_type Size() const noexcept { return m_Size; }

    /** @brief True if there are no entries */
    bool Empty() const noexcept { return m_Size == 0; }

    /** @brief The number of slots, more than the entries it holds before growing */
    size_type Capacity() const noexcept { return m_Table.size(); }

    /** @brief Grows the table so inCount entries fit without rehashing */
    void Reserve( size_type inCount )
    {
        const std::size_t cap = CapacityFor( inCount );
        if ( cap > m_Table.size() ) Rehash( cap );
    }

    /**
     * @brief Removes every entry, keeping the table size
     *
     * Old keys and values are destroyed only when their slot is reused.
     */
    void Clear() 
    { 
        std::ranges::fill( m_Ctrl, std::uint8_t{ 0 } );
        m_Size = 0;
    }

    /** @brief The value of inKey, or nullptr */
    Value* Find( Key const& inKey ) noexcept
    {
        auto const slot = FindSlot( inKey );
        return ( slot == k_None ) ? nullptr : &m_Table[slot].m_Value;
    }

    /** @brief The value of inKey, or nullptr */
    Value const* Find( Key const& inKey ) const noexcept
    {
        auto const slot = FindSlot( inKey );
        return ( slot == k_None ) ? nullptr : &m_Table[slot].m_Value;
    }

    /** @brief True if inKey has an entry */
    bool Contains( Key const& inKey ) const noexcept { return FindSlot( inKey ) != k_None; }

    /** @brief The value of inKey, inserting a default one if it is missing */
    Value& operator[]( Key const& inKey ) { return *TryEmplace( inKey, Value{} ).first; }

    /** @brief Sets the value of inKey; true if the key is new */
    bool InsertOrAssign( Key const& inKey, Value inValue )
    {
        if ( Value* value = Find( inKey ) )
        {
            *value = std::move( inValue );
            return false;
        }

        TryEmplace( inKey, std::move( inValue ) );
        return true;
    }

    /**
     * @brief Inserts inValue only if inKey is missing
     *
     * Returns the entry's value and true if it was inserted.
     */
    std::pair<Value*, bool> TryEmplace( Key const& inKey, Value inValue )
    {
        if ( ( m_Size + 1 ) * 4 > m_Table.size() * 3 )
            Rehash( m_Table.empty() ? 8 : m_Table.size() * 2 );
        
        std::size_t i = Home( inKey );
        for ( ; m_Ctrl[i]; i = ( i + 1 ) & m_Mask )
            if ( m_Table[i].m_Key == inKey ) return { &m_Table[i].m_Value, false };
        
        m_Ctrl[i] = 1;
        m_Table[i] = Slot{ inKey, std::move(inValue) };
        ++m_Size;
        return { &m_Table[i].m_Value, true };
    }

    /** @brief Removes inKey; false if it had no entry */
    bool Erase( Key const& inKey )
    {
        std::size_t slot = FindSlot( inKey );
        if ( slot == k_None ) return false;

        std::size_t j = slot;
        for (;;)
        {
            j = ( j + 1 ) & m_Mask;
            if ( !m_Ctrl[j] ) break;
            const std::size_t home = Home( m_Table[j].m_Key );
            if ( ( ( j - home ) & m_Mask ) >= ( ( j - slot ) & m_Mask ) )
            {
                m_Table[slot] = std::move( m_Table[j] );
                slot = j;
            }
        }

        m_Ctrl[slot] = 0;
        m_Table[slot] = Slot{};
        --m_Size;
        return true;
    }
};

}