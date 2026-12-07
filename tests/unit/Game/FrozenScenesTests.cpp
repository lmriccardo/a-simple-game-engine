#include <ASGE/Game/Resources/FrozenScenes.hpp>
#include <ASGE/Game/Systems/PhysicsSystem.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/Velocity.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Rigidbody.hpp>
#include <ASGE/Game/Signals.hpp>

#include <gtest/gtest.h>

namespace
{

using asge::ecs::Entity;
using asge::ecs::Registry;
using asge::game::components::Collider;
using asge::game::components::ResolutionType;
using asge::game::components::Rigidbody;
using asge::game::components::Transform;
using asge::game::components::Velocity;
using asge::game::resources::FrozenScenes;
using asge::game::resources::IsFrozen;
using asge::game::scene::SceneId;

class FrozenScenesTest : public ::testing::Test
{
protected:
    Registry m_Registry;

    Entity Make( char const* inScene )
    {
        auto entity = m_Registry.CreateEntity();
        EXPECT_TRUE( entity.IsOk() );
        if ( inScene ) EXPECT_TRUE( m_Registry.AddComponent( entity.Value(), SceneId{ inScene } ).IsOk() );
        return entity.Value();
    }

    Entity MakeMover( char const* inScene )
    {
        auto entity = Make( inScene );
        EXPECT_TRUE( m_Registry.AddComponent( entity, Transform{} ).IsOk() );
        EXPECT_TRUE( m_Registry.AddComponent( entity, Velocity{ 10.0f, 0.0f } ).IsOk() );
        return entity;
    }

    void Freeze( std::vector<std::string> inScenes ) { m_Registry.SetResource( FrozenScenes{ std::move( inScenes ) } ); }

    float X( Entity inEntity ) { return m_Registry.GetComponent<Transform>( inEntity ).Value().get().m_LocalCoordinates.x(); }
};

TEST_F(FrozenScenesTest, IsFrozen_NoResource_IsFalse)
{
    EXPECT_FALSE( IsFrozen( m_Registry, Make( "level" ) ) );
}

TEST_F(FrozenScenesTest, IsFrozen_SceneInTheSet_IsTrue)
{
    Freeze( { "level" } );
    EXPECT_TRUE( IsFrozen( m_Registry, Make( "level" ) ) );
}

TEST_F(FrozenScenesTest, IsFrozen_OtherScene_IsFalse)
{
    Freeze( { "level" } );
    EXPECT_FALSE( IsFrozen( m_Registry, Make( "pause" ) ) );
}

TEST_F(FrozenScenesTest, IsFrozen_EntityWithoutSceneId_IsFalse)
{
    Freeze( { "level" } );
    EXPECT_FALSE( IsFrozen( m_Registry, Make( nullptr ) ) );
}

TEST_F(FrozenScenesTest, MovementSystem_SkipsFrozenEntitiesOnly)
{
    auto frozen = MakeMover( "level" );
    auto live   = MakeMover( "pause" );
    Freeze( { "level" } );

    asge::game::systems::MovementSystem( m_Registry, 1.0f );

    EXPECT_FLOAT_EQ( X( frozen ), 0.0f );
    EXPECT_FLOAT_EQ( X( live ), 10.0f );
}

TEST_F(FrozenScenesTest, MovementSystem_ResumesFromTheSameVelocityOnceUnfrozen)
{
    auto entity = MakeMover( "level" );
    Freeze( { "level" } );
    asge::game::systems::MovementSystem( m_Registry, 1.0f );

    Freeze( {} );
    asge::game::systems::MovementSystem( m_Registry, 1.0f );

    EXPECT_FLOAT_EQ( X( entity ), 10.0f );
}

TEST_F(FrozenScenesTest, GravitySystem_SkipsFrozenEntitiesOnly)
{
    auto make = [&]( char const* inScene )
    {
        auto entity = Make( inScene );
        EXPECT_TRUE( m_Registry.AddComponent( entity, Velocity{} ).IsOk() );
        EXPECT_TRUE( m_Registry.AddComponent( entity, Rigidbody{ .m_AffectedByGravity = true } ).IsOk() );
        return entity;
    };
    auto frozen = make( "level" );
    auto live   = make( "pause" );
    Freeze( { "level" } );

    asge::game::systems::GravitySystem( m_Registry, 1.0f );

    EXPECT_FLOAT_EQ( m_Registry.GetComponent<Velocity>( frozen ).Value().get().m_DY, 0.0f );
    EXPECT_GT( m_Registry.GetComponent<Velocity>( live ).Value().get().m_DY, 0.0f );
}

TEST_F(FrozenScenesTest, CollisionSystem_FreezingAnOverlappingTriggerPairEmitsNoExit)
{
    auto trigger = [&]( float inX )
    {
        auto entity = Make( "level" );
        EXPECT_TRUE( m_Registry.AddComponent( entity,
            Transform{ .m_LocalCoordinates = { inX, 0.0f }, .m_WorldCoordinates = { inX, 0.0f } } ).IsOk() );
        EXPECT_TRUE( m_Registry.AddComponent( entity, Collider{
            .m_LocalBounds = asge::math::Rect{ 0.0f, 0.0f, 10.0f, 10.0f },
            .m_Resolution = ResolutionType::Trigger } ).IsOk() );
        return entity;
    };
    trigger( 0.0f );
    trigger( 6.0f );

    int exits = 0;
    auto connection = asge::game::signals::OnCollisionTriggerExit().Connect(
        [&]( Entity, Entity ) { ++exits; } );

    asge::game::systems::PhysicsState state;
    asge::game::systems::CollisionSystem( m_Registry, state );  // enter
    Freeze( { "level" } );
    asge::game::systems::CollisionSystem( m_Registry, state );  // frozen: pair carried over

    EXPECT_EQ( exits, 0 );
    connection.Disconnect();
}

}
