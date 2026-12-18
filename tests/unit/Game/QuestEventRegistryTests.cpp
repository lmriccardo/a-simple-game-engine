#include <ASGE/Game/Design/Quests/QuestEventRegistry.hpp>


#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <unordered_map>

namespace
{

using namespace asge::game::quest;
using asge::errors::QuestError;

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

struct BossKilled : EnemyKilled
{
    int m_Phase{};
};

struct SpawnWave : asge::game::quest::Action
{
    int         m_Count{};
    std::string m_Kind;
    bool        m_Boss{};
};

struct Clash
{
    int m_Value{};
    int value{};
};

struct Tracked
{
    std::string m_Id;
    int         m_Secret{};
};

struct Tuned : asge::game::quest::Action
{
    int m_Count{};
    int m_Cache{};
};

}

ASGE_REFLECT( Tracked, &T::m_Id, Field<&T::m_Secret>( Hidden{} ) );
ASGE_REFLECT_DERIVED( Tuned, asge::game::quest::Action, &T::m_Count, Field<&T::m_Cache>( Hidden{} ) );

ASGE_REFLECT_DERIVED(SpawnWave, asge::game::quest::Action, &T::m_Count, &T::m_Kind, &T::m_Boss);
ASGE_REFLECT( EnemyKilled, &T::m_Kind, &T::m_Level, &T::m_Entity );
ASGE_REFLECT( AreaEntered, &T::m_Area );
ASGE_REFLECT_DERIVED( BossKilled, EnemyKilled, &T::m_Phase );
ASGE_REFLECT( Clash, &T::m_Value, &T::value );

namespace
{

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
        ASSERT_TRUE( m_Registry.Register<EnemyKilled>( "EnemyKilled" ) );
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

TEST_F(QuestEventRegistryTest, Register_LeavesOutFieldWithoutFilterType)
{
    RegisterEnemyKilled();
    EXPECT_TRUE(m_Registry.HasEventField("EnemyKilled", "kind"));
    EXPECT_FALSE(m_Registry.HasEventField("EnemyKilled", "entity"));
}

TEST_F(QuestEventRegistryTest, Register_IncludesFieldOnceItsTypeHasAFilterType)
{
    m_Registry.RegisterFilterType<Handle>(
        [](Handle const& inValue, asge::str::StringView inFilter) { return std::to_string(inValue.m_Id) == inFilter; });

    RegisterEnemyKilled();
    EXPECT_TRUE(m_Registry.HasEventField("EnemyKilled", "entity"));
}

TEST_F(QuestEventRegistryTest, Register_LeavesOutHiddenFields)
{
    ASSERT_TRUE(m_Registry.Register<Tracked>("Tracked"));
    EXPECT_TRUE(m_Registry.HasEventField("Tracked", "id"));
    EXPECT_FALSE(m_Registry.HasEventField("Tracked", "secret"));
}

TEST_F(QuestEventRegistryTest, Actions_LeaveOutHiddenArguments)
{
    ASSERT_TRUE(m_Registry.RegisterAction<Tuned>([](Tuned const&, QuestContext const&) {}));

    auto const id = m_Registry.FindActionId("Tuned");
    ASSERT_NE(id, k_InvalidIndex);
    EXPECT_TRUE(m_Registry.IsValidActionArg(id, "count", "3"));
    EXPECT_FALSE(m_Registry.IsValidActionArg(id, "cache", "3"));
}

TEST_F(QuestEventRegistryTest, Register_InheritedFieldIsFilterable)
{
    ASSERT_TRUE(m_Registry.Register<BossKilled>("BossKilled"));

    BossKilled boss;
    boss.m_Kind  = "alpha";
    boss.m_Phase = 2;
    EXPECT_TRUE(m_Registry.Matches(Objective("BossKilled", { { "kind", "alpha" }, { "phase", "2" } }),
        "BossKilled", Ref(boss)));
}

TEST_F(QuestEventRegistryTest, Register_TwoFieldsWithOneQuestNameFails)
{
    auto result = m_Registry.Register<Clash>("Clash");
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Registry_DuplicateFieldName));
    EXPECT_EQ(result.Error().s_Detail, "Clash.value");
    EXPECT_FALSE(m_Registry.HasEvent("Clash"));
}

// ─── Matches ──────────────────────────────────────────────────────────────────

TEST_F(QuestEventRegistryTest, RegisterAll_NamesEventsByTypeAndStopsAtTheFirstFailure)
{
    ASSERT_TRUE( m_Registry.RegisterAll<std::tuple<EnemyKilled>>() );
    EXPECT_TRUE( m_Registry.HasEventField( "EnemyKilled", "kind" ) );

    auto result = m_Registry.RegisterAll<std::tuple<Clash, BossKilled>>();
    ASSERT_FALSE( result );
    EXPECT_EQ( result.Error().s_Code, make_error_code( QuestError::Registry_DuplicateFieldName ) );
    EXPECT_FALSE( m_Registry.HasEvent( "BossKilled" ) );
}

TEST_F(QuestEventRegistryTest, Actions_AreNamedByTypeAndCheckTheirArguments)
{
    SpawnWave seen;
    ASSERT_TRUE( m_Registry.RegisterAction<SpawnWave>(
        [&seen]( SpawnWave const& inArgs, QuestContext const& ) { seen = inArgs; } ) );

    auto const id = m_Registry.FindActionId( "SpawnWave" );
    ASSERT_NE( id, k_InvalidIndex );
    EXPECT_TRUE( m_Registry.IsValidActionArg( id, "count", "3" ) );
    EXPECT_FALSE( m_Registry.IsValidActionArg( id, "count", "many" ) );
    EXPECT_FALSE( m_Registry.IsValidActionArg( id, "size", "3" ) );

    QuestInstance const instance;
    StageDef const stage;
    FlagStore flags;
    ( *m_Registry.FindAction( id ) )( { instance, stage, flags },
        { { "count", "3" }, { "kind", "wolf" }, { "boss", "true" } } );
    EXPECT_EQ( seen.m_Count, 3 );
    EXPECT_EQ( seen.m_Kind, "wolf" );
    EXPECT_TRUE( seen.m_Boss );
}

TEST_F(QuestEventRegistryTest, Actions_RegisteringANameTwiceFails)
{
    auto const noop = []( SpawnWave const&, QuestContext const& ) {};
    ASSERT_TRUE( m_Registry.RegisterAction<SpawnWave>( noop ) );

    auto result = m_Registry.RegisterAction<SpawnWave>( noop );
    ASSERT_FALSE( result );
    EXPECT_EQ( result.Error().s_Code, make_error_code( QuestError::Registry_CommandAlreadyExists ) );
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
    ASSERT_TRUE(m_Registry.Register<AreaEntered>("AreaEntered"));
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
    ASSERT_TRUE(m_Registry.Register<EnemyKilled>("EnemyKilled"));

    auto const objective = Objective("EnemyKilled", { { "entity", "hunter" } });
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "", 0, Handle{ 7 } })));
    EXPECT_FALSE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "", 0, Handle{ 8 } })));

    names[8] = "hunter"; // State read at match time, not at registration
    EXPECT_TRUE(m_Registry.Matches(objective, "EnemyKilled", Ref(EnemyKilled{ "", 0, Handle{ 8 } })));
}

}
