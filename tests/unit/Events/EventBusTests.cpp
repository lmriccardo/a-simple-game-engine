#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include <ASGE/Core/Events/EventBus.hpp>

namespace
{

using namespace asge::events;

struct DamageEvent { int amount; };
struct HealEvent   { int amount; };
struct NameEvent   { std::string name; };

class EventBusTest : public ::testing::Test
{
protected:
    EventBus m_Bus;
};

// ─── Emit ─────────────────────────────────────────────

TEST_F(EventBusTest, Emit_NoSubscribers_DoesNothing)
{
    m_Bus.Emit( DamageEvent{ 5 } );
    SUCCEED();
}

TEST_F(EventBusTest, Emit_SubscribedHandler_ReceivesEventPayload)
{
    int received = 0;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& e ) { received = e.amount; } );

    m_Bus.Emit( DamageEvent{ 42 } );

    EXPECT_EQ( received, 42 );
}

TEST_F(EventBusTest, Emit_NonTrivialPayload_IsDeliveredIntact)
{
    std::string received;
    m_Bus.Subscribe<NameEvent>( [&]( NameEvent const& e ) { received = e.name; } );

    m_Bus.Emit( NameEvent{ "player" } );

    EXPECT_EQ( received, "player" );
}

TEST_F(EventBusTest, Emit_MultipleSubscribers_CalledInSubscriptionOrder)
{
    std::vector<int> order;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { order.push_back( 1 ); } );
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { order.push_back( 2 ); } );
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { order.push_back( 3 ); } );

    m_Bus.Emit( DamageEvent{ 1 } );

    EXPECT_EQ( order, ( std::vector<int>{ 1, 2, 3 } ) );
}

TEST_F(EventBusTest, Emit_RepeatedEmits_HandlerCalledEachTime)
{
    int calls = 0;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++calls; } );

    m_Bus.Emit( DamageEvent{ 1 } );
    m_Bus.Emit( DamageEvent{ 2 } );
    m_Bus.Emit( DamageEvent{ 3 } );

    EXPECT_EQ( calls, 3 );
}

// ─── Type routing ─────────────────────────────────────

TEST_F(EventBusTest, Emit_DifferentEventTypes_OnlyMatchingHandlersCalled)
{
    int damage = 0, heal = 0;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& e ) { damage += e.amount; } );
    m_Bus.Subscribe<HealEvent>( [&]( HealEvent const& e ) { heal += e.amount; } );

    m_Bus.Emit( DamageEvent{ 10 } );
    EXPECT_EQ( damage, 10 );
    EXPECT_EQ( heal, 0 );

    m_Bus.Emit( HealEvent{ 3 } );
    EXPECT_EQ( damage, 10 );
    EXPECT_EQ( heal, 3 );
}

TEST_F(EventBusTest, Emit_TypeWithoutSubscribers_DoesNotReachOtherTypes)
{
    int damage = 0;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++damage; } );

    m_Bus.Emit( HealEvent{ 1 } );

    EXPECT_EQ( damage, 0 );
}

TEST_F(EventBusTest, Emit_SeparateBuses_AreIndependent)
{
    EventBus other;
    int mine = 0, theirs = 0;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++mine; } );
    other.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++theirs; } );

    m_Bus.Emit( DamageEvent{ 1 } );

    EXPECT_EQ( mine, 1 );
    EXPECT_EQ( theirs, 0 );
}

// ─── Subscribe / Connection ───────────────────────────

TEST_F(EventBusTest, Subscribe_ReturnsConnectedConnection)
{
    auto conn = m_Bus.Subscribe<DamageEvent>( []( DamageEvent const& ) {} );

    EXPECT_TRUE( conn.IsConnected() );
    EXPECT_NE( conn.GetConnectionId(), 0u );
}

TEST_F(EventBusTest, Subscribe_DisconnectedHandler_NoLongerCalled)
{
    int a = 0, b = 0;
    auto connA = m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++a; } );
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++b; } );

    connA.Disconnect();
    m_Bus.Emit( DamageEvent{ 1 } );

    EXPECT_FALSE( connA.IsConnected() );
    EXPECT_EQ( a, 0 );
    EXPECT_EQ( b, 1 );
}

TEST_F(EventBusTest, Subscribe_LifetimeTokenAlive_HandlerCalled)
{
    int calls = 0;
    auto owner = std::make_shared<int>( 0 );
    auto conn = m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++calls; }, owner );

    m_Bus.Emit( DamageEvent{ 1 } );

    EXPECT_TRUE( conn.IsConnected() );
    EXPECT_EQ( calls, 1 );
}

TEST_F(EventBusTest, Subscribe_LifetimeTokenExpired_HandlerDropped)
{
    int calls = 0;
    auto owner = std::make_shared<int>( 0 );
    auto conn = m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++calls; }, owner );

    owner.reset();
    EXPECT_FALSE( conn.IsConnected() );

    m_Bus.Emit( DamageEvent{ 1 } );
    EXPECT_EQ( calls, 0 );
}

TEST_F(EventBusTest, Subscribe_DuringEmit_NewHandlerRunsFromNextEmit)
{
    int late = 0;
    bool subscribed = false;
    m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) {
        if ( subscribed ) return;
        subscribed = true;
        m_Bus.Subscribe<DamageEvent>( [&]( DamageEvent const& ) { ++late; } );
    } );

    m_Bus.Emit( DamageEvent{ 1 } );
    EXPECT_EQ( late, 0 );

    m_Bus.Emit( DamageEvent{ 1 } );
    EXPECT_EQ( late, 1 );
}

TEST_F(EventBusTest, Subscribe_BusDestroyed_ConnectionReportsDisconnected)
{
    auto bus = std::make_unique<EventBus>();
    auto conn = bus->Subscribe<DamageEvent>( []( DamageEvent const& ) {} );
    ASSERT_TRUE( conn.IsConnected() );

    bus.reset();

    EXPECT_FALSE( conn.IsConnected() );
    conn.Disconnect();
}

} // namespace
