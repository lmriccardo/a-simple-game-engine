#include <random>
#include <unordered_map>

#include <gtest/gtest.h>

#include <ASGE/Core/Containers/FlatUnorderedMap.hpp>

namespace
{

using asge::containers::FlatUnorderedMap;

// Puts every key in the last slot, so probe chains collide and wrap around
struct LastSlotHash
{
    std::uint64_t operator()( std::uint64_t ) const noexcept { return ~std::uint64_t{ 0 }; }
};

// ─── TryEmplace / Find ───────────────────────────────

TEST( FlatUnorderedMapTest, Find_EmptyMap_ReturnsNull )
{
    FlatUnorderedMap<std::uint64_t, int> map;

    EXPECT_EQ( map.Find( 0 ), nullptr );
    EXPECT_EQ( map.Size(), 0u );
}

TEST( FlatUnorderedMapTest, TryEmplace_NewKey_InsertsIt )
{
    FlatUnorderedMap<std::uint64_t, int> map;

    auto const [value, inserted] = map.TryEmplace( 7, 42 );

    EXPECT_TRUE( inserted );
    EXPECT_EQ( *value, 42 );
    EXPECT_EQ( map.Find( 7 ), value );
    EXPECT_EQ( map.Size(), 1u );
}

TEST( FlatUnorderedMapTest, TryEmplace_ExistingKey_KeepsTheOldValue )
{
    FlatUnorderedMap<std::uint64_t, int> map;
    map.TryEmplace( 7, 42 );

    auto const [value, inserted] = map.TryEmplace( 7, 1 );

    EXPECT_FALSE( inserted );
    EXPECT_EQ( *value, 42 );
    EXPECT_EQ( map.Size(), 1u );
}

TEST( FlatUnorderedMapTest, TryEmplace_PastCapacity_KeepsEveryEntry )
{
    FlatUnorderedMap<std::uint64_t, std::uint64_t> map( 1 );
    for ( std::uint64_t k = 0; k < 1000; ++k ) map.TryEmplace( k, k * 2 );

    ASSERT_EQ( map.Size(), 1000u );
    for ( std::uint64_t k = 0; k < 1000; ++k )
    {
        ASSERT_NE( map.Find( k ), nullptr ) << k;
        EXPECT_EQ( *map.Find( k ), k * 2 );
    }
}

// ─── Lookup and assignment ───────────────────────────

TEST( FlatUnorderedMapTest, ConstFindAndContains_SeeOnlyInsertedKeys )
{
    FlatUnorderedMap<std::uint64_t, int> map;
    map.TryEmplace( 1, 10 );
    auto const& view = map;

    ASSERT_NE( view.Find( 1 ), nullptr );
    EXPECT_EQ( *view.Find( 1 ), 10 );
    EXPECT_EQ( view.Find( 2 ), nullptr );
    EXPECT_TRUE( view.Contains( 1 ) );
    EXPECT_FALSE( view.Contains( 2 ) );
}

TEST( FlatUnorderedMapTest, Subscript_InsertsADefaultThenReturnsTheSameValue )
{
    FlatUnorderedMap<std::uint64_t, int> map;
    EXPECT_TRUE( map.Empty() );

    EXPECT_EQ( map[3], 0 );
    map[3] = 5;

    EXPECT_EQ( map[3], 5 );
    EXPECT_EQ( map.Size(), 1u );
}

TEST( FlatUnorderedMapTest, InsertOrAssign_OverwritesAnExistingValue )
{
    FlatUnorderedMap<std::uint64_t, int> map;

    EXPECT_TRUE( map.InsertOrAssign( 1, 10 ) );
    EXPECT_FALSE( map.InsertOrAssign( 1, 20 ) );
    EXPECT_EQ( *map.Find( 1 ), 20 );
}

TEST( FlatUnorderedMapTest, Reserve_AvoidsRehashingWhileFilling )
{
    FlatUnorderedMap<std::uint64_t, int> map( 1 );
    map.TryEmplace( 1000, 1 );

    map.Reserve( 500 );
    auto const capacity = map.Capacity();
    for ( int k = 0; k < 499; ++k ) map.TryEmplace( k, k );

    EXPECT_EQ( map.Capacity(), capacity );
    EXPECT_TRUE( map.Contains( 1000 ) );
}

// ─── Erase ───────────────────────────────────────────

TEST( FlatUnorderedMapTest, Erase_MissingKey_ReturnsFalse )
{
    FlatUnorderedMap<std::uint64_t, int> map;
    map.TryEmplace( 1, 1 );

    EXPECT_FALSE( map.Erase( 2 ) );
    EXPECT_EQ( map.Size(), 1u );
}

TEST( FlatUnorderedMapTest, Erase_MiddleOfAWrappingChain_KeepsTheOthersReachable )
{
    FlatUnorderedMap<std::uint64_t, int, LastSlotHash> map( 1 );
    for ( int k = 0; k < 5; ++k ) map.TryEmplace( k, k );

    EXPECT_TRUE( map.Erase( 1 ) );

    EXPECT_EQ( map.Find( 1 ), nullptr );
    for ( int k : { 0, 2, 3, 4 } )
    {
        ASSERT_NE( map.Find( k ), nullptr ) << k;
        EXPECT_EQ( *map.Find( k ), k );
    }
    EXPECT_EQ( map.Size(), 4u );
}

// ─── Clear ───────────────────────────────────────────

TEST( FlatUnorderedMapTest, Clear_RemovesEverythingAndStaysUsable )
{
    FlatUnorderedMap<std::uint64_t, int> map;
    map.TryEmplace( 1, 1 );

    map.Clear();

    EXPECT_EQ( map.Size(), 0u );
    EXPECT_EQ( map.Find( 1 ), nullptr );
    EXPECT_TRUE( map.TryEmplace( 1, 2 ).second );
}

// ─── Against std::unordered_map ──────────────────────

TEST( FlatUnorderedMapTest, RandomInsertsAndErases_MatchStdUnorderedMap )
{
    FlatUnorderedMap<std::uint64_t, int> map( 1 );
    std::unordered_map<std::uint64_t, int> reference;
    std::mt19937 rng( 1234 );

    for ( int step = 0; step < 20000; ++step )
    {
        std::uint64_t const key = rng() % 200;
        if ( rng() % 2 )
            EXPECT_EQ( map.TryEmplace( key, step ).second, reference.try_emplace( key, step ).second );
        else
            EXPECT_EQ( map.Erase( key ), reference.erase( key ) == 1 );
        ASSERT_EQ( map.Size(), reference.size() ) << "step " << step;
    }

    for ( std::uint64_t key = 0; key < 200; ++key )
    {
        auto const it = reference.find( key );
        int const* value = map.Find( key );
        ASSERT_EQ( value != nullptr, it != reference.end() ) << key;
        if ( value ) EXPECT_EQ( *value, it->second );
    }
}

}
