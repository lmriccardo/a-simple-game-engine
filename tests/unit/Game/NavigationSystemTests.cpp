#include <gtest/gtest.h>

#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/NavArea.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Systems/NavigationSystem.hpp>

using namespace asge::game::components;

namespace
{

asge::ecs::Entity AddObstacle( asge::ecs::Registry& ioRegistry, float inX )
{
    auto const e = ioRegistry.CreateEntity().Value();
    Transform t;
    t.m_WorldCoordinates = { inX, 0.0f };
    Collider c;
    c.m_LocalBounds = asge::math::Rect{ 0.0f, 0.0f, 1.0f, 1.0f };
    (void)ioRegistry.AddComponent( e, t );
    (void)ioRegistry.AddComponent( e, std::move(c) );
    (void)ioRegistry.AddComponent( e, NavObstacle{} );
    return e;
}

}

TEST(NavBakeSystemTest, FollowsObstaclesAsTheyAreAddedMovedAndRemoved)
{
    asge::ecs::Registry registry;
    auto const areaEntity = registry.CreateEntity().Value();
    NavArea area;
    area.m_Shape = { 8u, 1u };
    (void)registry.AddComponent( areaEntity, area );

    auto const bake = [&]{ asge::game::systems::NavBakeSystem( registry ); };
    auto const blocked = [&]
    {
        auto const* grid = registry.GetComponent<NavArea>( areaEntity ).Value().get().m_Grid;
        std::string cells;
        for ( int x = 0; x < 8; ++x ) cells += grid->Walkable( { x, 0 } ) ? '.' : '#';
        return cells;
    };

    bake();
    EXPECT_EQ(blocked(), "........");

    auto const a = AddObstacle( registry, 1.0f );
    auto const b = AddObstacle( registry, 3.0f );
    auto const c = AddObstacle( registry, 5.0f );
    bake();
    EXPECT_EQ(blocked(), ".#.#.#..");

    registry.GetComponent<Transform>( a ).Value().get().m_WorldCoordinates = { 7.0f, 0.0f };
    bake();
    EXPECT_EQ(blocked(), "...#.#.#");

    // Two removals in one frame: the entry swapped into an erased slot is visited too
    (void)registry.DestroyEntity( a );
    registry.DisableEntity( b );
    bake();
    EXPECT_EQ(blocked(), ".....#..");

    (void)registry.RemoveComponent<NavObstacle>( c );
    bake();
    EXPECT_EQ(blocked(), "........");

    AddObstacle( registry, 2.0f );
    bake();
    EXPECT_EQ(blocked(), "..#.....");

    auto& stored = registry.GetComponent<NavArea>( areaEntity ).Value().get();
    stored.m_BaseCost = 3.0f;
    bake();
    EXPECT_EQ(blocked(), "..#.....");
    EXPECT_FLOAT_EQ(stored.m_Grid->CostAt( { 0, 0 } ), 3.0f);
}
