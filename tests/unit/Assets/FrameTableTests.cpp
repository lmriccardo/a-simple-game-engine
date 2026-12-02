#include <ASGE/Game/Assets/FrameTable.hpp>
#include <ASGE/Core/Errors.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{

using namespace asge::game::asset;

// ─── FrameTable::Load ────────────────────────────────────────────────────────

class FrameTableLoadTest : public ::testing::Test
{
protected:
    std::filesystem::path m_Path;

    void SetUp() override
    {
        auto const uniqueName = "asge_frametable_test_"
            + std::to_string(reinterpret_cast<std::uintptr_t>(this)) + ".toml";
        m_Path = std::filesystem::temp_directory_path() / uniqueName;
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove(m_Path, ec);
    }

    void Write(std::string const& inContent) const
    {
        std::ofstream file(m_Path, std::ios::trunc);
        file << inContent;
    }
};

TEST_F(FrameTableLoadTest, ValidTableBuildsExpectedFrameGrid)
{
    Write(
        "[FrameTable]\n"
        "x = 0.0\n"
        "y = 0.0\n"
        "w = 8.0\n"
        "h = 8.0\n"
        "columns = 2\n"
        "count = 4\n"
    );

    auto result = FrameTable::Load(m_Path);
    ASSERT_TRUE(result.IsOk());
    ASSERT_EQ(result.Value().m_Frames.size(), 4u);
    EXPECT_FLOAT_EQ(result.Value().m_Frames[0].m_X, 0.0f); // col 0, row 0
    EXPECT_FLOAT_EQ(result.Value().m_Frames[1].m_X, 8.0f); // col 1, row 0
    EXPECT_FLOAT_EQ(result.Value().m_Frames[2].m_X, 0.0f); // wraps to col 0, row 1
    EXPECT_FLOAT_EQ(result.Value().m_Frames[2].m_Y, 8.0f);
}

TEST_F(FrameTableLoadTest, OffsetCellShiftsEveryFrame)
{
    Write(
        "[FrameTable]\n"
        "x = 100.0\n"
        "y = 50.0\n"
        "w = 4.0\n"
        "h = 4.0\n"
        "columns = 2\n"
        "count = 2\n"
    );

    auto result = FrameTable::Load(m_Path);
    ASSERT_TRUE(result.IsOk());
    ASSERT_EQ(result.Value().m_Frames.size(), 2u);
    EXPECT_FLOAT_EQ(result.Value().m_Frames[0].m_X, 100.0f);
    EXPECT_FLOAT_EQ(result.Value().m_Frames[0].m_Y, 50.0f);
    EXPECT_FLOAT_EQ(result.Value().m_Frames[1].m_X, 104.0f);
}

TEST_F(FrameTableLoadTest, MissingFrameTableSectionDefaultsToEmptyFrameListRatherThanError)
{
    // TOMLTableView::Table() auto-vivifies a missing table with every field
    // defaulted, matching every other Serializer<T>::FromToml in this
    // codebase -- a file with no "[FrameTable]" section at all still parses
    // successfully, just with zero frames.
    Write("title = \"not a frame table\"\n");

    auto result = FrameTable::Load(m_Path);
    ASSERT_TRUE(result.IsOk());
    EXPECT_TRUE(result.Value().m_Frames.empty());
}

TEST_F(FrameTableLoadTest, MissingOriginAssetDefaultsToEmptyRatherThanFailing)
{
    // Load() itself never rejects a clip missing m_OriginAsset (that's the
    // level editor's own "Load Asset..." import gate, not an engine-level
    // parse rule) -- it just defaults to empty, same as any other unset field.
    Write(
        "[FrameTable]\n"
        "x = 0.0\n"
        "y = 0.0\n"
        "w = 8.0\n"
        "h = 8.0\n"
        "columns = 2\n"
        "count = 4\n"
    );

    auto result = FrameTable::Load(m_Path);
    ASSERT_TRUE(result.IsOk());
    EXPECT_TRUE(result.Value().m_OriginAsset.empty());
}

TEST_F(FrameTableLoadTest, FrameDurationsAreReadAndFallBackWhereMissingOrNonPositive)
{
    Write(
        "[FrameTable]\n"
        "w = 8.0\n"
        "h = 8.0\n"
        "columns = 4\n"
        "count = 4\n"
        "frame_durations = [0.5, 0.0, 0.25]\n"
    );

    auto result = FrameTable::Load(m_Path);
    ASSERT_TRUE(result.IsOk());
    auto const& table = result.Value();
    EXPECT_FLOAT_EQ(table.FrameDuration(0, 0.1f), 0.5f);
    EXPECT_FLOAT_EQ(table.FrameDuration(1, 0.1f), 0.1f);  // non-positive entry
    EXPECT_FLOAT_EQ(table.FrameDuration(2, 0.1f), 0.25f);
    EXPECT_FLOAT_EQ(table.FrameDuration(3, 0.1f), 0.1f);  // past the end of the list
}

TEST_F(FrameTableLoadTest, NoFrameDurationsKeyLeavesListEmpty)
{
    Write("[FrameTable]\nw = 8.0\nh = 8.0\ncolumns = 1\ncount = 1\n");
    auto result = FrameTable::Load(m_Path);
    ASSERT_TRUE(result.IsOk());
    EXPECT_TRUE(result.Value().m_FrameDurations.empty());
}

TEST_F(FrameTableLoadTest, NonExistentPathReturnsError)
{
    auto result = FrameTable::Load(m_Path); // Never written by this test
    EXPECT_FALSE(result.IsOk());
}

TEST_F(FrameTableLoadTest, MalformedTomlReturnsError)
{
    Write("not a valid line\n");

    auto result = FrameTable::Load(m_Path);
    EXPECT_FALSE(result.IsOk());
}

// ─── FrameTable::Save ───────────────────────────────────────────────────────

class FrameTableSaveTest : public FrameTableLoadTest {};

TEST_F(FrameTableSaveTest, WritesASchemaLoadCanReadBack)
{
    auto const saveResult = FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 2.0f, 3.0f, 8.0f, 8.0f }, .m_Columns = 2, .m_Count = 3 }, "sprites/hero.png");
    ASSERT_TRUE(saveResult.IsOk());

    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    ASSERT_EQ(loadResult.Value().m_Frames.size(), 3u);
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[0].m_X, 2.0f);
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[0].m_Y, 3.0f);
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[1].m_X, 10.0f); // col 1, row 0
    EXPECT_EQ(loadResult.Value().m_OriginAsset, "sprites/hero.png");
}

TEST_F(FrameTableSaveTest, FrameDurationsRoundTrip)
{
    ASSERT_TRUE(FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 4.0f, 4.0f }, .m_Columns = 2, .m_Count = 2 }, "s.png", { 0.5f, 0.25f }).IsOk());
    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    ASSERT_EQ(loadResult.Value().m_FrameDurations.size(), 2u);
    EXPECT_FLOAT_EQ(loadResult.Value().m_FrameDurations[1], 0.25f);
}

TEST_F(FrameTableSaveTest, OverwritesAnExistingFileRatherThanFailing)
{
    Write("title = \"stale content\"\n");

    auto const saveResult = FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 4.0f, 4.0f }, .m_Columns = 1, .m_Count = 1 }, "sheet.png");
    ASSERT_TRUE(saveResult.IsOk());

    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    EXPECT_EQ(loadResult.Value().m_Frames.size(), 1u);
}

TEST_F(FrameTableSaveTest, WrittenFileIsRecognizedAsAFrameTable)
{
    auto const saveResult = FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 4.0f, 4.0f }, .m_Columns = 2, .m_Count = 4 }, "sheet.png");
    ASSERT_TRUE(saveResult.IsOk());

    EXPECT_TRUE(FrameTable::IsFrameTable(m_Path));
}

// ─── FrameTable::IsFrameTable ──────────────────────────────────────────────

class IsFrameTableTest : public FrameTableLoadTest {};

TEST_F(IsFrameTableTest, FileWithFrameTableTableReturnsTrue)
{
    Write(
        "[FrameTable]\n"
        "x = 0.0\n"
        "y = 0.0\n"
        "w = 8.0\n"
        "h = 8.0\n"
        "columns = 2\n"
        "count = 4\n"
    );

    EXPECT_TRUE(FrameTable::IsFrameTable(m_Path));
}

TEST_F(IsFrameTableTest, WellFormedTomlWithoutFrameTableTableReturnsFalse)
{
    // A scene file is also plain .toml -- IsFrameTable must actually check
    // for the [FrameTable] table, not just "is this valid TOML".
    Write(
        "[[entity]]\n"
        "[entity.Transform]\n"
        "x = 1.0\n"
    );

    EXPECT_FALSE(FrameTable::IsFrameTable(m_Path));
}

TEST_F(IsFrameTableTest, MalformedTomlReturnsFalseRatherThanError)
{
    Write("not a valid line\n");

    EXPECT_FALSE(FrameTable::IsFrameTable(m_Path));
}

TEST_F(IsFrameTableTest, NonExistentPathReturnsFalse)
{
    EXPECT_FALSE(FrameTable::IsFrameTable(m_Path)); // never written by this test
}

// ─── MakeGridFrames ─────────────────────────────────────────────────────────

TEST(MakeGridFramesTest, LaysOutFramesInRowMajorOrderAcrossColumns)
{
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Count = 4 } );

    ASSERT_EQ(frames.size(), 4u);
    EXPECT_FLOAT_EQ(frames[0].m_X, 0.0f);  EXPECT_FLOAT_EQ(frames[0].m_Y, 0.0f); // col 0, row 0
    EXPECT_FLOAT_EQ(frames[1].m_X, 8.0f);  EXPECT_FLOAT_EQ(frames[1].m_Y, 0.0f); // col 1, row 0
    EXPECT_FLOAT_EQ(frames[2].m_X, 16.0f); EXPECT_FLOAT_EQ(frames[2].m_Y, 0.0f); // col 2, row 0
    EXPECT_FLOAT_EQ(frames[3].m_X, 0.0f);  EXPECT_FLOAT_EQ(frames[3].m_Y, 8.0f); // wraps to col 0, row 1
    for ( auto const& frame : frames )
    {
        EXPECT_FLOAT_EQ(frame.m_Width, 8.0f);
        EXPECT_FLOAT_EQ(frame.m_Height, 8.0f);
    }
}

TEST(MakeGridFramesTest, OffsetSheetCellShiftsEveryFrameByThatOffset)
{
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 100.0f, 50.0f, 4.0f, 4.0f }, .m_Columns = 2, .m_Count = 2 } );

    ASSERT_EQ(frames.size(), 2u);
    EXPECT_FLOAT_EQ(frames[0].m_X, 100.0f);
    EXPECT_FLOAT_EQ(frames[0].m_Y, 50.0f);
    EXPECT_FLOAT_EQ(frames[1].m_X, 104.0f);
    EXPECT_FLOAT_EQ(frames[1].m_Y, 50.0f);
}

TEST(MakeGridFramesTest, CountSmallerThanGridSizeOnlyProducesThatManyFrames)
{
    // A 4-column, 2-row sheet (8 cells), but only 6 are actual animation frames.
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 10.0f, 10.0f }, .m_Columns = 4, .m_Count = 6 } );
    EXPECT_EQ(frames.size(), 6u);
}

TEST(MakeGridFramesTest, ZeroCountReturnsEmpty)
{
    EXPECT_TRUE(MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 4, .m_Count = 0 } ).empty());
}

TEST(MakeGridFramesTest, ZeroColumnsReturnsEmptyRatherThanDividingByZero)
{
    EXPECT_TRUE(MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 0, .m_Count = 4 } ).empty());
}

}

TEST(MakeGridFramesTest, ColumnMajorOrderWalksDownRowsBeforeAcrossColumns)
{
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 2,
                                                  .m_Count = 3, .m_Order = GridOrder::ColumnMajor } );
    ASSERT_EQ(frames.size(), 3u);
    EXPECT_FLOAT_EQ(frames[1].m_X, 0.0f);  // index 1 -> col 0, row 1
    EXPECT_FLOAT_EQ(frames[1].m_Y, 8.0f);
    EXPECT_FLOAT_EQ(frames[2].m_X, 8.0f);  // index 2 -> col 1, row 0
    EXPECT_FLOAT_EQ(frames[2].m_Y, 0.0f);
}

TEST(MakeGridFramesTest, FirstAndSpacingOffsetTheRange)
{
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 2,
                                                  .m_First = 1, .m_Count = 2, .m_Spacing = 2.0f } );
    ASSERT_EQ(frames.size(), 2u);
    EXPECT_FLOAT_EQ(frames[0].m_X, 10.0f); // index 1 -> col 1, row 0
    EXPECT_FLOAT_EQ(frames[1].m_X, 0.0f);  // index 2 -> col 0, row 1
    EXPECT_FLOAT_EQ(frames[1].m_Y, 10.0f);
}

TEST(MakeGridFramesTest, ColumnMajorWithZeroRowsReturnsEmpty)
{
    EXPECT_TRUE(MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Count = 3,
                                          .m_Order = GridOrder::ColumnMajor } ).empty());
}

TEST_F(FrameTableSaveTest, RoundTripsFirstSpacingAndColumnOrder)
{
    ASSERT_TRUE(FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 2,
                                                   .m_First = 1, .m_Count = 3, .m_Spacing = 1.0f,
                                                   .m_Order = GridOrder::ColumnMajor }, "s.png").IsOk());
    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    ASSERT_EQ(loadResult.Value().m_Frames.size(), 3u);
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[0].m_Y, 9.0f); // index 1 -> col 0, row 1
}

TEST_F(FrameTableSaveTest, LoadRejectsClipRunningPastKnownGrid)
{
    ASSERT_TRUE(FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 2, .m_Rows = 2,
                                                   .m_First = 3, .m_Count = 2 }, "s.png").IsOk());
    EXPECT_FALSE(FrameTable::Load(m_Path).IsOk());
}

// ─── Reversed clips ──────────────────────────────────────────────────────────

TEST(MakeGridFramesTest, ReverseReturnsTheSameRectsLastToFirst)
{
    GridSpec spec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 2, .m_First = 1, .m_Count = 4 };
    auto const forward = MakeGridFrames( spec );
    spec.m_Reverse = true;
    auto const reversed = MakeGridFrames( spec );

    ASSERT_EQ(reversed.size(), forward.size());
    for ( std::size_t i = 0; i < forward.size(); ++i )
    {
        EXPECT_FLOAT_EQ(reversed[i].m_X, forward[forward.size() - 1 - i].m_X);
        EXPECT_FLOAT_EQ(reversed[i].m_Y, forward[forward.size() - 1 - i].m_Y);
    }
}

TEST(MakeGridFramesTest, ReverseAppliesToColumnMajorOrderToo)
{
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 2,
                                                  .m_Count = 3, .m_Order = GridOrder::ColumnMajor, .m_Reverse = true } );
    ASSERT_EQ(frames.size(), 3u);
    EXPECT_FLOAT_EQ(frames[0].m_X, 8.0f); // index 2 -> col 1, row 0 comes first
    EXPECT_FLOAT_EQ(frames[2].m_X, 0.0f); // index 0 -> col 0, row 0 comes last
    EXPECT_FLOAT_EQ(frames[2].m_Y, 0.0f);
}

TEST(MakeGridFramesTest, ReverseOfASingleFrameIsUnchanged)
{
    auto const frames = MakeGridFrames( GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 2, .m_Count = 1,
                                                  .m_Reverse = true } );
    EXPECT_EQ(frames.size(), 1u);
}

TEST_F(FrameTableSaveTest, ReverseRoundTrips)
{
    ASSERT_TRUE(FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 1,
                                                   .m_Count = 3, .m_Reverse = true }, "s.png").IsOk());
    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    ASSERT_EQ(loadResult.Value().m_Frames.size(), 3u);
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[0].m_X, 16.0f);
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[2].m_X, 0.0f);
}

TEST_F(FrameTableSaveTest, ForwardClipWritesNoReverseKeyAndLoadsForward)
{
    ASSERT_TRUE(FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 1,
                                                   .m_Count = 3 }, "s.png").IsOk());
    std::ifstream file(m_Path);
    std::string const content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    EXPECT_EQ(content.find("reverse"), std::string::npos);

    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    EXPECT_FLOAT_EQ(loadResult.Value().m_Frames[0].m_X, 0.0f);
}

TEST_F(FrameTableSaveTest, ReversedClipKeepsFrameDurationsInPlaybackOrder)
{
    ASSERT_TRUE(FrameTable::Save(m_Path, GridSpec{ .m_Cell = { 0.0f, 0.0f, 8.0f, 8.0f }, .m_Columns = 3, .m_Rows = 1,
                                                   .m_Count = 3, .m_Reverse = true }, "s.png", { 0.1f, 0.2f, 0.3f }).IsOk());
    auto loadResult = FrameTable::Load(m_Path);
    ASSERT_TRUE(loadResult.IsOk());
    EXPECT_FLOAT_EQ(loadResult.Value().FrameDuration(0, 1.0f), 0.1f); // not flipped on load
    EXPECT_FLOAT_EQ(loadResult.Value().FrameDuration(2, 1.0f), 0.3f);
}
