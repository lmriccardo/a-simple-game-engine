#include <ASGE/Core/Spatial/NavGrid/NavBake.hpp>

#include <gtest/gtest.h>

#include <string>
#include <type_traits>
#include <vector>

namespace
{

using asge::math::Rect;
using asge::spatial::navgrid::NavGrid;
using asge::spatial::navgrid::NavGridSpec;
using asge::spatial::navgrid::Obstacle;

NavGrid MakeGrid()
{
    NavGridSpec spec;
    spec.m_Shape = asge::math::Size2{ 6, 4 };
    return NavGrid( spec );
}

// One string per row: '#' blocked, '.' walkable.
std::vector<std::string> ToMap( NavGrid const& inGrid )
{
    std::vector<std::string> map;
    for ( std::int64_t y = 0; y < inGrid.Shape().y(); ++y )
    {
        std::string row;
        for ( std::int64_t x = 0; x < inGrid.Shape().x(); ++x )
        {
            row += inGrid.Walkable( { x, y } ) ? '.' : '#';
        }
        map.push_back( row );
    }
    return map;
}

std::vector<std::string> Bake( Rect inObstacle )
{
    NavGrid grid = MakeGrid();
    const std::vector<Obstacle> obstacles{ { inObstacle } };
    BakeAll( grid, obstacles, 1.0f );
    return ToMap( grid );
}

using Map = std::vector<std::string>;

const Map k_Open{ "......", "......", "......", "......" };

TEST(NavGrid, BakeBlocksAnObstacleSmallerThanACell)
{
    EXPECT_EQ(Bake({ 2.2f, 1.2f, 0.5f, 0.5f }), (Map{ "......", "..#...", "......", "......" }));
}

TEST(NavGrid, BakeBlocksEveryCellAnObstacleTouches)
{
    EXPECT_EQ(Bake({ 1.5f, 0.5f, 2.0f, 2.0f }), (Map{ ".###..", ".###..", ".###..", "......" }));
}

TEST(NavGrid, BakeDoesNotSpillPastAnEdgeOnACellBoundary)
{
    EXPECT_EQ(Bake({ 1.0f, 1.0f, 2.0f, 2.0f }), (Map{ "......", ".##...", ".##...", "......" }));
}

TEST(NavGrid, BakeClipsAnObstacleStickingOutOfTheGrid)
{
    EXPECT_EQ(Bake({ 4.0f, -3.0f, 9.0f, 4.0f }), (Map{ "....##", "......", "......", "......" }));
    EXPECT_EQ(Bake({ -2.0f, 2.0f, 3.0f, 9.0f }), (Map{ "......", "......", "#.....", "#....." }));
}

TEST(NavGrid, BakeIgnoresAnObstacleOutsideTheGrid)
{
    EXPECT_EQ(Bake({ -9.0f, 1.0f, 2.0f, 2.0f }), k_Open);
    EXPECT_EQ(Bake({ 9.0f, 1.0f, 2.0f, 2.0f }), k_Open);
}

TEST(NavGrid, AnyBlockedTakesHalfOpenRegions)
{
    NavGrid grid = MakeGrid();
    const std::vector<Obstacle> obstacles{ { { 2.0f, 1.0f, 1.0f, 1.0f } } };
    BakeAll( grid, obstacles, 1.0f );

    EXPECT_TRUE(grid.AnyBlocked({ 2, 1, 3, 2 }));
    EXPECT_FALSE(grid.AnyBlocked({ 0, 0, 2, 4 }));  // ends where the obstacle starts
    EXPECT_FALSE(grid.AnyBlocked({ 3, 0, 6, 4 }));  // reaches the grid edge
    EXPECT_TRUE(grid.AnyBlocked({ 3, 0, 7, 4 }));   // past the edge counts as blocked
}

TEST(NavGrid, MinCostFollowsTheCostsWritten)
{
    NavGrid grid = MakeGrid();

    BakeAll( grid, {}, 3.0f );
    EXPECT_FLOAT_EQ(grid.MinCost(), 3.0f);

    grid.SetCost({ 1, 1 }, 2.0f);
    EXPECT_FLOAT_EQ(grid.MinCost(), 2.0f);

    grid.Reset(5.0f);
    EXPECT_FLOAT_EQ(grid.MinCost(), 5.0f);

    NavGridSpec spec;
    spec.m_Shape = asge::math::Size2{ 2, 2 };
    EXPECT_FLOAT_EQ(NavGrid( spec, 4.0f ).MinCost(), 4.0f);
}

TEST(NavGrid, CannotBeCopiedOrMoved)
{
    // Its blocked-cell index points back at the grid that built it.
    EXPECT_FALSE(std::is_copy_constructible_v<NavGrid>);
    EXPECT_FALSE(std::is_move_constructible_v<NavGrid>);
}

TEST(NavGrid, CellsOnlyChangeThroughItsOwnMethods)
{
    // Inheriting Grid2D would let At, Fill and Resize skip the bookkeeping.
    EXPECT_FALSE((std::is_base_of_v<asge::spatial::Grid2D<float>, NavGrid>));

    NavGrid grid = MakeGrid();
    grid.SetCost({ 2, 1 }, 7.0f);
    EXPECT_FLOAT_EQ(grid.CostAt({ 2, 1 }), 7.0f);
}

TEST(NavGrid, WritesMarkTheIndexDirtyUntilItIsRebuilt)
{
    NavGrid grid = MakeGrid();
    EXPECT_TRUE(grid.IsDirty());

    grid.Reset(1.0f);
    grid.RebuildIndex();
    EXPECT_FALSE(grid.IsDirty());

    grid.FillBlocked({ 2, 1, 3, 2 });
    EXPECT_TRUE(grid.IsDirty());
    grid.RebuildIndex();
    EXPECT_TRUE(grid.AnyBlocked({ 2, 1, 3, 2 }));

    grid.ClearBlocked({ 2, 1, 3, 2 });
    EXPECT_TRUE(grid.IsDirty());
    grid.RebuildIndex();
    EXPECT_FALSE(grid.AnyBlocked({ 0, 0, 6, 4 }));
}

TEST(NavGrid, RebuildCoversEveryCellChangedSinceTheLastOne)
{
    NavGrid grid = MakeGrid();
    grid.Reset(1.0f);
    grid.RebuildIndex();

    // Neither cell is above and left of the other.
    grid.FillBlocked({ 5, 0, 6, 1 });
    grid.SetCost({ 0, 3 }, 0.0f);
    grid.RebuildIndex();

    EXPECT_TRUE(grid.AnyBlocked({ 5, 0, 6, 1 }));
    EXPECT_TRUE(grid.AnyBlocked({ 0, 3, 1, 4 }));
    EXPECT_FALSE(grid.AnyBlocked({ 1, 1, 5, 3 }));
}

TEST(NavGrid, ObstaclesBlockOnlyTheirOwnLayers)
{
    NavGridSpec spec;
    spec.m_Shape = asge::math::Size2{ 4, 1 };
    spec.m_LayerCount = 2;
    NavGrid grid( spec, 1.0f );

    // Overlapping obstacles combine; terrain blocks every layer.
    grid.FillBlocked({ 0, 0, 2, 1 }, 0b01u);
    grid.FillBlocked({ 1, 0, 3, 1 }, 0b10u);
    grid.SetCost({ 3, 0 }, 0.0f);
    grid.RebuildIndex();

    EXPECT_EQ(grid.Occupancy({ 1, 0 }), 0b11u);
    EXPECT_TRUE(grid.Walkable({ 0, 0 }, 0b10u));
    EXPECT_FALSE(grid.Walkable({ 0, 0 }, 0b01u));
    EXPECT_FALSE(grid.AnyBlocked({ 0, 0, 1, 1 }, 0b10u));
    EXPECT_TRUE(grid.AnyBlocked({ 0, 0, 1, 1 }, 0b01u));
    EXPECT_TRUE(grid.AnyBlocked({ 3, 0, 4, 1 }, 0b10u));
    EXPECT_FLOAT_EQ(grid.CostAt({ 0, 0 }), 1.0f);
}

TEST(NavGridDeathTest, RejectsNegativeCostsAndRegionsOutsideTheGrid)
{
    NavGrid grid = MakeGrid();

    EXPECT_DEBUG_DEATH(grid.SetCost({ 0, 0 }, -1.0f), "");
    EXPECT_DEBUG_DEATH(grid.Reset(-1.0f), "");
    EXPECT_DEBUG_DEATH(grid.FillBlocked({ 0, 0, 7, 1 }), "");
}

TEST(NavGrid, RebakeMovesAnObstacleWithinTheDirtyRegion)
{
    NavGrid grid = MakeGrid();
    const std::vector<Obstacle> before{ { { 0.0f, 0.0f, 2.0f, 1.0f } }, { { 5.0f, 3.0f, 1.0f, 1.0f } } };
    const std::vector<Obstacle> after { { { 2.0f, 0.0f, 2.0f, 1.0f } }, { { 5.0f, 3.0f, 1.0f, 1.0f } } };
    BakeAll( grid, before, 1.0f );

    Rebake( grid, asge::spatial::RectRegion{ 0, 0, 4, 1 }, after );

    EXPECT_EQ(ToMap(grid), (Map{ "..##..", "......", "......", ".....#" }));
    EXPECT_FALSE(grid.IsDirty());
    EXPECT_FALSE(grid.AnyBlocked({ 0, 0, 2, 1 }));
    EXPECT_TRUE(grid.AnyBlocked({ 2, 0, 4, 1 }));
}

TEST(NavGrid, RebakeLeavesCellsOutsideTheDirtyRegionAlone)
{
    NavGrid grid = MakeGrid();
    BakeAll( grid, {}, 1.0f );
    grid.SetCost({ 4, 2 }, 7.0f);
    const std::vector<Obstacle> obstacles{ { { 0.0f, 0.0f, 6.0f, 2.0f } } };

    Rebake( grid, asge::spatial::RectRegion{ 1, 0, 3, 1 }, obstacles );

    EXPECT_EQ(ToMap(grid), (Map{ ".##...", "......", "......", "......" }));
    EXPECT_FLOAT_EQ(grid.CostAt({ 4, 2 }), 7.0f);
    EXPECT_FLOAT_EQ(grid.CostAt({ 0, 0 }), 1.0f);
}

TEST(NavGrid, RebakeClipsTheDirtyRegionToTheGrid)
{
    NavGrid grid = MakeGrid();
    BakeAll( grid, {}, 1.0f );

    grid.FillBlocked({ 0, 0, 6, 4 });
    grid.SetCost({ 5, 3 }, 3.0f);

    Rebake( grid, asge::spatial::RectRegion{ -5, -5, 99, 99 }, {} );

    EXPECT_EQ(ToMap(grid), k_Open);
    EXPECT_FLOAT_EQ(grid.CostAt({ 5, 3 }), 3.0f);
}

}
