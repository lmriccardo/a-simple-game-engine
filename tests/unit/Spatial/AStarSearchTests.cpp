#include <cstdlib>
#include <numbers>

#include <gtest/gtest.h>

#include <ASGE/Core/Spatial/NavGrid/AStarSearch.hpp>

namespace
{

using namespace asge::spatial::navgrid;

constexpr float k_Diag = std::numbers::sqrt2_v<float>;

NavGridSpec Spec( std::size_t inW, std::size_t inH, GridDirectionType inConn = GridDirectionType::Way8 )
{
    NavGridSpec spec;
    spec.m_Shape = { inW, inH };
    spec.m_Connectivity = inConn;
    spec.m_LayerCount = 2;
    return spec;
}

class AStarSearchTest : public ::testing::Test
{
protected:
    SearchWorkspace   workspace;
    std::vector<Cell> path;

    EAStarSearchResult Find( NavGrid& inGrid, Cell inStart, Cell inGoal,
        Footprint inAgent = { 0, 0, k_AllLayers }, int inBudget = 10000 )
    {
        inGrid.RebuildIndex();
        return FindPath( inGrid, { inStart, inGoal, inAgent, inBudget }, workspace, path );
    }

    // Checks the path is a chain of walkable neighbours and returns its cost
    float PathCost( NavGrid const& inGrid ) const
    {
        float cost = 0.0f;
        for ( std::size_t ii = 1; ii < path.size(); ++ii )
        {
            auto const dx = std::abs( path[ii].x() - path[ii - 1].x() );
            auto const dy = std::abs( path[ii].y() - path[ii - 1].y() );
            EXPECT_TRUE( dx <= 1 && dy <= 1 && dx + dy > 0 ) << "gap at step " << ii;
            EXPECT_TRUE( inGrid.Walkable( path[ii] ) ) << "blocked at step " << ii;
            cost += ( dx + dy == 2 ? k_Diag : 1.0f ) * inGrid.CostAt( path[ii] );
        }
        return cost;
    }
};

// ─── DirectionCount ──────────────────────────────────

TEST_F( AStarSearchTest, DirectionCount_MatchesConnectivity )
{
    EXPECT_EQ( DirectionCount( GridDirectionType::Way4 ), 4u );
    EXPECT_EQ( DirectionCount( GridDirectionType::Way8 ), 8u );
}

// ─── Found ───────────────────────────────────────────

TEST_F( AStarSearchTest, FindPath_StartEqualsGoal_ReturnsSingleCell )
{
    NavGrid grid( Spec( 4, 4 ), 1.0f );

    ASSERT_EQ( Find( grid, { 1, 1 }, { 1, 1 } ), EAStarSearchResult::Found );
    ASSERT_EQ( path.size(), 1u );
    EXPECT_EQ( path.front(), ( Cell{ 1, 1 } ) );
}

TEST_F( AStarSearchTest, FindPath_Way8_TakesTheDiagonal )
{
    NavGrid grid( Spec( 5, 5 ), 1.0f );

    ASSERT_EQ( Find( grid, { 0, 0 }, { 4, 4 } ), EAStarSearchResult::Found );
    ASSERT_EQ( path.size(), 5u );
    EXPECT_EQ( path.front(), ( Cell{ 0, 0 } ) );
    EXPECT_EQ( path.back(), ( Cell{ 4, 4 } ) );
    EXPECT_NEAR( PathCost( grid ), 4 * k_Diag, 1e-4f );
}

TEST_F( AStarSearchTest, FindPath_Way4_NeverMovesDiagonally )
{
    NavGrid grid( Spec( 5, 5, GridDirectionType::Way4 ), 1.0f );

    ASSERT_EQ( Find( grid, { 0, 0 }, { 4, 4 } ), EAStarSearchResult::Found );
    ASSERT_EQ( path.size(), 9u );
    EXPECT_NEAR( PathCost( grid ), 8.0f, 1e-4f );
}

TEST_F( AStarSearchTest, FindPath_Wall_GoesThroughTheGap )
{
    NavGrid grid( Spec( 5, 5 ), 1.0f );
    grid.FillBlocked( { 2, 0, 3, 4 } );

    ASSERT_EQ( Find( grid, { 0, 0 }, { 4, 0 } ), EAStarSearchResult::Found );
    EXPECT_EQ( path.front(), ( Cell{ 0, 0 } ) );
    EXPECT_EQ( path.back(), ( Cell{ 4, 0 } ) );
    PathCost( grid );
}

TEST_F( AStarSearchTest, FindPath_BlockedCorner_IsNotCut )
{
    NavGrid grid( Spec( 2, 2 ), 1.0f );
    grid.SetCost( { 1, 0 }, 0.0f );

    ASSERT_EQ( Find( grid, { 0, 0 }, { 1, 1 } ), EAStarSearchResult::Found );
    ASSERT_EQ( path.size(), 3u );
    EXPECT_EQ( path[1], ( Cell{ 0, 1 } ) );
}

TEST_F( AStarSearchTest, FindPath_ExpensiveTerrain_IsAvoided )
{
    NavGrid grid( Spec( 5, 3 ), 1.0f );
    grid.SetCost( { 2, 1 }, 10.0f );

    ASSERT_EQ( Find( grid, { 0, 1 }, { 4, 1 } ), EAStarSearchResult::Found );
    for ( Cell const& c : path ) EXPECT_NE( c, ( Cell{ 2, 1 } ) );
    EXPECT_NEAR( PathCost( grid ), 2.0f + 2 * k_Diag, 1e-4f );
}

TEST_F( AStarSearchTest, FindPath_ObstacleOnAnotherLayer_IsIgnored )
{
    NavGrid grid( Spec( 3, 1 ), 1.0f );
    grid.FillBlocked( { 1, 0, 2, 1 }, 0b10u );

    EXPECT_EQ( Find( grid, { 0, 0 }, { 2, 0 }, { 0, 0, 0b01u } ), EAStarSearchResult::Found );
    EXPECT_EQ( Find( grid, { 0, 0 }, { 2, 0 }, { 0, 0, 0b10u } ), EAStarSearchResult::NotFound );
}

TEST_F( AStarSearchTest, Walkable_IgnoresLayersTheGridDoesNotHave )
{
    NavGrid grid( Spec( 3, 3 ), 1.0f );
    grid.FillBlocked( { 1, 1, 2, 2 } );

    EXPECT_TRUE( grid.Walkable( { 1, 1 }, 0b100u ) );
    EXPECT_FALSE( grid.Walkable( { 1, 1 }, 0b101u ) );
}

TEST_F( AStarSearchTest, FindPath_Terrain_BlocksAnAgentWithNoLayers )
{
    NavGrid grid( Spec( 5, 5 ), 1.0f );
    grid.SetCost( { 3, 2 }, 0.0f );
    grid.FillBlocked( { 1, 2, 2, 3 } );

    EXPECT_EQ( Find( grid, { 2, 2 }, { 2, 2 }, { 1, 1, 0u } ), EAStarSearchResult::StartBlocked );

    grid.SetCost( { 3, 2 }, 1.0f );
    EXPECT_EQ( Find( grid, { 2, 2 }, { 2, 2 }, { 1, 1, 0u } ), EAStarSearchResult::Found );
}

// ─── Footprint ───────────────────────────────────────

TEST_F( AStarSearchTest, FindPath_Footprint_IsBlockedByAnObstacleOnEverySide )
{
    for ( Cell const side : { Cell{ 1, 2 }, Cell{ 3, 2 }, Cell{ 2, 1 }, Cell{ 2, 3 } } )
    {
        NavGrid grid( Spec( 5, 5 ), 1.0f );
        grid.SetCost( side, 0.0f );

        EXPECT_EQ( Find( grid, { 2, 2 }, { 2, 2 }, { 1, 1, k_AllLayers } ),
            EAStarSearchResult::StartBlocked ) << side.x() << "," << side.y();
    }
}

TEST_F( AStarSearchTest, FindPath_Footprint_DoesNotFitThroughANarrowGap )
{
    NavGrid grid( Spec( 9, 7 ), 1.0f );
    grid.FillBlocked( { 4, 0, 5, 3 } );
    grid.FillBlocked( { 4, 4, 5, 7 } );

    EXPECT_EQ( Find( grid, { 1, 3 }, { 7, 3 } ), EAStarSearchResult::Found );
    EXPECT_EQ( Find( grid, { 1, 3 }, { 7, 3 }, { 1, 1, k_AllLayers } ),
        EAStarSearchResult::NotFound );
}

// ─── Failures ────────────────────────────────────────

TEST_F( AStarSearchTest, FindPath_BlockedOrOutsideStart_ReturnsStartBlocked )
{
    NavGrid grid( Spec( 3, 3 ), 1.0f );
    grid.SetCost( { 0, 0 }, 0.0f );

    EXPECT_EQ( Find( grid, { 0, 0 }, { 2, 2 } ), EAStarSearchResult::StartBlocked );
    EXPECT_EQ( Find( grid, { -1, 0 }, { 2, 2 } ), EAStarSearchResult::StartBlocked );
}

TEST_F( AStarSearchTest, FindPath_BlockedOrOutsideGoal_ReturnsGoalBlocked )
{
    NavGrid grid( Spec( 3, 3 ), 1.0f );
    grid.SetCost( { 2, 2 }, 0.0f );

    EXPECT_EQ( Find( grid, { 0, 0 }, { 2, 2 } ), EAStarSearchResult::GoalBlocked );
    EXPECT_EQ( Find( grid, { 0, 0 }, { 3, 0 } ), EAStarSearchResult::GoalBlocked );
}

TEST_F( AStarSearchTest, FindPath_WalledOffGoal_ReturnsNotFound )
{
    NavGrid grid( Spec( 5, 5 ), 1.0f );
    grid.FillBlocked( { 2, 0, 3, 5 } );

    EXPECT_EQ( Find( grid, { 0, 0 }, { 4, 4 } ), EAStarSearchResult::NotFound );
}

TEST_F( AStarSearchTest, FindPath_SmallBudget_ReturnsOverBudget )
{
    NavGrid grid( Spec( 10, 10 ), 1.0f );

    EXPECT_EQ( Find( grid, { 0, 0 }, { 9, 9 }, { 0, 0, k_AllLayers }, 2 ),
        EAStarSearchResult::OverBudget );
}

// ─── Workspace reuse ─────────────────────────────────

TEST_F( AStarSearchTest, FindPath_ReusedWorkspace_ForgetsThePreviousSearch )
{
    NavGrid grid( Spec( 5, 5 ), 1.0f );
    ASSERT_EQ( Find( grid, { 0, 0 }, { 4, 4 } ), EAStarSearchResult::Found );

    ASSERT_EQ( Find( grid, { 4, 0 }, { 0, 0 } ), EAStarSearchResult::Found );
    EXPECT_EQ( path.front(), ( Cell{ 4, 0 } ) );
    EXPECT_NEAR( PathCost( grid ), 4.0f, 1e-4f );

    NavGrid bigger( Spec( 8, 8 ), 1.0f );
    ASSERT_EQ( Find( bigger, { 0, 0 }, { 7, 7 } ), EAStarSearchResult::Found );
    EXPECT_EQ( path.size(), 8u );
}

}
