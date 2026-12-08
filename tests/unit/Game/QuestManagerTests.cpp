#include <ASGE/Game/Design/Quests/QuestManager.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

namespace
{

using namespace asge::game::quest;
using asge::errors::QuestError;
using asge::reflect::FieldInfo;

struct EnemyKilled
{
    std::string m_Kind;
    int         m_Level{};
};

struct AreaEntered
{
    std::string m_Area;
};

// Stand-in for a runtime handle, like an ecs EntityId
struct Handle
{
    int m_Id;
};

struct NpcTalkedTo
{
    Handle m_Npc;
};

// Initial stage is not the first one: hunt (1) -> report (0) -> done (2)
constexpr char const* k_WolvesQuest =
    "<Quest id=\"wolves\" title=\"Wolves\">\n"
    "  <Stage id=\"report\" next=\"done\">\n"
    "    <Objective id=\"enter_village\" type=\"AreaEntered\" area=\"village\"/>\n"
    "  </Stage>\n"
    "  <Stage id=\"hunt\" initial=\"true\" next=\"report\">\n"
    "    <Objective id=\"kill_wolves\" type=\"EnemyKilled\" kind=\"wolf\" count=\"2\"/>\n"
    "    <Objective id=\"kill_alpha\" type=\"EnemyKilled\" kind=\"alpha\" optional=\"true\"/>\n"
    "  </Stage>\n"
    "  <Stage id=\"done\" final=\"true\"/>\n"
    "</Quest>\n";

constexpr StageId k_Report = 0;
constexpr StageId k_Hunt   = 1;
constexpr StageId k_Done   = 2;

class QuestManagerTest : public ::testing::Test
{
protected:
    std::filesystem::path               m_Dir;
    asge::filesystem::VirtualFileSystem m_Vfs;
    asge::events::EventBus              m_Bus;
    QuestManager                        m_Manager{ m_Vfs, m_Bus };

    void SetUp() override
    {
        m_Dir = std::filesystem::temp_directory_path() / ("asge_questmanager_test_"
            + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        std::filesystem::create_directories(m_Dir);
        ASSERT_TRUE(m_Vfs.Mount("quests", m_Dir.string()));

        ASSERT_TRUE(m_Manager.RegisterEvent<EnemyKilled>("EnemyKilled", {
            FieldInfo::Make<&EnemyKilled::m_Kind>("kind"),
            FieldInfo::Make<&EnemyKilled::m_Level>("level"),
        }));
        ASSERT_TRUE(m_Manager.RegisterEvent<AreaEntered>("AreaEntered", {
            FieldInfo::Make<&AreaEntered::m_Area>("area"),
        }));
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(m_Dir, ec);
    }

    // Writes inXml as quests/<inFile> and loads it
    asge::BoolResult Load(std::string const& inFile, std::string const& inXml)
    {
        {
            std::ofstream file(m_Dir / inFile, std::ios::trunc);
            file << inXml;
        }
        return m_Manager.LoadQuest("quests/" + inFile);
    }

    // Loads and starts the wolves quest
    void StartWolves()
    {
        ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));
        ASSERT_TRUE(m_Manager.Start("wolves"));
    }

    QuestManager::QuestInstance const& Wolves() const
    {
        return *m_Manager.Find("wolves");
    }
};

// ─── LoadQuest ────────────────────────────────────────────────────────────────

TEST_F(QuestManagerTest, LoadQuest_AddsAnAvailableQuest)
{
    ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));

    auto const* instance = m_Manager.Find("wolves");
    ASSERT_NE(instance, nullptr);
    EXPECT_EQ(instance->m_State, QuestState::Available);
    EXPECT_EQ(instance->m_QuestRef.m_Id, "wolves");
}

TEST_F(QuestManagerTest, LoadQuest_MissingFileFails)
{
    EXPECT_FALSE(m_Manager.LoadQuest("quests/missing.quest"));
}

TEST_F(QuestManagerTest, LoadQuest_InvalidQuestReturnsLoaderError)
{
    auto result = Load("broken.quest", "<Quest id=\"broken\" title=\"Broken\"/>\n");
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Loader_NoFinalStage));
    EXPECT_EQ(m_Manager.Find("broken"), nullptr);
}

TEST_F(QuestManagerTest, LoadQuest_SameIdTwiceReturnsDuplicatedQuestId)
{
    ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));

    auto result = Load("wolves_copy.quest", k_WolvesQuest);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Manager_DuplicatedQuestId));
}

TEST_F(QuestManagerTest, Find_UnknownIdReturnsNull)
{
    EXPECT_EQ(m_Manager.Find("nope"), nullptr);
}

// ─── Start ────────────────────────────────────────────────────────────────────

TEST_F(QuestManagerTest, Start_UnknownIdReturnsNoSuchQuest)
{
    auto result = m_Manager.Start("nope");
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Manager_NoSuchQuest));
}

TEST_F(QuestManagerTest, Start_ActivatesAtTheInitialStageWithZeroedProgress)
{
    StartWolves();

    EXPECT_EQ(Wolves().m_State, QuestState::Active);
    EXPECT_EQ(Wolves().m_Stage, k_Hunt);
    EXPECT_EQ(Wolves().m_Progress, (std::vector<std::uint32_t>{ 0, 0 }));
}

TEST_F(QuestManagerTest, Start_OnAnActiveQuestDoesNotResetIt)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    ASSERT_TRUE(m_Manager.Start("wolves"));
    EXPECT_EQ(Wolves().m_Progress[0], 1u);
}

// ─── Events ───────────────────────────────────────────────────────────────────

TEST_F(QuestManagerTest, Events_AreIgnoredBeforeStart)
{
    ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    EXPECT_EQ(Wolves().m_State, QuestState::Available);
    EXPECT_TRUE(Wolves().m_Progress.empty());
}

TEST_F(QuestManagerTest, Events_MatchingEventCountsTowardTheObjective)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    EXPECT_EQ(Wolves().m_Progress, (std::vector<std::uint32_t>{ 1, 0 }));
    EXPECT_EQ(Wolves().m_Stage, k_Hunt);
}

TEST_F(QuestManagerTest, Events_NonMatchingEventsAreIgnored)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "bear", 1 });       // Filter does not match
    m_Bus.Emit(AreaEntered{ "village" });       // Objective of another stage

    EXPECT_EQ(Wolves().m_Progress, (std::vector<std::uint32_t>{ 0, 0 }));
}

TEST_F(QuestManagerTest, Events_StageAdvancesWithoutOptionalObjectives)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    EXPECT_EQ(Wolves().m_Stage, k_Report);
    EXPECT_EQ(Wolves().m_Progress, (std::vector<std::uint32_t>{ 0 }));
    EXPECT_EQ(Wolves().m_State, QuestState::Active);
}

TEST_F(QuestManagerTest, Events_OptionalObjectiveCountsButDoesNotAdvance)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "alpha", 5 });

    EXPECT_EQ(Wolves().m_Progress, (std::vector<std::uint32_t>{ 0, 1 }));
    EXPECT_EQ(Wolves().m_Stage, k_Hunt);
}

TEST_F(QuestManagerTest, Events_ReachingTheFinalStageCompletesTheQuest)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(AreaEntered{ "village" });

    EXPECT_EQ(Wolves().m_Stage, k_Done);
    EXPECT_EQ(Wolves().m_State, QuestState::Completed);
}

TEST_F(QuestManagerTest, Events_AreIgnoredAfterCompletion)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(AreaEntered{ "village" });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    EXPECT_EQ(Wolves().m_State, QuestState::Completed);
    EXPECT_EQ(Wolves().m_Stage, k_Done);
}

TEST_F(QuestManagerTest, Events_OneEventAdvancesAtMostOneStage)
{
    // Both non-final stages are completed by the same event
    ASSERT_TRUE(Load("chain.quest",
        "<Quest id=\"chain\" title=\"Chain\">\n"
        "  <Stage id=\"a\" initial=\"true\" next=\"b\">\n"
        "    <Objective id=\"first\" type=\"EnemyKilled\" kind=\"wolf\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"b\" next=\"end\">\n"
        "    <Objective id=\"second\" type=\"EnemyKilled\" kind=\"wolf\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n"));
    ASSERT_TRUE(m_Manager.Start("chain"));

    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    EXPECT_EQ(m_Manager.Find("chain")->m_Stage, 1u);
    EXPECT_EQ(m_Manager.Find("chain")->m_Progress, (std::vector<std::uint32_t>{ 0 }));

    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    EXPECT_EQ(m_Manager.Find("chain")->m_State, QuestState::Completed);
}

TEST_F(QuestManagerTest, Events_ProgressDoesNotGoPastTheCount)
{
    ASSERT_TRUE(Load("pair.quest",
        "<Quest id=\"pair\" title=\"Pair\">\n"
        "  <Stage id=\"a\" initial=\"true\" next=\"end\">\n"
        "    <Objective id=\"wolves\" type=\"EnemyKilled\" kind=\"wolf\" count=\"1\"/>\n"
        "    <Objective id=\"bears\" type=\"EnemyKilled\" kind=\"bear\" count=\"1\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n"));
    ASSERT_TRUE(m_Manager.Start("pair"));

    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    EXPECT_EQ(m_Manager.Find("pair")->m_Progress, (std::vector<std::uint32_t>{ 1, 0 }));
}

TEST_F(QuestManagerTest, Events_AdvanceEveryActiveQuestIndependently)
{
    StartWolves();
    ASSERT_TRUE(Load("village.quest",
        "<Quest id=\"village\" title=\"Village\">\n"
        "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
        "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n"));
    ASSERT_TRUE(m_Manager.Start("village"));

    m_Bus.Emit(AreaEntered{ "village" });

    EXPECT_EQ(m_Manager.Find("village")->m_State, QuestState::Completed);
    EXPECT_EQ(Wolves().m_Stage, k_Hunt); // Not its current stage's objective
}

// ─── Custom filter types ──────────────────────────────────────────────────────

TEST_F(QuestManagerTest, RegisterFilterType_CustomTypeMatchesThroughCapturedState)
{
    // Simulates an ecs::Registry lookup: entity id -> authored name
    std::unordered_map<int, std::string> names{ { 7, "hunter" }, { 8, "farmer" } };

    m_Manager.RegisterFilterType<Handle>(
        [&names](Handle const& inValue, asge::str::StringView inFilter) {
            auto it = names.find(inValue.m_Id);
            return it != names.end() && it->second == inFilter;
        });
    ASSERT_TRUE(m_Manager.RegisterEvent<NpcTalkedTo>("NpcTalkedTo", {
        FieldInfo::Make<&NpcTalkedTo::m_Npc>("npc"),
    }));

    ASSERT_TRUE(Load("talk.quest",
        "<Quest id=\"talk\" title=\"Talk\">\n"
        "  <Stage id=\"talk\" initial=\"true\" next=\"end\">\n"
        "    <Objective id=\"hunter\" type=\"NpcTalkedTo\" npc=\"hunter\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n"));
    ASSERT_TRUE(m_Manager.Start("talk"));

    m_Bus.Emit(NpcTalkedTo{ Handle{ 8 } });
    EXPECT_EQ(m_Manager.Find("talk")->m_State, QuestState::Active);

    m_Bus.Emit(NpcTalkedTo{ Handle{ 7 } });
    EXPECT_EQ(m_Manager.Find("talk")->m_State, QuestState::Completed);
}

TEST_F(QuestManagerTest, RegisterEvent_FieldWithoutFilterTypeFails)
{
    auto result = m_Manager.RegisterEvent<NpcTalkedTo>("NpcTalkedTo", {
        FieldInfo::Make<&NpcTalkedTo::m_Npc>("npc"),
    });
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Registry_NoFilterType));
}

}
