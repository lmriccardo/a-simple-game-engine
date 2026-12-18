#include <ASGE/Game/Design/Quests/QuestFilterTypes.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

namespace
{

using namespace asge::game::quest;
using asge::rtti::TypeIdOf;

struct Handle { int m_Id; };
struct ItemId { std::uint32_t mValue; };

TEST(QuestFilterTypesTest, BuiltIns_ExistForStringsBoolsAndNumbers)
{
    QuestFilterTypes types;
    EXPECT_NE(types.Find(TypeIdOf<std::string>()), nullptr);
    EXPECT_NE(types.Find(TypeIdOf<bool>()), nullptr);
    EXPECT_NE(types.Find(TypeIdOf<int>()), nullptr);
    EXPECT_NE(types.Find(TypeIdOf<unsigned long long>()), nullptr);
    EXPECT_NE(types.Find(TypeIdOf<double>()), nullptr);
}

TEST(QuestFilterTypesTest, Find_UnknownTypeIsNull)
{
    QuestFilterTypes types;
    EXPECT_EQ(types.Find(TypeIdOf<Handle>()), nullptr);
}

TEST(QuestFilterTypesTest, NumberType_ValidatesAndParsesTheWholeText)
{
    QuestFilterTypes types;
    auto const* type = types.Find(TypeIdOf<int>());
    ASSERT_NE(type, nullptr);

    EXPECT_TRUE(type->m_Validate("12"));
    EXPECT_FALSE(type->m_Validate("1x"));
    EXPECT_FALSE(type->m_Validate("abc"));

    int value = 0;
    EXPECT_TRUE(type->m_Parse(&value, "42"));
    EXPECT_EQ(value, 42);
    EXPECT_FALSE(type->m_Parse(&value, "x"));
    EXPECT_TRUE(type->m_Match(&value, "42"));
}

TEST(QuestFilterTypesTest, Register_AddsACustomTypeMatchedThroughItsLambda)
{
    QuestFilterTypes types;
    types.Register<Handle>(
        [](Handle const& inValue, asge::str::StringView inFilter) { return std::to_string(inValue.m_Id) == inFilter; });

    auto const* type = types.Find(TypeIdOf<Handle>());
    ASSERT_NE(type, nullptr);

    Handle const handle{ 7 };
    EXPECT_TRUE(type->m_Match(&handle, "7"));
    EXPECT_FALSE(type->m_Match(&handle, "8"));
    EXPECT_FALSE(type->m_Validate);
    EXPECT_FALSE(type->m_Parse);
}

TEST(QuestFilterTypesTest, RegisterNames_ValidatesMatchesAndParsesByName)
{
    NameTable<ItemId> items{ { "sword", ItemId{ 1 } }, { "shield", ItemId{ 2 } } };
    QuestFilterTypes types;
    types.RegisterNames(items);

    auto const* type = types.Find(TypeIdOf<ItemId>());
    ASSERT_NE(type, nullptr);
    EXPECT_TRUE(type->m_Validate("sword"));
    EXPECT_FALSE(type->m_Validate("axe"));

    ItemId id{ 0 };
    EXPECT_TRUE(type->m_Parse(&id, "shield"));
    EXPECT_EQ(id.mValue, 2u);
    EXPECT_TRUE(type->m_Match(&id, "shield"));
    EXPECT_FALSE(type->m_Match(&id, "sword"));
    EXPECT_FALSE(type->m_Parse(&id, "axe"));
    EXPECT_EQ(id.mValue, 2u);
}

}
