#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>
#include <ASGE/Core/Formats/TOML/TOML_Parser.hpp>
#include <ASGE/Core/Configuration/ConfigurationManager.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{

using namespace asge::formats;
using namespace asge::config;

// ─── Set / SetArray on the root table ──────────────────────────────────────────

TEST(TOMLBuilderTest, Set_NewIntKeyAppearsInOutput)
{
    toml::TOMLBuilder builder;
    builder.Set<int>("count", 42);
    EXPECT_NE(builder.ToString().find("count = 42"), std::string::npos);
}

TEST(TOMLBuilderTest, Set_Int64KeySerializesAsPlainInteger)
{
    // Past INT_MAX -- the whole reason std::int64_t exists as a distinct
    // ValueType alternative alongside the 32-bit int.
    toml::TOMLBuilder builder;
    builder.Set<std::int64_t>("big", 4294967296LL);
    EXPECT_NE(builder.ToString().find("big = 4294967296"), std::string::npos);
}

TEST(TOMLBuilderTest, Get_Int64KeyRoundTripsThroughSet)
{
    toml::TOMLBuilder builder;
    builder.Set<std::int64_t>("big", 4294967296LL);
    EXPECT_EQ(builder.Get<std::int64_t>("big", 0), 4294967296LL);
}

TEST(TOMLBuilderTest, Get_Int64MissingKeyReturnsDefault)
{
    toml::TOMLBuilder builder;
    EXPECT_EQ(builder.Get<std::int64_t>("missing", 4294967296LL), 4294967296LL);
}

TEST(TOMLBuilderTest, Set_NewStringKeySerializesAsBasicString)
{
    toml::TOMLBuilder builder;
    builder.Set<std::string>("name", "Alice");
    EXPECT_NE(builder.ToString().find(R"(name = "Alice")"), std::string::npos);
}

TEST(TOMLBuilderTest, Set_SameKeyTwiceOverwritesValue)
{
    toml::TOMLBuilder builder;
    builder.Set<int>("count", 1);
    builder.Set<int>("count", 2);
    auto const dump = builder.ToString();
    EXPECT_NE(dump.find("count = 2"), std::string::npos);
    EXPECT_EQ(dump.find("count = 1"), std::string::npos);
}

TEST(TOMLBuilderTest, Set_ChainsAcrossMultipleKeys)
{
    toml::TOMLBuilder builder;
    builder.Set<int>("count", 1).Set<bool>("enabled", true);
    auto const dump = builder.ToString();
    EXPECT_NE(dump.find("count = 1"), std::string::npos);
    EXPECT_NE(dump.find("enabled = true"), std::string::npos);
}

TEST(TOMLBuilderTest, SetArray_NewKeyAppearsInOutput)
{
    toml::TOMLBuilder builder;
    builder.SetArray<int>("nums", {1, 2, 3});
    EXPECT_NE(builder.ToString().find("nums = [1, 2, 3]"), std::string::npos);
}

TEST(TOMLBuilderTest, SetArray_NestedArraySerializesCorrectly)
{
    toml::TOMLBuilder builder;
    std::vector<std::vector<int>> matrix{ {1, 2}, {3, 4} };
    builder.SetArray<std::vector<int>>("matrix", matrix);
    EXPECT_NE(builder.ToString().find("matrix = [[1, 2], [3, 4]]"), std::string::npos);
}

TEST(TOMLBuilderTest, GetArray_ReturnsWhatWasPreviouslySet)
{
    toml::TOMLBuilder builder;
    builder.SetArray<int>("nums", {1, 2, 3});

    EXPECT_EQ(builder.GetArray<int>("nums"), (std::vector<int>{1, 2, 3}));
}

TEST(TOMLBuilderTest, GetArray_MissingKeyReturnsEmptyVectorRatherThanDefault)
{
    toml::TOMLBuilder builder;

    EXPECT_TRUE(builder.GetArray<int>("missing", {9, 9, 9}).empty());
}

TEST(TOMLBuilderTest, GetArray_TypeMismatchReturnsInDefault)
{
    toml::TOMLBuilder builder;
    builder.SetArray<std::string>("tags", {"prod", "eu"});

    std::vector<int> const fallback{-1};
    EXPECT_EQ(builder.GetArray<int>("tags", fallback), fallback);
}

// ─── Set/Get(float) — stored as TOML's double under the hood ──────────────────

TEST(TOMLBuilderTest, Set_FloatKeySerializesAsTomlFloat)
{
    toml::TOMLBuilder builder;
    builder.Set("scale", 1.5f);
    EXPECT_NE(builder.ToString().find("scale = 1.5"), std::string::npos);
}

TEST(TOMLBuilderTest, Get_FloatKeyRoundTripsThroughSet)
{
    toml::TOMLBuilder builder;
    builder.Set("scale", 1.5f);
    EXPECT_FLOAT_EQ(builder.Get("scale", 0.0f), 1.5f);
}

TEST(TOMLBuilderTest, Get_FloatMissingKeyReturnsDefault)
{
    toml::TOMLBuilder builder;
    EXPECT_FLOAT_EQ(builder.Get("missing", 42.0f), 42.0f);
}

TEST(TOMLBuilderTest, Get_FloatKeyInteroperatesWithDoubleGet)
{
    // Set(float) stores the same TOML float a Set<double> would, so either
    // accessor can read a key back regardless of which one wrote it.
    toml::TOMLBuilder builder;
    builder.Set("scale", 1.5f);
    EXPECT_DOUBLE_EQ(builder.Get<double>("scale", 0.0), 1.5);
}

TEST(TOMLBuilderTest, Get_FloatKeyReadsIntTypedValue)
{
    // Regression for #61: a bare integer literal (`y = 528`, no decimal
    // point) parses into the int alternative, not double -- Get(key, float)
    // must still find it instead of silently falling back to inDefault.
    toml::TOMLBuilder builder;
    builder.Set<int>("y", 528);
    EXPECT_FLOAT_EQ(builder.Get("y", 0.0f), 528.0f);
}

TEST(TOMLBuilderTest, Get_FloatKeyBoolTypedValueReturnsDefault)
{
    toml::TOMLBuilder builder;
    builder.Set<bool>("flag", true);
    EXPECT_FLOAT_EQ(builder.Get("flag", 9.0f), 9.0f);
}

TEST(TOMLBuilderTest, Get_FloatKeyStringTypedValueReturnsDefault)
{
    toml::TOMLBuilder builder;
    builder.Set<std::string>("name", "Alice");
    EXPECT_FLOAT_EQ(builder.Get("name", 9.0f), 9.0f);
}

// ─── Table() — subtable scoping ────────────────────────────────────────────────

TEST(TOMLBuilderTest, Table_CreatesHeaderAndScopesKeys)
{
    toml::TOMLBuilder builder;
    builder.Table("server").Set<int>("port", 8080);
    auto const dump = builder.ToString();
    EXPECT_NE(dump.find("[server]"), std::string::npos);
    EXPECT_NE(dump.find("port = 8080"), std::string::npos);
}

TEST(TOMLBuilderTest, Table_DottedPathCreatesNestedTables)
{
    toml::TOMLBuilder builder;
    builder.Table("a.b").Set<int>("value", 1);
    auto const dump = builder.ToString();
    EXPECT_NE(dump.find("[a.b]"), std::string::npos);
    EXPECT_NE(dump.find("value = 1"), std::string::npos);
}

TEST(TOMLBuilderTest, Table_CalledTwiceReturnsSameUnderlyingTable)
{
    toml::TOMLBuilder builder;
    builder.Table("server").Set<int>("port", 8080);
    builder.Table("server").Set<std::string>("host", "localhost");

    auto const dump = builder.ToString();
    EXPECT_EQ(dump.find("[server]"), dump.rfind("[server]")); // header appears once
    EXPECT_NE(dump.find("port = 8080"), std::string::npos);
    EXPECT_NE(dump.find(R"(host = "localhost")"), std::string::npos);
}

// ─── ArrayTable() — array-of-tables scoping ────────────────────────────────────

TEST(TOMLBuilderTest, ArrayTable_CalledTwiceCreatesTwoHeaders)
{
    toml::TOMLBuilder builder;
    builder.ArrayTable("entity").Set<int>("id", 0);
    builder.ArrayTable("entity").Set<int>("id", 1);

    auto const dump = builder.ToString();
    EXPECT_NE(dump.find("[[entity]]"), std::string::npos);
    EXPECT_NE(dump.find("[[entity]]"), dump.rfind("[[entity]]")); // header appears twice
    EXPECT_NE(dump.find("id = 0"), std::string::npos);
    EXPECT_NE(dump.find("id = 1"), std::string::npos);
}

TEST(TOMLBuilderTest, ArrayTable_ElementsCanHaveOwnNestedSubtablesAndReparse)
{
    toml::TOMLBuilder builder;
    for ( int i = 0; i < 3; ++i )
    {
        auto entity = builder.ArrayTable("entity");
        entity.Set<int>("id", i);
        entity.Table("Transform")
            .Set<double>("x", static_cast<double>(i))
            .Set<double>("y", static_cast<double>(i) * 2.0);
    }

    auto parsed = toml::Parse(builder.ToString());
    ASSERT_TRUE(parsed.IsOk());

    auto root = parsed.Value();
    ASSERT_EQ(root->GetSubTables().size(), 3u);

    for ( int i = 0; i < 3; ++i )
    {
        auto entity = root->GetTable("entity[" + std::to_string(i) + "]");
        ASSERT_TRUE(entity.IsOk());
        EXPECT_EQ(*entity.Value()->Get<int>("id").Value(), i);
        EXPECT_EQ(*entity.Value()->Get<double>("Transform.x").Value(), static_cast<double>(i));
        EXPECT_EQ(*entity.Value()->Get<double>("Transform.y").Value(), static_cast<double>(i) * 2.0);
    }
}

TEST(TOMLBuilderTest, ArrayTable_NestedUnderAnElementSubtableReadsBackInMemoryAndReparsed)
{
    toml::TOMLBuilder builder;
    for ( int e = 0; e < 2; ++e )
    {
        auto sprite = builder.ArrayTable("entity").Table("Sprite");
        for ( int f = 0; f < 3; ++f )
            sprite.ArrayTable("Frame").Set<int>("n", e * 10 + f);
    }

    auto check = [&]( toml::TOMLTableView root )
    {
        for ( int e = 0; e < 2; ++e )
        {
            auto sprite = root.GetTable( "entity[" + std::to_string(e) + "]" ).Value().GetTable("Sprite");
            ASSERT_TRUE( sprite.IsOk() );
            for ( int f = 0; f < 3; ++f )
            {
                auto frame = sprite.Value().GetTable( "Frame", f );
                ASSERT_TRUE( frame.IsOk() ) << "entity " << e << " frame " << f;
                EXPECT_EQ( frame.Value().Get<int>("n"), e * 10 + f );
            }
            EXPECT_FALSE( sprite.Value().GetTable( "Frame", 3 ).IsOk() );
        }
    };

    check( builder );

    auto parsed = toml::Parse( builder.ToString() );
    ASSERT_TRUE( parsed.IsOk() );
    check( toml::TOMLTableView( parsed.Value() ) );
}

// ─── GetTable() — read-only indexed descent ────────────────────────────────────

TEST(TOMLBuilderTest, GetTable_ExistingPlainSubtableReturnsAReadableView)
{
    toml::TOMLBuilder builder;
    builder.Table("server").Set<int>("port", 8080);

    auto view = builder.GetTable("server");
    ASSERT_TRUE(view.IsOk());
    EXPECT_EQ(view.Value().Get<int>("port"), 8080);
}

TEST(TOMLBuilderTest, GetTable_MissingSubtableReturnsErrorAndDoesNotCreateOne)
{
    toml::TOMLBuilder builder;

    auto view = builder.GetTable("missing");
    EXPECT_FALSE(view.IsOk());
    EXPECT_FALSE(builder.HasTable("missing")); // confirms GetTable() didn't auto-vivify it
}

TEST(TOMLBuilderTest, GetTable_IndexedSegmentResolvesTheMatchingArrayTableElement)
{
    toml::TOMLBuilder builder;
    for ( int i = 0; i < 3; ++i )
    {
        builder.ArrayTable("entity").Set<int>("id", i);
    }

    auto second = builder.GetTable("entity[1]");
    ASSERT_TRUE(second.IsOk());
    EXPECT_EQ(second.Value().Get<int>("id"), 1);
}

TEST(TOMLBuilderTest, GetTable_IndexOutOfRangeReturnsError)
{
    toml::TOMLBuilder builder;
    builder.ArrayTable("entity").Set<int>("id", 0);

    auto view = builder.GetTable("entity[5]");
    EXPECT_FALSE(view.IsOk());
}

TEST(TOMLBuilderTest, GetTable_ReparsedIndexedArrayTableElementIsReadable)
{
    toml::TOMLBuilder builder;
    for ( int i = 0; i < 3; ++i )
    {
        auto entity = builder.ArrayTable("entity");
        entity.Table("Transform").Set<double>("x", static_cast<double>(i));
    }

    auto parsed = toml::Parse(builder.ToString());
    ASSERT_TRUE(parsed.IsOk());
    toml::TOMLTableView root(parsed.Value());

    auto entity = root.GetTable("entity[2]");
    ASSERT_TRUE(entity.IsOk());
    EXPECT_TRUE(entity.Value().HasTable("Transform"));
    EXPECT_DOUBLE_EQ(entity.Value().GetTable("Transform").Value().Get<double>("x"), 2.0);
}

TEST(TOMLBuilderTest, GetTable_PathIndexOverloadMatchesTheEquivalentBracketPath)
{
    toml::TOMLBuilder builder;
    for ( int i = 0; i < 3; ++i )
    {
        builder.ArrayTable("entity").Set<int>("id", i);
    }

    auto viaIndexArg = builder.GetTable("entity", 1);
    auto viaBracketPath = builder.GetTable("entity[1]");
    ASSERT_TRUE(viaIndexArg.IsOk());
    ASSERT_TRUE(viaBracketPath.IsOk());
    EXPECT_EQ(viaIndexArg.Value().Get<int>("id"), viaBracketPath.Value().Get<int>("id"));
    EXPECT_EQ(viaIndexArg.Value().Get<int>("id"), 1);
}

TEST(TOMLBuilderTest, GetTable_PathIndexOverloadOutOfRangeReturnsError)
{
    toml::TOMLBuilder builder;
    builder.ArrayTable("entity").Set<int>("id", 0);

    EXPECT_FALSE(builder.GetTable("entity", 5).IsOk());
}

// ─── Round-trip through the parser ─────────────────────────────────────────────

TEST(TOMLBuilderTest, ToString_ReparsesToTheSameValues)
{
    toml::TOMLBuilder builder;
    builder.Set<std::string>("title", "My Config").Set<int>("version", 1);
    builder.Table("server").Set<int>("port", 8080).SetArray<std::string>("tags", {"prod", "eu"});

    auto parsed = toml::Parse(builder.ToString());
    ASSERT_TRUE(parsed.IsOk());

    auto root = parsed.Value();
    EXPECT_EQ(*root->Get<std::string>("title").Value(), "My Config");
    EXPECT_EQ(*root->Get<int>("version").Value(), 1);
    EXPECT_EQ(*root->Get<int>("server.port").Value(), 8080);

    auto tags = root->GetTypedArray<std::string>("server.tags");
    ASSERT_TRUE(tags.IsOk());
    ASSERT_EQ(tags.Value().size(), 2u);
    EXPECT_EQ(tags.Value()[0], "prod");
    EXPECT_EQ(tags.Value()[1], "eu");
}

// ─── SaveToFile ─────────────────────────────────────────────────────────────────

class TOMLBuilderSaveTest : public ::testing::Test
{
protected:
    std::filesystem::path m_TomlPath;

    void SetUp() override
    {
        auto const uniqueName = "asge_toml_builder_test_"
            + std::to_string(reinterpret_cast<std::uintptr_t>(this)) + ".toml";
        m_TomlPath = std::filesystem::temp_directory_path() / uniqueName;
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove(m_TomlPath, ec);
    }
};

TEST_F(TOMLBuilderSaveTest, SaveToFile_WritesReadableToml)
{
    toml::TOMLBuilder builder;
    builder.Set<int>("count", 7);
    builder.Table("server").Set<int>("port", 9090);

    ASSERT_TRUE(builder.SaveToFile(m_TomlPath).IsOk());

    std::ifstream file(m_TomlPath);
    std::ostringstream oss;
    oss << file.rdbuf();
    auto const savedText = oss.str();

    EXPECT_NE(savedText.find("count = 7"), std::string::npos);
    EXPECT_NE(savedText.find("[server]"), std::string::npos);
    EXPECT_NE(savedText.find("port = 9090"), std::string::npos);
}

TEST_F(TOMLBuilderSaveTest, SaveToFile_RoundTripsThroughConfigurationManager)
{
    toml::TOMLBuilder builder;
    builder.Set<std::string>("name", "demo").Set<int>("count", 3);
    ASSERT_TRUE(builder.SaveToFile(m_TomlPath).IsOk());

    ConfigurationManager cm;
    ASSERT_TRUE(cm.Load(m_TomlPath).IsOk());

    EXPECT_EQ(cm.Get<std::string>("name").Value(), "demo");
    EXPECT_EQ(cm.Get<int>("count").Value(), 3);
}

}
