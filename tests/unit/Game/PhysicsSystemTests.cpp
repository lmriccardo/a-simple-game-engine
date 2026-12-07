#include <ASGE/Game/Systems/PhysicsSystem.hpp>
#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/Math/Interpolation/CatmullRomSpline.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/Velocity.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Rigidbody.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Signals.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <utility>
#include <vector>

namespace
{

using asge::ecs::Entity;
using asge::ecs::Registry;
using asge::game::components::Collider;
using asge::game::components::CollisionLayer;
using asge::game::components::Path;
using asge::game::components::PathFollow;
using asge::game::components::ResolutionType;
using asge::game::components::Rigidbody;
using asge::game::components::Transform;
using asge::game::components::Velocity;
using asge::game::systems::PhysicsState;

Entity MakeCollider(Registry& inRegistry, float inX, float inY, float inW, float inH,
    ResolutionType inResolution = ResolutionType::Solid,
    CollisionLayer inLayer = 1u, CollisionLayer inMask = ~CollisionLayer{0})
{
    auto entity = inRegistry.CreateEntity();
    EXPECT_TRUE(entity.IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(),
        Transform{ .m_LocalCoordinates = {inX, inY}, .m_WorldCoordinates = {inX, inY} }).IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), Collider{
        .m_LocalBounds = asge::math::Rect{ 0.0f, 0.0f, inW, inH },
        .m_Resolution = inResolution,
        .m_Layer = inLayer,
        .m_Mask = inMask
    }).IsOk());
    return entity.Value();
}

// The collision-only slice of PhysicsUpdate (no GravitySystem/MovementSystem)
// -- just CollisionSystem, for tests that want deterministic collision
// behavior on its own.
void RunCollisionResolution(Registry& inRegistry, PhysicsState& inState)
{
    asge::game::systems::CollisionSystem(inRegistry, inState);
}

// ─── WorldBounds ─────────────────────────────────────────────────────────────

TEST(PhysicsSystemTest, WorldBounds_RectCollider_OffsetByTransformPosition)
{
    Transform t{ .m_WorldCoordinates = {10.0f, 20.0f} };
    Collider c{ .m_LocalBounds = asge::math::Rect{ 5.0f, 6.0f, 30.0f, 40.0f } };

    auto bounds = asge::game::systems::WorldBounds( t, c );

    ASSERT_TRUE( std::holds_alternative<asge::math::Rect>( bounds ) );
    auto const& rect = std::get<asge::math::Rect>( bounds );
    EXPECT_FLOAT_EQ( rect.m_X, 15.0f ); // 10 + 5
    EXPECT_FLOAT_EQ( rect.m_Y, 26.0f ); // 20 + 6
    EXPECT_FLOAT_EQ( rect.m_Width, 30.0f ); // shape size is untouched
    EXPECT_FLOAT_EQ( rect.m_Height, 40.0f );
}

TEST(PhysicsSystemTest, WorldBounds_CircleCollider_CenterOffsetByTransformPosition)
{
    Transform t{ .m_WorldCoordinates = {10.0f, 20.0f} };
    Collider c{ .m_LocalBounds = asge::math::Circle{ asge::math::Float2{ 5.0f, 6.0f }, 8.0f } };

    auto bounds = asge::game::systems::WorldBounds( t, c );

    ASSERT_TRUE( std::holds_alternative<asge::math::Circle>( bounds ) );
    auto const& circle = std::get<asge::math::Circle>( bounds );
    EXPECT_FLOAT_EQ( circle.m_Center.x(), 15.0f ); // 10 + 5
    EXPECT_FLOAT_EQ( circle.m_Center.y(), 26.0f ); // 20 + 6
    EXPECT_FLOAT_EQ( circle.m_Radius, 8.0f );      // radius is untouched
}

// ─── CollisionResolution — both entities movable ────────────────────────────

TEST(PhysicsSystemTest, TwoOverlappingMovableEntities_PushedApartEvenlyOnLeastPenetrationAxis)
{
    Registry registry;

    // Two 10x10 boxes overlapping by 4 on X, fully overlapping on Y (10) --
    // X is the axis of least penetration, so resolution happens along X.
    auto e1 = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);
    auto e2 = MakeCollider(registry, 6.0f, 0.0f, 10.0f, 10.0f);
    ASSERT_TRUE(registry.AddComponent(e1, Velocity{ .m_DX = 5.0f, .m_DY = 3.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e2, Velocity{ .m_DX = 5.0f, .m_DY = 3.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e1, Rigidbody{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(e2, Rigidbody{}).IsOk());

    PhysicsState state;
    RunCollisionResolution(registry, state);

    // Equal masses (Rigidbody{}'s default), so the total correction (4) is
    // split evenly, pushing each entity away from the other.
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), -2.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.x(), 8.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.y(), 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.y(), 0.0f);

    // Corrected axis (X) is zeroed on both; the untouched axis (Y) is left alone.
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(e1).Value().get().m_DX, 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(e2).Value().get().m_DX, 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(e1).Value().get().m_DY, 3.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(e2).Value().get().m_DY, 3.0f);
}

// ─── CollisionResolution — one entity static (no Velocity/Rigidbody) ────────

TEST(PhysicsSystemTest, MovableOverlappingStaticEntity_OnlyMovableGetsTheFullCorrection)
{
    Registry registry;

    auto movable = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);
    auto immovable = MakeCollider(registry, 6.0f, 0.0f, 10.0f, 10.0f); // e.g. static level geometry
    ASSERT_TRUE(registry.AddComponent(movable, Velocity{ .m_DX = 5.0f, .m_DY = 3.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(movable, Rigidbody{}).IsOk());

    PhysicsState state;
    RunCollisionResolution(registry, state);

    // The other side has neither a Velocity nor a Rigidbody, so the movable
    // entity absorbs the whole correction -- and the immovable one's
    // Transform is never touched.
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(movable).Value().get().m_WorldCoordinates.x(), -4.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(immovable).Value().get().m_WorldCoordinates.x(), 6.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(movable).Value().get().m_DX, 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(movable).Value().get().m_DY, 3.0f);
}

// ─── Compound bodies (a movable entity whose colliders are its children) ────

// A movable parent with no collider of its own, at the origin.
Entity MakeBody(Registry& inRegistry)
{
    auto entity = inRegistry.CreateEntity();
    EXPECT_TRUE(entity.IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), Transform{}).IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), Velocity{ .m_DX = 5.0f, .m_DY = 3.0f }).IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(entity.Value(), Rigidbody{}).IsOk());
    return entity.Value();
}

TEST(PhysicsSystemTest, ChildColliderHittingStaticWall_PushesTheParentBodyAndDragsItsChildren)
{
    Registry registry;
    auto const body = MakeBody(registry);
    auto const shape = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);
    auto const wall = MakeCollider(registry, 8.0f, 0.0f, 10.0f, 10.0f);
    asge::game::components::AttachChild(registry, body, shape);

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(body).Value().get().m_WorldCoordinates.x(), -2.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(shape).Value().get().m_WorldCoordinates.x(), -2.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(wall).Value().get().m_WorldCoordinates.x(), 8.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(body).Value().get().m_DX, 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(body).Value().get().m_DY, 3.0f);
}

TEST(PhysicsSystemTest, TwoShapesOfOneBodyTouchingTheSameWall_PushItOutOnlyOnce)
{
    Registry registry;
    auto const body = MakeBody(registry);
    auto const upper = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);
    auto const lower = MakeCollider(registry, 0.0f, 10.0f, 10.0f, 10.0f);
    MakeCollider(registry, 8.0f, 0.0f, 10.0f, 20.0f); // a tall wall both shapes overlap by 2
    asge::game::components::AttachChild(registry, body, upper);
    asge::game::components::AttachChild(registry, body, lower);

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(body).Value().get().m_WorldCoordinates.x(), -2.0f);
}

TEST(PhysicsSystemTest, OverlappingShapesOfTheSameBody_DoNotCollideWithEachOther)
{
    Registry registry;
    auto const body = MakeBody(registry);
    auto const first = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);
    auto const second = MakeCollider(registry, 5.0f, 0.0f, 10.0f, 10.0f);
    asge::game::components::AttachChild(registry, body, first);
    asge::game::components::AttachChild(registry, body, second);

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(body).Value().get().m_WorldCoordinates.x(), 0.0f);
}

// ─── CollisionResolution — no overlap / no movable entities ─────────────────

TEST(PhysicsSystemTest, TwoMovableNonOverlappingEntities_BothLeftUntouched)
{
    Registry registry;

    auto e1 = MakeCollider(registry, 0.0f, 0.0f, 5.0f, 5.0f);
    auto e2 = MakeCollider(registry, 20.0f, 0.0f, 5.0f, 5.0f);
    ASSERT_TRUE(registry.AddComponent(e1, Velocity{ .m_DX = 1.0f, .m_DY = 1.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e2, Velocity{ .m_DX = 2.0f, .m_DY = 2.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e1, Rigidbody{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(e2, Rigidbody{}).IsOk());

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.x(), 20.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(e1).Value().get().m_DX, 1.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Velocity>(e2).Value().get().m_DX, 2.0f);
}

TEST(PhysicsSystemTest, TwoOverlappingImmovableEntities_BothLeftUntouched)
{
    Registry registry;

    // Neither has a Velocity -- nothing is movable, so there's nothing to push.
    auto e1 = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);
    auto e2 = MakeCollider(registry, 6.0f, 0.0f, 10.0f, 10.0f);

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.x(), 6.0f);
}

// ─── CollisionResolution — incomplete entities ──────────────────────────────

TEST(PhysicsSystemTest, EntityMissingTransformOrCollider_SkippedNotCrashed)
{
    Registry registry;

    // Complete: participates in the view. The other two are each missing
    // one of the two components the view requires, so View<Transform,
    // Collider> must skip them rather than CollisionSystem crashing.
    auto complete = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f);

    auto colliderOnly = registry.CreateEntity();
    ASSERT_TRUE(colliderOnly.IsOk());
    ASSERT_TRUE(registry.AddComponent(colliderOnly.Value(),
        Collider{ .m_LocalBounds = asge::math::Rect{ 0.0f, 0.0f, 10.0f, 10.0f } }).IsOk());

    auto transformOnly = registry.CreateEntity();
    ASSERT_TRUE(transformOnly.IsOk());
    ASSERT_TRUE(registry.AddComponent(transformOnly.Value(), Transform{ .m_LocalCoordinates = {5.0f, 0.0f} }).IsOk());

    PhysicsState state;
    EXPECT_NO_THROW(RunCollisionResolution(registry, state));

    // Only one entity actually qualifies for the view, so nothing overlaps it.
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(complete).Value().get().m_WorldCoordinates.x(), 0.0f);
}

// ─── CollisionSystem — CollisionLayer/m_Mask filtering ─────────────────────

TEST(PhysicsSystemTest, DisjointLayerAndMask_OverlappingEntitiesAreNotPushedApart)
{
    Registry registry;

    // Same shapes/positions as the very first test in this file (would push
    // apart on X if layers didn't exclude the pair), but layer 1 vs layer 2,
    // and neither's mask includes the other's layer.
    auto e1 = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid, 1u, 1u);
    auto e2 = MakeCollider(registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid, 2u, 2u);
    ASSERT_TRUE(registry.AddComponent(e1, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e2, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e1, Rigidbody{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(e2, Rigidbody{}).IsOk());

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), 0.0f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.x(), 6.0f);
}

TEST(PhysicsSystemTest, OneSidedMaskMismatch_StillDoesNotCollide)
{
    Registry registry;

    // e1's mask includes e2's layer, but e2's mask does NOT include e1's --
    // LayersCanCollide requires both directions, so this must still skip
    // the pair rather than colliding because one side "agreed".
    auto e1 = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid, 1u, 3u); // layer 1, mask 1|2
    MakeCollider(registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid, 2u, 2u); // layer 2, mask 2 only
    ASSERT_TRUE(registry.AddComponent(e1, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e1, Rigidbody{}).IsOk());

    PhysicsState state;
    RunCollisionResolution(registry, state);

    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), 0.0f);
}

TEST(PhysicsSystemTest, OverlappingSharedLayerBit_StillCollidesNormally)
{
    Registry registry;

    // Different layers, but each mask includes the other's layer bit --
    // LayersCanCollide only needs the bitwise AND to be non-zero, not an
    // exact match.
    auto e1 = MakeCollider(registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid, 1u, 6u); // layer 1, mask 2|4
    MakeCollider(registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid, 2u, 1u); // layer 2, mask 1
    ASSERT_TRUE(registry.AddComponent(e1, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(registry.AddComponent(e1, Rigidbody{}).IsOk());

    PhysicsState state;
    RunCollisionResolution(registry, state);

    // e1 is the only movable side, so it absorbs the whole correction --
    // same shape as MovableOverlappingStaticEntity_OnlyMovableGetsTheFullCorrection.
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), -4.0f);
}

// ─── CollisionResolution — Trigger colliders ────────────────────────────────

// signals::OnCollisionTriggerEnter/Stay/Exit are process-wide signals (not
// per-Registry), so every test here must disconnect its own listeners in
// TearDown -- a listener left connected past its test would still fire
// (against a dangling capture) the next time any test runs collision
// resolution. m_Overlaps only tracks Enter, matching the old single-signal
// OnTriggerOverlap tests below (each calls RunCollisionResolution once, so
// a first-time overlap is exactly what Enter reports); the Stay/Exit tests
// further down use their own local connections instead.
class TriggerCollisionTest : public ::testing::Test
{
protected:
    Registry m_Registry;
    PhysicsState m_PhysicsState;
    std::vector<std::pair<Entity, Entity>> m_Overlaps;
    asge::events::Connection<Entity, Entity> m_Connection;

    void SetUp() override
    {
        m_Connection = asge::game::signals::OnCollisionTriggerEnter().Connect(
            [this]( Entity inA, Entity inB ) { m_Overlaps.emplace_back( inA, inB ); }
        );
    }

    void TearDown() override
    {
        m_Connection.Disconnect();
    }

    void RunCollisions() { RunCollisionResolution( m_Registry, m_PhysicsState ); }
};

TEST_F(TriggerCollisionTest, TwoOverlappingTriggers_FiresOnceAndAppliesNoPushOut)
{
    // Both movable (Velocity + Rigidbody) so a push-out would be visible if
    // CollisionSystem mistakenly applied one to a Trigger pair.
    auto e1 = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto e2 = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    ASSERT_TRUE(m_Registry.AddComponent(e1, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(e2, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(e1, Rigidbody{}).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(e2, Rigidbody{}).IsOk());

    RunCollisions();

    ASSERT_EQ(m_Overlaps.size(), 1u);
    EXPECT_EQ(m_Overlaps[0].first, e1);
    EXPECT_EQ(m_Overlaps[0].second, e2);

    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Transform>(e1).Value().get().m_WorldCoordinates.x(), 0.0f);
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.x(), 6.0f);
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Velocity>(e1).Value().get().m_DX, 5.0f); // not zeroed
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Velocity>(e2).Value().get().m_DX, 5.0f);
}

TEST_F(TriggerCollisionTest, TriggerOverlappingMovableSolid_FiresTriggerFirstAndSkipsPushOutOnBothSides)
{
    auto solid = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f); // default: Solid
    auto trigger = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    ASSERT_TRUE(m_Registry.AddComponent(solid, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(solid, Rigidbody{}).IsOk());

    RunCollisions();

    ASSERT_EQ(m_Overlaps.size(), 1u);
    EXPECT_EQ(m_Overlaps[0].first, trigger);  // the Trigger is always reported first ...
    EXPECT_EQ(m_Overlaps[0].second, solid);   // ... regardless of View's own pair order (solid was created first)

    // The Solid side is movable, but a Trigger pair never pushes anyone out.
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Transform>(solid).Value().get().m_WorldCoordinates.x(), 0.0f);
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Velocity>(solid).Value().get().m_DX, 5.0f);
}

TEST_F(TriggerCollisionTest, TriggerOverlappingStaticCollider_StillFires)
{
    // Neither side has a Velocity/Rigidbody -- confirms the trigger event
    // doesn't depend on either side being "movable" the way Solid does.
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto other = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f);

    RunCollisions();

    ASSERT_EQ(m_Overlaps.size(), 1u);
    EXPECT_EQ(m_Overlaps[0].first, trigger);
    EXPECT_EQ(m_Overlaps[0].second, other);
}

TEST_F(TriggerCollisionTest, NonOverlappingTriggerAndSolid_DoesNotFire)
{
    MakeCollider(m_Registry, 0.0f, 0.0f, 5.0f, 5.0f, ResolutionType::Trigger);
    MakeCollider(m_Registry, 50.0f, 0.0f, 5.0f, 5.0f);

    RunCollisions();

    EXPECT_TRUE(m_Overlaps.empty());
}

TEST_F(TriggerCollisionTest, DisjointLayerAndMask_TriggerDoesNotFireEvenWhenOverlapping)
{
    // Layer/mask filtering happens before CollisionSystem even looks at
    // ResolutionType, so it skips a Trigger pair just as silently as a
    // Solid one.
    MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger, 1u, 1u);
    MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger, 2u, 2u);

    RunCollisions();

    EXPECT_TRUE(m_Overlaps.empty());
}

TEST_F(TriggerCollisionTest, UnknownResolutionOnEitherSide_SkipsBothPushOutAndTrigger)
{
    // Unknown is reachable in practice from a Collider deserialized with an
    // unrecognized m_Resolution value -- CollisionSystem must ignore
    // the pair entirely rather than guessing Solid or Trigger.
    auto unknown = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Unknown);
    auto movable = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f);
    ASSERT_TRUE(m_Registry.AddComponent(movable, Velocity{ .m_DX = 5.0f }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(movable, Rigidbody{}).IsOk());

    RunCollisions();

    EXPECT_TRUE(m_Overlaps.empty());
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Transform>(movable).Value().get().m_WorldCoordinates.x(), 6.0f); // untouched
    EXPECT_FLOAT_EQ(m_Registry.GetComponent<Transform>(unknown).Value().get().m_WorldCoordinates.x(), 0.0f);
}

// ─── CollisionSystem — Enter/Stay/Exit across multiple frames ─────────

TEST_F(TriggerCollisionTest, StillOverlappingNextCall_FiresStayNotAnotherEnter)
{
    std::vector<std::pair<Entity, Entity>> stays;
    auto stayConnection = asge::game::signals::OnCollisionTriggerStay().Connect(
        [&stays]( Entity inA, Entity inB ) { stays.emplace_back( inA, inB ); }
    );

    auto e1 = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto e2 = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    RunCollisions(); // first call, new overlap -> Enter
    RunCollisions(); // still overlapping, same PhysicsState -> Stay, not another Enter

    stayConnection.Disconnect();

    EXPECT_EQ(m_Overlaps.size(), 1u); // Enter fired exactly once, on the first call
    ASSERT_EQ(stays.size(), 1u);      // Stay fired exactly once, on the second call
    EXPECT_EQ(stays[0].first, e1);
    EXPECT_EQ(stays[0].second, e2);
}

TEST_F(TriggerCollisionTest, NoLongerOverlappingNextCall_FiresExitOnce)
{
    std::vector<std::pair<Entity, Entity>> exits;
    auto exitConnection = asge::game::signals::OnCollisionTriggerExit().Connect(
        [&exits]( Entity inA, Entity inB ) { exits.emplace_back( inA, inB ); }
    );

    auto e1 = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto e2 = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    RunCollisions(); // first call, overlapping -> Enter

    // Move e2 out of range so the pair no longer overlaps on the next call.
    m_Registry.GetComponent<Transform>(e2).Value().get().m_WorldCoordinates.x() = 500.0f;
    RunCollisions(); // no longer overlapping, same PhysicsState -> Exit

    exitConnection.Disconnect();

    EXPECT_EQ(m_Overlaps.size(), 1u); // Enter fired once, on the first call only
    ASSERT_EQ(exits.size(), 1u);
    EXPECT_EQ(exits[0].first, e1);
    EXPECT_EQ(exits[0].second, e2);
}

TEST_F(TriggerCollisionTest, DestroyedOverlappingEntity_StillFiresExit)
{
    // CollisionSystem' doc comment calls this out explicitly: a pair
    // missing from this frame's contacts because one side no longer exists
    // must still resolve to Exit, the same as if it had simply moved away.
    std::vector<std::pair<Entity, Entity>> exits;
    auto exitConnection = asge::game::signals::OnCollisionTriggerExit().Connect(
        [&exits]( Entity inA, Entity inB ) { exits.emplace_back( inA, inB ); }
    );

    auto e1 = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto e2 = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    RunCollisions(); // Enter
    ASSERT_TRUE(m_Registry.DestroyEntity(e2).IsOk());
    RunCollisions(); // e2 no longer exists -> absent from this frame's contacts -> Exit

    exitConnection.Disconnect();

    ASSERT_EQ(exits.size(), 1u);
    EXPECT_EQ(exits[0].first, e1);
    EXPECT_EQ(exits[0].second, e2);
}

TEST_F(TriggerCollisionTest, AllCollidersRemoved_StillFiresExitAndNextOverlapIsEnterNotStay)
{
    // With no collider left the broad phase has nothing to build, but the
    // Exit pass and the previous-pairs update must still run -- otherwise the
    // stale pair survives and a later re-overlap is reported as Stay.
    std::vector<std::pair<Entity, Entity>> exits;
    std::vector<std::pair<Entity, Entity>> stays;
    auto exitConnection = asge::game::signals::OnCollisionTriggerExit().Connect(
        [&exits]( Entity inA, Entity inB ) { exits.emplace_back( inA, inB ); }
    );
    auto stayConnection = asge::game::signals::OnCollisionTriggerStay().Connect(
        [&stays]( Entity inA, Entity inB ) { stays.emplace_back( inA, inB ); }
    );

    auto e1 = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto e2 = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    RunCollisions(); // Enter
    ASSERT_TRUE(m_Registry.RemoveComponent<Collider>(e1).IsOk());
    ASSERT_TRUE(m_Registry.RemoveComponent<Collider>(e2).IsOk());
    RunCollisions(); // no colliders at all -> Exit

    ASSERT_TRUE(m_Registry.AddComponent(e1, Collider{
        .m_LocalBounds = asge::math::Rect{ 0.0f, 0.0f, 10.0f, 10.0f },
        .m_Resolution = ResolutionType::Trigger }).IsOk());
    ASSERT_TRUE(m_Registry.AddComponent(e2, Collider{
        .m_LocalBounds = asge::math::Rect{ 0.0f, 0.0f, 10.0f, 10.0f },
        .m_Resolution = ResolutionType::Trigger }).IsOk());
    RunCollisions(); // overlapping again -> a fresh Enter

    exitConnection.Disconnect();
    stayConnection.Disconnect();

    ASSERT_EQ(exits.size(), 1u);
    EXPECT_EQ(exits[0].first, e1);
    EXPECT_EQ(exits[0].second, e2);
    EXPECT_EQ(m_Overlaps.size(), 2u);
    EXPECT_TRUE(stays.empty());
}

// ─── PathFollowingSystem ─────────────────────────────────────────────────────

// Builds a route entity holding a Path whose m_Path is already built
// (bypassing asset::Resolver<Path> entirely -- these tests care about how
// PathFollowingSystem advances an already-resolved path, not about
// resolution itself, which AssetManagerTests already covers) plus a child
// entity with a Transform and a PathFollow.
struct PathScene
{
    Entity m_Route;
    Entity m_Follower;
};

PathScene MakePathFollower(Registry& inRegistry, std::vector<asge::math::Float2> const& inWaypoints,
    float inSpeed, bool inLoop = false)
{
    auto route = inRegistry.CreateEntity();
    EXPECT_TRUE(route.IsOk());
    Path path;
    path.m_Loop = inLoop;
    path.m_Waypoints = inWaypoints;
    path.m_Path = asge::math::CatmullRomSpline(inWaypoints);
    EXPECT_TRUE(inRegistry.AddComponent(route.Value(), path).IsOk());

    auto follower = inRegistry.CreateEntity();
    EXPECT_TRUE(follower.IsOk());
    EXPECT_TRUE(inRegistry.AddComponent(follower.Value(), Transform{}).IsOk());
    PathFollow pathFollow;
    pathFollow.m_Speed = inSpeed;
    EXPECT_TRUE(inRegistry.AddComponent(follower.Value(), pathFollow).IsOk());
    asge::game::components::AttachChild(inRegistry, route.Value(), follower.Value());

    return { route.Value(), follower.Value() };
}

TEST(PathFollowingSystemTest, AdvancesTraveledBySpeedTimesDeltaTimeAndMovesTheTransform)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    asge::game::systems::PathFollowingSystem(registry, 1.0f); // 5 units/s * 1s = 5 units

    auto pathResult = registry.GetComponent<PathFollow>(scene.m_Follower);
    ASSERT_TRUE(pathResult.IsOk());
    EXPECT_NEAR(pathResult.Value().get().m_Traveled, 5.0f, 1e-3f);
    EXPECT_FALSE(pathResult.Value().get().m_Finished);

    auto transformResult = registry.GetComponent<Transform>(scene.m_Follower);
    ASSERT_TRUE(transformResult.IsOk());
    EXPECT_NEAR(transformResult.Value().get().m_LocalCoordinates.x(), 5.0f, 1e-1f); // halfway along a straight 10-unit line
    EXPECT_NEAR(transformResult.Value().get().m_LocalCoordinates.y(), 0.0f, 1e-2f);
}

TEST(PathFollowingSystemTest, OrientsRotationToFaceTheTravelDirection)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    // Travelling straight along +X -- tangent (1, 0), so rotation is 0 radians.
    auto transformResult = registry.GetComponent<Transform>(scene.m_Follower);
    ASSERT_TRUE(transformResult.IsOk());
    EXPECT_NEAR(transformResult.Value().get().m_LocalRotation, 0.0f, 1e-2f);
}

TEST(PathFollowingSystemTest, AlignRotationDisabled_LeavesRotationUntouched)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {0.0f, 10.0f}}, 5.0f);
    registry.GetComponent<PathFollow>(scene.m_Follower).Value().get().m_AlignRotation = false;
    registry.GetComponent<Transform>(scene.m_Follower).Value().get().m_LocalRotation = 0.5f;

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    auto const& t = registry.GetComponent<Transform>(scene.m_Follower).Value().get();
    EXPECT_FLOAT_EQ(t.m_LocalRotation, 0.5f);
    EXPECT_NEAR(t.m_LocalCoordinates.y(), 5.0f, 1e-1f); // still moves
}

TEST(PathFollowingSystemTest, NonLoopingPath_ClampsAtTheEndAndMarksFinished)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    // One big step, far past the path's length.
    asge::game::systems::PathFollowingSystem(registry, 100.0f);

    auto pathResult = registry.GetComponent<PathFollow>(scene.m_Follower);
    ASSERT_TRUE(pathResult.IsOk());
    EXPECT_NEAR(pathResult.Value().get().m_Traveled, registry.GetComponent<Path>(scene.m_Route).Value().get().m_Path.Length(), 1e-3f);
    EXPECT_TRUE(pathResult.Value().get().m_Finished);

    auto transformResult = registry.GetComponent<Transform>(scene.m_Follower);
    ASSERT_TRUE(transformResult.IsOk());
    EXPECT_NEAR(transformResult.Value().get().m_LocalCoordinates.x(), 10.0f, 1e-1f); // clamped at the last waypoint
}

TEST(PathFollowingSystemTest, LoopingPath_WrapsTraveledPastTheEndInsteadOfFinishing)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f, /*inLoop=*/true);

    auto const length = registry.GetComponent<Path>(scene.m_Route).Value().get().m_Path.Length();

    // dt chosen so m_Traveled overshoots by exactly 1/4 of the path's length.
    float const dt = ( length * 1.25f ) / 5.0f;
    asge::game::systems::PathFollowingSystem(registry, dt);

    auto pathResult = registry.GetComponent<PathFollow>(scene.m_Follower);
    ASSERT_TRUE(pathResult.IsOk());
    EXPECT_NEAR(pathResult.Value().get().m_Traveled, length * 0.25f, 1e-2f); // wrapped rather than clamped
    EXPECT_FALSE(pathResult.Value().get().m_Finished);
}

TEST(PathFollowingSystemTest, FinishedPath_NoLongerAdvancesOnSubsequentCalls)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    asge::game::systems::PathFollowingSystem(registry, 100.0f); // finishes it
    auto const finishedTraveled = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get().m_Traveled;

    asge::game::systems::PathFollowingSystem(registry, 1.0f); // must be a no-op now

    auto pathResult = registry.GetComponent<PathFollow>(scene.m_Follower);
    ASSERT_TRUE(pathResult.IsOk());
    EXPECT_FLOAT_EQ(pathResult.Value().get().m_Traveled, finishedTraveled);
    EXPECT_TRUE(pathResult.Value().get().m_Finished);
}

TEST(PathFollowingSystemTest, Heading_IsTheUnitTangentEvenWithAlignRotationOff)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {0.0f, 10.0f}}, 5.0f); // straight down +Y
    registry.GetComponent<PathFollow>(scene.m_Follower).Value().get().m_AlignRotation = false;

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    auto const& heading = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get().m_Heading;
    EXPECT_NEAR(heading.x(), 0.0f, 1e-3f);
    EXPECT_NEAR(heading.y(), 1.0f, 1e-3f);
    EXPECT_FLOAT_EQ(registry.GetComponent<Transform>(scene.m_Follower).Value().get().m_LocalRotation, 0.0f); // rotation untouched
}

TEST(PathFollowingSystemTest, Heading_FollowsTheTangentAsTheRouteTurns)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}, {10.0f, 10.0f}}, 1.0f);
    auto const length = registry.GetComponent<Path>(scene.m_Route).Value().get().m_Path.Length();
    auto& follow = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get();

    asge::game::systems::PathFollowingSystem(registry, 0.05f * length); // start of the route: heading east-ish
    auto const early = follow.m_Heading;
    asge::game::systems::PathFollowingSystem(registry, 0.9f * length);  // end of the route: heading south-ish
    auto const late = follow.m_Heading;

    EXPECT_GT(early.x(), early.y());
    EXPECT_GT(late.y(), late.x());
    EXPECT_NEAR(std::hypot(late.x(), late.y()), 1.0f, 1e-3f);
}

TEST(PathFollowingSystemTest, Heading_KeepsTheLastValidValueOnADegenerateSegment)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {0.0f, 0.0f}}, 5.0f); // coincident points: NaN tangent
    auto& follow = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get();
    follow.m_Heading = { 0.0f, -1.0f };

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    EXPECT_TRUE(std::isfinite(follow.m_Heading.x()) && std::isfinite(follow.m_Heading.y()));
    EXPECT_FLOAT_EQ(follow.m_Heading.x(), 0.0f);
    EXPECT_FLOAT_EQ(follow.m_Heading.y(), -1.0f);
}

TEST(PathFollowingSystemTest, OnPathFinished_FiresOncePerRunWithTheFollower)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    std::vector<Entity> finished;
    auto conn = asge::game::signals::OnPathFinished().Connect([&finished](Entity inEntity) { finished.push_back(inEntity); });

    asge::game::systems::PathFollowingSystem(registry, 0.5f);   // mid-route: not yet
    EXPECT_TRUE(finished.empty());
    asge::game::systems::PathFollowingSystem(registry, 100.0f); // reaches the end
    asge::game::systems::PathFollowingSystem(registry, 1.0f);   // already finished: must not re-emit
    ASSERT_EQ(finished.size(), 1u);
    EXPECT_EQ(finished[0], scene.m_Follower);

    // Resetting the run lets it fire again.
    auto& follow = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get();
    follow.m_Finished = false;
    follow.m_Traveled = 0.0f;
    asge::game::systems::PathFollowingSystem(registry, 100.0f);
    conn.Disconnect();

    EXPECT_EQ(finished.size(), 2u);
}

TEST(PathFollowingSystemTest, OnPathFinished_NeverFiresForALoopingPath)
{
    Registry registry;
    MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f, /*inLoop=*/true);

    int count = 0;
    auto conn = asge::game::signals::OnPathFinished().Connect([&count](Entity) { ++count; });
    for ( int i = 0; i < 5; ++i ) asge::game::systems::PathFollowingSystem(registry, 3.0f);
    conn.Disconnect();

    EXPECT_EQ(count, 0);
}

TEST(PathFollowingSystemTest, PathFollowPause_StopsAdvancingAndLeavesTheTransformAlone)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    asge::game::systems::PathFollowingSystem(registry, 1.0f); // 5 units in
    ASSERT_TRUE(asge::game::components::PathFollowPause(registry, scene.m_Follower));
    auto const pausedAt = registry.GetComponent<Transform>(scene.m_Follower).Value().get().m_LocalCoordinates;

    asge::game::systems::PathFollowingSystem(registry, 1.0f);
    asge::game::systems::PathFollowingSystem(registry, 100.0f);

    auto const& follow = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get();
    EXPECT_NEAR(follow.m_Traveled, 5.0f, 1e-3f);
    EXPECT_FALSE(follow.m_Finished); // a long paused stretch must not run it off the end
    auto const& t = registry.GetComponent<Transform>(scene.m_Follower).Value().get();
    EXPECT_FLOAT_EQ(t.m_LocalCoordinates.x(), pausedAt.x());
    EXPECT_FLOAT_EQ(t.m_LocalCoordinates.y(), pausedAt.y());
}

TEST(PathFollowingSystemTest, PathFollowResume_ContinuesFromWhereItStopped)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    asge::game::systems::PathFollowingSystem(registry, 0.5f); // 2.5 units in
    asge::game::components::PathFollowPause(registry, scene.m_Follower);
    asge::game::systems::PathFollowingSystem(registry, 10.0f);
    ASSERT_TRUE(asge::game::components::PathFollowResume(registry, scene.m_Follower));
    asge::game::systems::PathFollowingSystem(registry, 0.5f); // another 2.5 units

    EXPECT_NEAR(registry.GetComponent<PathFollow>(scene.m_Follower).Value().get().m_Traveled, 5.0f, 1e-3f);
}

TEST(PathFollowingSystemTest, PathFollowPause_OnlyAffectsThatEntity)
{
    Registry registry;
    auto first = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);
    auto second = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    asge::game::components::PathFollowPause(registry, first.m_Follower);
    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    EXPECT_FLOAT_EQ(registry.GetComponent<PathFollow>(first.m_Follower).Value().get().m_Traveled, 0.0f);
    EXPECT_NEAR(registry.GetComponent<PathFollow>(second.m_Follower).Value().get().m_Traveled, 5.0f, 1e-3f);
}

TEST(PathFollowingSystemTest, PathFollowPause_ReturnsFalseWithoutAPathFollow)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);

    EXPECT_FALSE(asge::game::components::PathFollowPause(registry, scene.m_Route)); // has a Path, not a PathFollow
    EXPECT_FALSE(asge::game::components::PathFollowResume(registry, scene.m_Route));
    EXPECT_FALSE(asge::game::components::PathFollowPause(registry, Entity::Null()));
}

TEST(PathFollowingSystemTest, UnresolvedPath_SkippedNotCrashed)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);
    registry.GetComponent<Path>(scene.m_Route).Value().get().m_Path = asge::math::CatmullRomSpline{}; // never resolved -- no segments

    EXPECT_NO_THROW(asge::game::systems::PathFollowingSystem(registry, 1.0f));

    auto transformResult = registry.GetComponent<Transform>(scene.m_Follower);
    ASSERT_TRUE(transformResult.IsOk());
    EXPECT_FLOAT_EQ(transformResult.Value().get().m_LocalCoordinates.x(), 0.0f); // left untouched
}

TEST(PathFollowingSystemTest, FollowerWithoutParent_IsSkipped)
{
    Registry registry;
    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), PathFollow{}).IsOk());

    EXPECT_NO_THROW(asge::game::systems::PathFollowingSystem(registry, 1.0f));

    EXPECT_FLOAT_EQ(registry.GetComponent<PathFollow>(entity.Value()).Value().get().m_Traveled, 0.0f);
}

TEST(PathFollowingSystemTest, FollowerWithoutPathParent_WarnsOnlyOnceAndRearmsWhenPathReturns)
{
    Registry registry;
    auto entity = registry.CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(entity.Value(), PathFollow{}).IsOk());
    auto const warned = [&]() { return registry.GetComponent<PathFollow>(entity.Value()).Value().get().m_WarnedNoPath; };

    asge::game::systems::PathFollowingSystem(registry, 1.0f);
    EXPECT_TRUE(warned()); // logged on the first skipped frame, flagged so later frames stay silent

    asge::game::systems::PathFollowingSystem(registry, 1.0f);
    EXPECT_TRUE(warned());

    auto route = registry.CreateEntity();
    ASSERT_TRUE(route.IsOk());
    Path path;
    path.m_Path = asge::math::CatmullRomSpline(std::vector<asge::math::Float2>{{0.0f, 0.0f}, {10.0f, 0.0f}});
    ASSERT_TRUE(registry.AddComponent(route.Value(), path).IsOk());
    asge::game::components::AttachChild(registry, route.Value(), entity.Value());

    asge::game::systems::PathFollowingSystem(registry, 1.0f);
    EXPECT_FALSE(warned()); // a valid Path re-arms the warning
}

TEST(PathFollowingSystemTest, ParentWithoutPath_IsSkipped)
{
    Registry registry;
    auto parent = registry.CreateEntity();
    auto child = registry.CreateEntity();
    ASSERT_TRUE(parent.IsOk() && child.IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), Transform{}).IsOk());
    ASSERT_TRUE(registry.AddComponent(child.Value(), PathFollow{}).IsOk());
    asge::game::components::AttachChild(registry, parent.Value(), child.Value());

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    EXPECT_FLOAT_EQ(registry.GetComponent<PathFollow>(child.Value()).Value().get().m_Traveled, 0.0f);
}

TEST(PathFollowingSystemTest, OffsetsAreAddedToTheSampledPoint)
{
    Registry registry;
    auto scene = MakePathFollower(registry, {{0.0f, 0.0f}, {10.0f, 0.0f}}, 5.0f);
    auto& follow = registry.GetComponent<PathFollow>(scene.m_Follower).Value().get();
    follow.m_OffsetH = 3.0f;
    follow.m_OffsetV = -4.0f;

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    auto const& pos = registry.GetComponent<Transform>(scene.m_Follower).Value().get().m_LocalCoordinates;
    EXPECT_NEAR(pos.x(), 8.0f, 1e-1f);
    EXPECT_NEAR(pos.y(), -4.0f, 1e-2f);
}

TEST(PathFollowingSystemTest, ZeroLengthLoopingPath_FinishesInsteadOfProducingNaN)
{
    // Regression test: two coincident waypoints give HasSegments()==true but
    // Length()==0 -- looping used to fmod(traveled, 0.0f), which is NaN.
    Registry registry;
    auto scene = MakePathFollower(registry, {{5.0f, 5.0f}, {5.0f, 5.0f}}, 5.0f, /*inLoop=*/true);

    asge::game::systems::PathFollowingSystem(registry, 1.0f);

    auto pathResult = registry.GetComponent<PathFollow>(scene.m_Follower);
    ASSERT_TRUE(pathResult.IsOk());
    EXPECT_FALSE(std::isnan(pathResult.Value().get().m_Traveled));
    EXPECT_TRUE(pathResult.Value().get().m_Finished);

    auto transformResult = registry.GetComponent<Transform>(scene.m_Follower);
    ASSERT_TRUE(transformResult.IsOk());
    EXPECT_FALSE(std::isnan(transformResult.Value().get().m_LocalCoordinates.x()));
    EXPECT_FALSE(std::isnan(transformResult.Value().get().m_LocalCoordinates.y()));
    EXPECT_FALSE(std::isnan(transformResult.Value().get().m_LocalRotation));
}

// ─── CollisionSystem — per-entity trigger signals (Collider::OnEnter/Stay/Exit) ──

namespace
{
Collider& ColliderOf( Registry& inRegistry, Entity inEntity )
{
    return inRegistry.GetComponent<Collider>( inEntity ).Value().get();
}
}

TEST_F(TriggerCollisionTest, PerEntityEnter_TriggerReceivesTheOtherEntity)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    std::vector<Entity> received;
    ColliderOf( m_Registry, trigger ).OnEnter().Connect( [&]( Entity inOther ) { received.push_back( inOther ); } );

    RunCollisions();

    ASSERT_EQ(received.size(), 1u);
    EXPECT_EQ(received[0], solid);
}

TEST_F(TriggerCollisionTest, PerEntityEnter_TriggerCreatedAfterSolid_StillReceivesTheOtherEntity)
{
    // The broad phase may hand the pair over in either order; the trigger's
    // signal must fire with the solid regardless.
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    std::vector<Entity> received;
    ColliderOf( m_Registry, trigger ).OnEnter().Connect( [&]( Entity inOther ) { received.push_back( inOther ); } );

    RunCollisions();

    ASSERT_EQ(received.size(), 1u);
    EXPECT_EQ(received[0], solid);
}

TEST_F(TriggerCollisionTest, PerEntityEnter_SolidSideSignalIsNeverEmitted)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    int solidCalls = 0;
    ColliderOf( m_Registry, solid ).OnEnter().Connect( [&]( Entity ) { ++solidCalls; } );
    (void)trigger;

    RunCollisions();

    EXPECT_EQ(solidCalls, 0);
}

TEST_F(TriggerCollisionTest, PerEntityEnter_UnrelatedTriggerIsNotNotified)
{
    MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);
    auto farAway = MakeCollider(m_Registry, 500.0f, 500.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    int calls = 0;
    ColliderOf( m_Registry, farAway ).OnEnter().Connect( [&]( Entity ) { ++calls; } );

    RunCollisions();

    EXPECT_EQ(calls, 0);
}

TEST_F(TriggerCollisionTest, PerEntityEnter_TriggerVsTrigger_EachSideReceivesTheOther)
{
    auto t1 = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto t2 = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    std::vector<Entity> seenByT1, seenByT2;
    ColliderOf( m_Registry, t1 ).OnEnter().Connect( [&]( Entity inOther ) { seenByT1.push_back( inOther ); } );
    ColliderOf( m_Registry, t2 ).OnEnter().Connect( [&]( Entity inOther ) { seenByT2.push_back( inOther ); } );

    RunCollisions();

    ASSERT_EQ(seenByT1.size(), 1u);
    ASSERT_EQ(seenByT2.size(), 1u);
    EXPECT_EQ(seenByT1[0], t2);
    EXPECT_EQ(seenByT2[0], t1);
}

TEST_F(TriggerCollisionTest, PerEntityStay_FiresOnSecondCallInsteadOfEnter)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    int enters = 0;
    std::vector<Entity> stays;
    ColliderOf( m_Registry, trigger ).OnEnter().Connect( [&]( Entity ) { ++enters; } );
    ColliderOf( m_Registry, trigger ).OnStay().Connect( [&]( Entity inOther ) { stays.push_back( inOther ); } );

    RunCollisions();
    RunCollisions();

    EXPECT_EQ(enters, 1);
    ASSERT_EQ(stays.size(), 1u);
    EXPECT_EQ(stays[0], solid);
}

TEST_F(TriggerCollisionTest, PerEntityExit_FiresWhenTheOtherMovesAway)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    std::vector<Entity> exits;
    ColliderOf( m_Registry, trigger ).OnExit().Connect( [&]( Entity inOther ) { exits.push_back( inOther ); } );

    RunCollisions();
    m_Registry.GetComponent<Transform>(solid).Value().get().m_WorldCoordinates.x() = 500.0f;
    RunCollisions();

    ASSERT_EQ(exits.size(), 1u);
    EXPECT_EQ(exits[0], solid);
}

TEST_F(TriggerCollisionTest, PerEntityExit_OtherDestroyed_SurvivingTriggerStillNotified)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    std::vector<Entity> exits;
    ColliderOf( m_Registry, trigger ).OnExit().Connect( [&]( Entity inOther ) { exits.push_back( inOther ); } );

    RunCollisions();
    ASSERT_TRUE(m_Registry.DestroyEntity(solid).IsOk());
    RunCollisions();

    ASSERT_EQ(exits.size(), 1u);
    EXPECT_EQ(exits[0], solid);
}

TEST_F(TriggerCollisionTest, PerEntityExit_TriggerDestroyed_DoesNotCrashAndNothingIsEmitted)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    int exits = 0;
    ColliderOf( m_Registry, trigger ).OnExit().Connect( [&]( Entity ) { ++exits; } );

    RunCollisions();
    ASSERT_TRUE(m_Registry.DestroyEntity(trigger).IsOk());
    RunCollisions();

    EXPECT_EQ(exits, 0);
}

TEST_F(TriggerCollisionTest, PerEntityEnter_HandlerDestroyingTheTrigger_IsSafe)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    int calls = 0;
    ColliderOf( m_Registry, trigger ).OnEnter().Connect( [&]( Entity )
    {
        ++calls;
        EXPECT_TRUE(m_Registry.DestroyEntity(trigger).IsOk()); // takes its own signal with it mid-emit
    } );

    RunCollisions();

    EXPECT_EQ(calls, 1);
}

TEST_F(TriggerCollisionTest, PerEntityExit_TriggerBecameSolidMidOverlap_StillNotifiesFormerTrigger)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    std::vector<Entity> exits;
    ColliderOf( m_Registry, trigger ).OnExit().Connect( [&]( Entity inOther ) { exits.push_back( inOther ); } );

    RunCollisions();
    ColliderOf( m_Registry, trigger ).m_Resolution = ResolutionType::Solid; // now a plain solid pair
    RunCollisions();

    ASSERT_EQ(exits.size(), 1u);
    EXPECT_EQ(exits[0], solid);
}

TEST_F(TriggerCollisionTest, PerEntityExit_SolidSideListenerIsNotNotified)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);
    auto solid   = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);
    (void)trigger;

    int solidExits = 0;
    ColliderOf( m_Registry, solid ).OnExit().Connect( [&]( Entity ) { ++solidExits; } );

    RunCollisions();
    m_Registry.GetComponent<Transform>(solid).Value().get().m_WorldCoordinates.x() = 500.0f;
    RunCollisions();

    EXPECT_EQ(solidExits, 0);
}

TEST_F(TriggerCollisionTest, PerEntityEnter_SolidBecameTriggerMidOverlap_FiresEnterOnNewTrigger)
{
    auto a = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);
    auto b = MakeCollider(m_Registry, 6.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Solid);

    std::vector<Entity> received;
    ColliderOf( m_Registry, a ).OnEnter().Connect( [&]( Entity inOther ) { received.push_back( inOther ); } );

    RunCollisions();
    ColliderOf( m_Registry, a ).m_Resolution = ResolutionType::Trigger;
    RunCollisions();

    ASSERT_EQ(received.size(), 1u);
    EXPECT_EQ(received[0], b);
}

TEST_F(TriggerCollisionTest, PerEntitySignals_AreNotCopiedWithTheCollider)
{
    auto trigger = MakeCollider(m_Registry, 0.0f, 0.0f, 10.0f, 10.0f, ResolutionType::Trigger);

    int calls = 0;
    ColliderOf( m_Registry, trigger ).OnEnter().Connect( [&]( Entity ) { ++calls; } );

    Collider copy = ColliderOf( m_Registry, trigger );

    EXPECT_EQ(copy.m_OnEnter.TryGet(), nullptr);          // a duplicate starts without the original's listeners
    EXPECT_NE(ColliderOf( m_Registry, trigger ).m_OnEnter.TryGet(), nullptr);

    Collider moved = std::move( ColliderOf( m_Registry, trigger ) );
    EXPECT_NE(moved.m_OnEnter.TryGet(), nullptr);         // a move (pool swap-remove) keeps them
}

}
