#include <ASGE/Game/Design/Quests/QuestEventRegistry.hpp>

#include <ASGE/Core/Formats/XML/XML.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <unordered_map>

namespace
{

using namespace asge::game::quest;
using asge::errors::QuestError;
using asge::reflection::FieldInfo;

// Stand-in for a runtime handle, like an ecs EntityId
struct Handle
{
    int m_Id;
};

struct EnemyKilled
{
    std::string m_Kind;
    int         m_Level{};
    Handle      m_Entity{};
};

struct AreaEntered
{
    std::string m_Area;
};

// Refers to a temporary for the duration of one call
template<typename T>
auto Ref( T const& inEvent ) { return asge::reflection::MakeRef( inEvent ); }

class QuestEventRegistryTest : public ::testing::Test
{
protected:
    asge::events::EventBus m_Bus;
    QuestEventRegistry     m_Registry{ m_Bus };

    void RegisterEnemyKilled()
    {
        ASSERT_TRUE( m_Registry.Register<EnemyKilled>( "EnemyKilled", {
            FieldInfo::Make<&EnemyKilled::m_Kind>( "kind" ),
            FieldInfo::Make<&EnemyKilled::m_Level>( "level" ),
        } ) );
    }

    static ObjectiveDef Objective( std::string const& inType, ObjectiveDef::Filters inFilters = {} )
    {
        ObjectiveDef objective;
        objective.m_Id      = "o";
        objective.m_Type    = inType;
        objective.m_Filters = std::move( inFilters );
        return objective;
    }
};

// ─── Filter types ─────────────────────────────────────────────────────────────

TEST_F(QuestEventRegistryTest, BuiltInFilterTypesExistForStringsNumbersAndBool)
{
    EXPECT_NE(m_Registry.FindFilterType(asge::rtti::TypeIdOf<std::string>()), nullptr);
    EXPECT_NE(m_Registry.FindFilterType(asge::rtti::TypeIdOf<int>()), nullptr);
    EXPECT_NE(m_Registry.FindFilterType(asge::rtti::TypeIdOf<unsigned long long>()), nullptr);
    EXPECT_NE(m_Registry.FindFilterType(asge::rtti::TypeIdOf<double>()), nullptr);
    EXPECT_NE(m_Registry.FindFilterType(asge::rtti::TypeIdOf<bool>()), nullptr);
    EXPECT_EQ(m_Registry.FindFilterType(asge::rtti::TypeIdOf<Handle>()), nullptr);
}

TEST_F(QuestEventRegistryTest, NumberFilterTypeValidatesText)
{
    auto const& validate = m_Registry.FindFilterType(asge::rtti::TypeIdOf<int>())->m_Validate;
    EXPECT_TRUE(validate("42"));
    EXPECT_TRUE(validate("-3"));
    EXPECT_FALSE(validate("abc"));
    EXPECT_FALSE(validate("4x"));
    EXPECT_FALSE(validate(""));
}

TEST_F(QuestEventRegistryTest, StringFilterTypeAcceptsAnyText)
{
    EXPECT_FALSE(m_Registry.FindFilterType(asge::rtti::TypeIdOf<std::string>())->m_Validate);
}

TEST_F(QuestEventRegistryTest, BoolFilterTypeAcceptsOnlyTrueAndFalse)
{
    auto const* type = m_Registry.FindFilterType(asge::rtti::TypeIdOf<bool>());
    EXPECT_TRUE(type->m_Validate("true"));
    EXPECT_TRUE(type->m_Validate("false"));
    EXPECT_FALSE(type->m_Validate("yes"));

    bool const value = true;
    EXPECT_TRUE(type->m_Match(&value, "true"));
    EXPECT_FALSE(type->m_Match(&value, "false"));
}

// ─── Register ─────────────────────────────────────────────────────────────────

TEST_F(QuestEventRegistryTest, Register_FieldWithoutFilterTypeFails)
{
    auto result = m_Registry.Register<EnemyKilled>("EnemyKilled", {
        FieldInfo::Make<&EnemyKilled::m_Entity>("entity"),
    });
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Registry_NoFilterType));
    EXPECT_EQ(result.Error().s_Detail, "EnemyKilled.entity");
    EXPECT_EQ(m_Registry.Fields("EnemyKilled"), nullptr);
}

TEST_F(QuestEventRegistryTest, Register_SucceedsOnceTheFieldTypeHasAFilterType)
{
    m_Registry.RegisterFilterType<Handle>(
        [](Handle const& inValue, asge::str::StringView inFilter) { return std::to_string(inValue.m_Id) == inFilter; });

    EXPECT_TRUE(m_Registry.Register<EnemyKilled>("EnemyKilled", {
        FieldInfo::Make<&EnemyKilled::m_Entity>("entity"),
    }));
}

// ─── Matches ──────────────────────────────────────────────────────────────────

TEST_F(QuestEventRegistryTest, ExportVocabulary_ListsWhatWasRegistered)
{
    RegisterEnemyKilled();
    m_Registry.RegisterAction( "give_reward", []( QuestContext const& ) {} );
    m_Registry.RegisterCondition( "MinLevel", []( QuestContext const&, auto const& ) { return true; } );

    auto const path = std::filesystem::temp_directory_path() / "asge_quest_vocabulary_export.xml";
    ASSERT_TRUE( m_Registry.ExportVocabulary( path ) );

    auto parsed = asge::formats::xml::Parse( path );
    ASSERT_TRUE( parsed );
    std::filesystem::remove( path );

    std::vector<std::string> names;
    for ( auto const& child : parsed.Value() )
        names.push_back( std::string( child.Name() ) + ":" + std::string( child.Find( "name" )->Value() ) );
    EXPECT_EQ( names, ( std::vector<std::string>{ "Event:EnemyKilled", "Action:give_reward", "Condition:MinLevel" } ) );

    auto const& event = *parsed.Value().begin();
    std::vector<std::string> fields;
    for ( auto const& field : event ) fields.push_back( std::string( field.Find( "name" )->Value() ) );
    EXPECT_EQ( fields, ( std::vector<std::string>{ "kind", "level" } ) );
}

TEST_F(QuestEventRegistryTest, Matches_ObjectiveWithoutFiltersMatchesEveryEventOfItsType)
{
    RegisterEnemyKilled();
    EXPECT_TRUE(m_Registry.Matches(Objective("EnemyKilled"), "EnemyKilled", Ref(EnemyKilled{ "wolf", 1 })));
    EXPECT_TRUE(m_Registry.Matches(Objective("EnemyKilled"), "EnemyKilled", Ref(EnemyKilled{ "bear", 9 })));
}

TEST_F(QuestEventRegistryTest, Matches_EqualFilterValueMatches)
{
    RegisterEnemyKilled();
    EXPECT_TRUE(m_Registry.Matches(Objective("EnemyKilled", { { "kind", "wolf" } }),
        "EnemyKilled", Ref(EnemyKilled{ "wolf", 1 })));
}

TEST_F(QuestEventRegistryTest, Matches_DifferentFilterValueFails)
{
    RegisterEnemyKilled();
    EXPECT_FALSE(m_Registry.Matches(Objective("EnemyKilled", { { "kind", "wolf" } }),
        "EnemyKilled", Ref(EnemyKilled{ "bear", 1 })));
}

TEST_F(QuestEventRegistryTest, Matches_NumberFilterIsComparedAsANumber)
{
    RegisterEnemyKilled();
    auto const objective = Objective("EnemyKilled", { { "level", "3" } });
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "wolf", 3 })));
    EXPECT_FALSE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "wolf", 4 })));
}

TEST_F(QuestEventRegistryTest, Matches_EveryFilterMustMatch)
{
    RegisterEnemyKilled();
    auto const objective = Objective("EnemyKilled", { { "kind", "wolf" }, { "level", "3" } });
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "wolf", 3 })));
    EXPECT_FALSE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "wolf", 4 })));
    EXPECT_FALSE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "bear", 3 })));
}

TEST_F(QuestEventRegistryTest, Matches_EventFieldsWithoutAFilterAreIgnored)
{
    RegisterEnemyKilled();
    auto const objective = Objective("EnemyKilled", { { "kind", "wolf" } });
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "wolf", 1 })));
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "wolf", 99 })));
}

TEST_F(QuestEventRegistryTest, Matches_OtherEventNameFails)
{
    RegisterEnemyKilled();
    ASSERT_TRUE(m_Registry.Register<AreaEntered>("AreaEntered", { FieldInfo::Make<&AreaEntered::m_Area>("area") }));
    EXPECT_FALSE(m_Registry.Matches(Objective("EnemyKilled"), "AreaEntered", Ref(AreaEntered{ "den" })));
}

TEST_F(QuestEventRegistryTest, Matches_WrongEventTypeForTheNameFails)
{
    RegisterEnemyKilled();
    EXPECT_FALSE(m_Registry.Matches(Objective("EnemyKilled", { { "kind", "wolf" } }),
        "EnemyKilled", Ref(AreaEntered{ "wolf" })));
}

TEST_F(QuestEventRegistryTest, Matches_CustomFilterTypeUsesCapturedGameState)
{
    // Simulates an ecs::Registry lookup: entity id -> authored name
    std::unordered_map<int, std::string> names{ { 7, "hunter" }, { 8, "wolf" } };

    m_Registry.RegisterFilterType<Handle>(
        [&names](Handle const& inValue, asge::str::StringView inFilter) {
            auto it = names.find(inValue.m_Id);
            return it != names.end() && it->second == inFilter;
        });
    ASSERT_TRUE(m_Registry.Register<EnemyKilled>("EnemyKilled", {
        FieldInfo::Make<&EnemyKilled::m_Entity>("target"),
    }));

    auto const objective = Objective("EnemyKilled", { { "target", "hunter" } });
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "", 0, Handle{ 7 } })));
    EXPECT_FALSE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "", 0, Handle{ 8 } })));

    names[8] = "hunter"; // State read at match time, not at registration
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "", 0, Handle{ 8 } })));
}

}
