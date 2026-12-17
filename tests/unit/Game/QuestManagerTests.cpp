#include <ASGE/Game/Design/Quests/QuestManager.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{

using namespace asge::game::quest;
using asge::errors::QuestError;
using asge::reflection::FieldInfo;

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

        RegisterEvents(m_Manager);
    }

    static void RegisterEvents(QuestManager& ioManager)
    {
        ASSERT_TRUE(ioManager.Registry().Register<EnemyKilled>("EnemyKilled", {
            FieldInfo::Make<&EnemyKilled::m_Kind>("kind"),
            FieldInfo::Make<&EnemyKilled::m_Level>("level"),
        }));
        ASSERT_TRUE(ioManager.Registry().Register<AreaEntered>("AreaEntered", {
            FieldInfo::Make<&AreaEntered::m_Area>("area"),
        }));
    }

    void WriteFile(std::string const& inFile, std::string const& inText) const
    {
        std::ofstream file(m_Dir / inFile, std::ios::trunc);
        file << inText;
    }

    // Parses inXml as a save node
    asge::formats::xml::XMLNode ParseSave(std::string const& inXml) const
    {
        WriteFile("save.xml", inXml);
        auto parsed = asge::formats::xml::Parse(m_Dir / "save.xml");
        EXPECT_TRUE(parsed) << parsed.Error().s_Detail;
        return parsed ? parsed.Value() : asge::formats::xml::XMLNode{};
    }

    // Loads the wolves quest and restores a save holding only inQuestXml
    asge::BoolResult LoadWolvesSave(std::string const& inQuestXml)
    {
        EXPECT_TRUE(Load("wolves.quest", k_WolvesQuest));
        return m_Manager.LoadProgress(ParseSave("<QuestSave>\n" + inQuestXml + "</QuestSave>\n"));
    }

    static void ExpectError(asge::BoolResult const& inResult, QuestError inError)
    {
        ASSERT_FALSE(inResult);
        EXPECT_EQ(inResult.Error().s_Code, make_error_code(inError)) << inResult.Error().s_Detail;
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(m_Dir, ec);
    }

    // The id of the <Quest> root, i.e. the first id attribute
    static std::string QuestIdOf(std::string const& inXml)
    {
        auto const begin = inXml.find("id=\"") + 4;
        return inXml.substr(begin, inXml.find('"', begin) - begin);
    }

    // Writes each (file, xml) as quests/<file> plus quests/set.xml listing them all, then loads the set
    asge::BoolResult LoadAll(std::vector<std::pair<std::string, std::string>> const& inQuests)
    {
        std::string set = "<QuestSet>\n";
        for (auto const& [file, xml] : inQuests)
        {
            WriteFile(file, xml);
            set += "  <Quest name=\"" + QuestIdOf(xml) + "\" path=\"quests/" + file + "\"/>\n";
        }
        WriteFile("set.xml", set + "</QuestSet>\n");
        return m_Manager.LoadQuestSet("quests/set.xml");
    }

    // Loads a set holding only the quest inXml, written as quests/<inFile>
    asge::BoolResult Load(std::string const& inFile, std::string const& inXml)
    {
        return LoadAll({ { inFile, inXml } });
    }

    // Loads and starts the wolves quest
    void StartWolves()
    {
        ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));
        ASSERT_TRUE(m_Manager.Start("wolves"));
    }

    QuestInstance const& Wolves() const
    {
        return *m_Manager.Find("wolves");
    }
};

// ─── LoadQuestSet ────────────────────────────────────────────────────────────────

TEST_F(QuestManagerTest, LoadQuestSet_AddsAnAvailableQuest)
{
    ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));

    auto const* instance = m_Manager.Find("wolves");
    ASSERT_NE(instance, nullptr);
    EXPECT_EQ(instance->m_State, QuestState::Available);
    EXPECT_EQ(instance->m_Quest->m_Id, "wolves");
}

TEST_F(QuestManagerTest, LoadQuestSet_MissingFileFails)
{
    EXPECT_FALSE(m_Manager.LoadQuestSet("quests/missing.xml"));
}

TEST_F(QuestManagerTest, LoadQuestSet_InvalidQuestReturnsLoaderError)
{
    auto result = Load("broken.quest", "<Quest id=\"broken\" title=\"Broken\"/>\n");
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Loader_NoFinalStage));
    EXPECT_EQ(m_Manager.Find("broken"), nullptr);
}

TEST_F(QuestManagerTest, LoadQuestSet_SameQuestTwiceReturnsDuplicateId)
{
    auto result = LoadAll({ { "wolves.quest", k_WolvesQuest }, { "wolves_copy.quest", k_WolvesQuest } });
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Loader_DuplicateId));
}

TEST_F(QuestManagerTest, LoadQuestSet_ReplacesThePreviousSet)
{
    StartWolves();

    ASSERT_TRUE(Load("village.quest",
        "<Quest id=\"village\" title=\"Village\">\n"
        "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
        "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n"));

    EXPECT_EQ(m_Manager.Find("wolves"), nullptr);
    ASSERT_NE(m_Manager.Find("village"), nullptr);
    EXPECT_EQ(m_Manager.Find("village")->m_State, QuestState::Available);
}

TEST_F(QuestManagerTest, LoadQuestSet_FailureKeepsTheCurrentSet)
{
    StartWolves();

    EXPECT_FALSE(m_Manager.LoadQuestSet("quests/missing.xml"));

    ASSERT_NE(m_Manager.Find("wolves"), nullptr);
    EXPECT_EQ(Wolves().m_State, QuestState::Active);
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
    ASSERT_TRUE(LoadAll({
        { "wolves.quest", k_WolvesQuest },
        { "village.quest",
            "<Quest id=\"village\" title=\"Village\">\n"
            "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
            "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
            "  </Stage>\n"
            "  <Stage id=\"end\" final=\"true\"/>\n"
            "</Quest>\n" } }));
    ASSERT_TRUE(m_Manager.Start("wolves"));
    ASSERT_TRUE(m_Manager.Start("village"));

    m_Bus.Emit(AreaEntered{ "village" });

    EXPECT_EQ(m_Manager.Find("village")->m_State, QuestState::Completed);
    EXPECT_EQ(Wolves().m_Stage, k_Hunt); // Not its current stage's objective
}

// ─── Custom filter types ──────────────────────────────────────────────────────

TEST_F(QuestManagerTest, Registry_RegisterFilterType_CustomTypeMatchesThroughCapturedState)
{
    // Simulates an ecs::Registry lookup: entity id -> authored name
    std::unordered_map<int, std::string> names{ { 7, "hunter" }, { 8, "farmer" } };

    m_Manager.Registry().RegisterFilterType<Handle>(
        [&names](Handle const& inValue, asge::str::StringView inFilter) {
            auto it = names.find(inValue.m_Id);
            return it != names.end() && it->second == inFilter;
        });
    ASSERT_TRUE(m_Manager.Registry().Register<NpcTalkedTo>("NpcTalkedTo", {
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

TEST_F(QuestManagerTest, Registry_Register_FieldWithoutFilterTypeFails)
{
    auto result = m_Manager.Registry().Register<NpcTalkedTo>("NpcTalkedTo", {
        FieldInfo::Make<&NpcTalkedTo::m_Npc>("npc"),
    });
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, make_error_code(QuestError::Registry_NoFilterType));
}

// ─── OnEnter ──────────────────────────────────────────────────────────────────

// Sets one flag per stage and calls "note" on each
constexpr char const* k_HookSet =
    "<QuestSet>\n"
    "  <Flags>\n<Flag name=\"started\"/>\n<Flag name=\"finished\"/>\n</Flags>\n"
    "  <Quest name=\"hooks\" path=\"quests/hooks.quest\"/>\n"
    "</QuestSet>\n";

constexpr char const* k_HookQuest =
    "<Quest id=\"hooks\" title=\"Hooks\">\n"
    "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
    "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
    "    <OnEnter>\n<SetFlag name=\"started\" value=\"true\"/>\n<Action name=\"note\"/>\n</OnEnter>\n"
    "  </Stage>\n"
    "  <Stage id=\"end\" final=\"true\">\n"
    "    <OnEnter>\n<SetFlag name=\"finished\" value=\"true\"/>\n<Action name=\"note\"/>\n</OnEnter>\n"
    "  </Stage>\n"
    "</Quest>\n";

TEST_F(QuestManagerTest, OnEnter_RunsOnStartAndOnEveryStageEntered)
{
    std::vector<std::string> entered;
    m_Manager.Registry().RegisterAction("note", [&entered](QuestContext const& inCtx) {
        entered.emplace_back(inCtx.StageName());
    });
    WriteFile("hooks.quest", k_HookQuest);
    WriteFile("set.xml", k_HookSet);
    ASSERT_TRUE(m_Manager.LoadQuestSet("quests/set.xml"));

    ASSERT_TRUE(m_Manager.Start("hooks"));
    EXPECT_TRUE(m_Manager.Flags().GetByName("started"));
    EXPECT_FALSE(m_Manager.Flags().GetByName("finished"));

    m_Bus.Emit(AreaEntered{ "village" });
    EXPECT_TRUE(m_Manager.Flags().GetByName("finished"));
    EXPECT_EQ(entered, (std::vector<std::string>{ "go", "end" }));
}

TEST_F(QuestManagerTest, Hooks_ReportEveryLifecycleStepInOrder)
{
    std::vector<std::string> steps;
    auto record = [&steps](std::string inStep) {
        return [&steps, inStep](QuestContext const& inCtx) {
            steps.push_back(inStep + " " + std::string(inCtx.StageName()));
        };
    };
    auto& registry = m_Manager.Registry();
    registry.ConnectOnQuestEntered(record("quest"));
    registry.ConnectOnQuestStageEntered(record("enter"));
    registry.ConnectOnQuestStageCompleted(record("done"));
    registry.ConnectOnQuestCompleted(record("completed"));
    registry.RegisterAction("note", [](QuestContext const&) {});

    WriteFile("hooks.quest", k_HookQuest);
    WriteFile("set.xml", k_HookSet);
    ASSERT_TRUE(m_Manager.LoadQuestSet("quests/set.xml"));
    ASSERT_TRUE(m_Manager.Start("hooks"));
    m_Bus.Emit(AreaEntered{ "village" });

    EXPECT_EQ(steps, (std::vector<std::string>{
        "quest go", "enter go", "done go", "enter end", "completed end" }));
}

TEST_F(QuestManagerTest, SaveLoad_RestoresFlagsWithoutRunningOnEnter)
{
    int calls = 0;
    m_Manager.Registry().RegisterAction("note", [&calls](QuestContext const&) { ++calls; });
    WriteFile("hooks.quest", k_HookQuest);
    WriteFile("set.xml", k_HookSet);
    ASSERT_TRUE(m_Manager.LoadQuestSet("quests/set.xml"));
    ASSERT_TRUE(m_Manager.Start("hooks"));
    auto const save = m_Manager.SaveProgress();

    m_Bus.Emit(AreaEntered{ "village" });
    ASSERT_TRUE(m_Manager.LoadProgress(save));

    EXPECT_TRUE(m_Manager.Flags().GetByName("started"));
    EXPECT_FALSE(m_Manager.Flags().GetByName("finished"));
    EXPECT_EQ(calls, 2);
}

TEST_F(QuestManagerTest, LoadProgress_UnknownFlagReturnsInvalidSave)
{
    ExpectError(LoadWolvesSave("<Flag name=\"nope\" value=\"true\"/>\n"), QuestError::Manager_InvalidSave);
}

// ─── Transitions ──────────────────────────────────────────────────────────────

constexpr char const* k_BranchSet =
    "<QuestSet>\n"
    "  <Flags>\n<Flag name=\"spared\"/>\n<Flag name=\"poached\"/>\n</Flags>\n"
    "  <Quest name=\"branch\" path=\"quests/branch.quest\"/>\n"
    "</QuestSet>\n";

constexpr char const* k_BranchQuest =
    "<Quest id=\"branch\" title=\"Branch\">\n"
    "  <Stage id=\"decide\" initial=\"true\" next=\"plain\">\n"
    "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
    "    <Transition goto=\"mercy\">\n"
    "      <Flag name=\"spared\"/>\n"
    "      <Not>\n<Flag name=\"poached\"/>\n</Not>\n"
    "    </Transition>\n"
    "    <Transition goto=\"angry\">\n"
    "      <AnyOf>\n"
    "        <Flag name=\"poached\"/>\n"
    "        <AllOf>\n"
    "          <QuestStatus quest=\"branch\" is=\"Active\"/>\n"
    "          <Condition name=\"MinLevel\" value=\"5\"/>\n"
    "        </AllOf>\n"
    "      </AnyOf>\n"
    "    </Transition>\n"
    "  </Stage>\n"
    "  <Stage id=\"plain\" final=\"true\"/>\n"
    "  <Stage id=\"mercy\" final=\"true\"/>\n"
    "  <Stage id=\"angry\" final=\"true\"/>\n"
    "</Quest>\n";

TEST_F(QuestManagerTest, Transitions_FirstThatHoldsWinsElseNext)
{
    int level = 1;
    m_Manager.Registry().RegisterCondition("MinLevel",
        [&level](QuestContext const&, GameConditionDef::ConditionArgs const& inArgs) {
            return level >= std::stoi(inArgs.at(0).second);
        });
    WriteFile("branch.quest", k_BranchQuest);
    WriteFile("set.xml", k_BranchSet);

    auto const run = [&](bool inSpared, bool inPoached, int inLevel) {
        EXPECT_TRUE(m_Manager.LoadQuestSet("quests/set.xml"));
        level = inLevel;
        auto& flags = m_Manager.Flags();
        flags.Set(flags.Find("spared"), inSpared);
        flags.Set(flags.Find("poached"), inPoached);
        EXPECT_TRUE(m_Manager.Start("branch"));
        m_Bus.Emit(AreaEntered{ "village" });
        auto const* instance = m_Manager.Find("branch");
        if (instance->m_Stage == k_NullStageNext) return asge::str::String{}; // Start failed
        return instance->m_Quest->m_Stages[instance->m_Stage].m_Name;
    };

    EXPECT_EQ(run(false, false, 1), "plain");
    EXPECT_EQ(run(true,  false, 9), "mercy"); // Both transitions hold: the first wins
    EXPECT_EQ(run(true,  true,  1), "angry");
    EXPECT_EQ(run(false, false, 5), "angry");
}

TEST_F(QuestManagerTest, LoadQuestSet_UnknownConditionFails)
{
    WriteFile("branch.quest", k_BranchQuest);
    WriteFile("set.xml", k_BranchSet);
    ExpectError(m_Manager.LoadQuestSet("quests/set.xml"), QuestError::Loader_UnknownCondition);
}

TEST_F(QuestManagerTest, Transitions_CanDependOnAnotherQuestAndSurviveSave)
{
    ASSERT_TRUE(LoadAll({
        { "first.quest",
            "<Quest id=\"first\" title=\"First\">\n"
            "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
            "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
            "  </Stage>\n"
            "  <Stage id=\"end\" final=\"true\"/>\n"
            "</Quest>\n" },
        { "second.quest",
            "<Quest id=\"second\" title=\"Second\">\n"
            "  <Stage id=\"hunt\" initial=\"true\" next=\"plain\">\n"
            "    <Objective id=\"kill\" type=\"EnemyKilled\" kind=\"wolf\"/>\n"
            "    <Transition goto=\"friend\">\n"
            "      <QuestCompleted quest=\"first\"/>\n"
            "      <QuestStatus quest=\"first\" is=\"Completed\"/>\n"
            "    </Transition>\n"
            "  </Stage>\n"
            "  <Stage id=\"plain\" final=\"true\"/>\n"
            "  <Stage id=\"friend\" final=\"true\"/>\n"
            "</Quest>\n" } }));
    ASSERT_TRUE(m_Manager.Start("first"));
    ASSERT_TRUE(m_Manager.Start("second"));

    m_Bus.Emit(AreaEntered{ "village" });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    EXPECT_EQ(m_Manager.Find("second")->m_Stage, 2u); // friend

    auto const save = m_Manager.SaveProgress();
    ASSERT_TRUE(m_Manager.LoadQuestSet("quests/set.xml"));
    ASSERT_TRUE(m_Manager.LoadProgress(save));
    EXPECT_EQ(m_Manager.Find("second")->m_Stage, 2u);
    EXPECT_EQ(m_Manager.Find("second")->m_State, QuestState::Completed);
}

TEST_F(QuestManagerTest, Prerequisites_BlockStartUntilTheyHold)
{
    WriteFile("gated.quest",
        "<Quest id=\"gated\" title=\"Gated\">\n"
        "  <Prerequisites>\n"
        "    <Flag name=\"met\"/>\n"
        "  </Prerequisites>\n"
        "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
        "    <Objective id=\"arrive\" type=\"AreaEntered\" area=\"village\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n");
    WriteFile("set.xml",
        "<QuestSet>\n"
        "  <Flags>\n"
        "    <Flag name=\"met\"/>\n"
        "  </Flags>\n"
        "  <Quest name=\"gated\" path=\"quests/gated.quest\"/>\n"
        "</QuestSet>\n");
    ASSERT_TRUE(m_Manager.LoadQuestSet("quests/set.xml"));

    EXPECT_FALSE(m_Manager.CanStart("gated"));
    EXPECT_FALSE(m_Manager.CanStart("nope"));
    ExpectError(m_Manager.Start("gated"), QuestError::Manager_LockedQuest);
    EXPECT_EQ(m_Manager.Find("gated")->m_State, QuestState::Available);

    m_Manager.Flags().Set(m_Manager.Flags().Find("met"), true);
    EXPECT_TRUE(m_Manager.CanStart("gated"));
    ASSERT_TRUE(m_Manager.Start("gated"));
    EXPECT_FALSE(m_Manager.CanStart("gated")); // Already started
    EXPECT_EQ(m_Manager.Find("gated")->m_State, QuestState::Active);
}


TEST_F(QuestManagerTest, FailIf_FailsTheActiveQuestWithoutProgressingIt)
{
    int failures = 0;
    m_Manager.Registry().ConnectOnQuestFailed([&failures](QuestContext const&) { ++failures; });
    ASSERT_TRUE(Load("doomed.quest",
        "<Quest id=\"doomed\" title=\"Doomed\">\n"
        "  <FailIf>\n"
        "    <Event type=\"EnemyKilled\" kind=\"hunter\"/>\n"
        "  </FailIf>\n"
        "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
        "    <Objective id=\"kill\" type=\"EnemyKilled\" count=\"2\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"end\" final=\"true\"/>\n"
        "</Quest>\n"));
    ASSERT_TRUE(m_Manager.Start("doomed"));

    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(EnemyKilled{ "hunter", 1 });
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    auto const* instance = m_Manager.Find("doomed");
    EXPECT_EQ(instance->m_State, QuestState::Failed);
    EXPECT_EQ(instance->m_Progress, (std::vector<std::uint32_t>{ 1 }));
    EXPECT_EQ(failures, 1);

    ASSERT_TRUE(m_Manager.LoadProgress(m_Manager.SaveProgress()));
    EXPECT_EQ(instance->m_State, QuestState::Failed);
}

TEST_F(QuestManagerTest, Excludes_StartingAQuestLocksTheRival)
{
    auto const quest = [](std::string const& inId, std::string const& inExtra) {
        return "<Quest id=\"" + inId + "\" title=\"Q\">\n" + inExtra +
            "  <Stage id=\"go\" initial=\"true\" next=\"end\">\n"
            "    <Objective id=\"arrive\" type=\"AreaEntered\"/>\n"
            "  </Stage>\n"
            "  <Stage id=\"end\" final=\"true\"/>\n"
            "</Quest>\n";
    };
    ASSERT_TRUE(LoadAll({
        { "hunter.quest", quest("hunter", "  <Excludes quest=\"poacher\"/>\n") },
        { "poacher.quest", quest("poacher", "") } }));

    ASSERT_TRUE(m_Manager.Start("hunter"));

    EXPECT_EQ(m_Manager.Find("poacher")->m_State, QuestState::Locked);
    EXPECT_FALSE(m_Manager.CanStart("poacher"));
    ExpectError(m_Manager.Start("poacher"), QuestError::Manager_LockedQuest);
}

TEST_F(QuestManagerTest, LoadQuestSet_TwoFlagBlocksFails)
{
    WriteFile("set.xml", "<QuestSet>\n  <Flags/>\n  <Flags/>\n</QuestSet>\n");
    ExpectError(m_Manager.LoadQuestSet("quests/set.xml"), QuestError::Loader_MultipleFlagsetDefined);
}

// ─── Save / load progress ─────────────────────────────────────────────────────

TEST_F(QuestManagerTest, SaveLoad_RoundTripMidQuestRestoresStateAndContinues)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    m_Bus.Emit(EnemyKilled{ "alpha", 1 });

    // Through text and a file, as a game save would go
    auto text = m_Manager.SaveProgress().ToString();
    ASSERT_TRUE(text) << text.Error().s_Detail;

    QuestManager restored{ m_Vfs, m_Bus };
    RegisterEvents(restored);
    ASSERT_TRUE(restored.LoadQuestSet("quests/set.xml"));
    ASSERT_TRUE(restored.LoadProgress(ParseSave(text.Value())));

    auto const* instance = restored.Find("wolves");
    EXPECT_EQ(instance->m_State, QuestState::Active);
    EXPECT_EQ(instance->m_Stage, k_Hunt);
    EXPECT_EQ(instance->m_Progress, (std::vector<std::uint32_t>{ 1, 1 }));

    m_Bus.Emit(EnemyKilled{ "wolf", 1 });
    EXPECT_EQ(restored.Find("wolves")->m_Stage, k_Report);
}

TEST_F(QuestManagerTest, SaveProgress_WritesStageAndObjectivesById)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    auto const save = m_Manager.SaveProgress();
    ASSERT_EQ(save.Name(), "QuestSave");

    auto const& quest = save.Child(0).Value().get();
    EXPECT_EQ(quest.Find("id")->Value(), "wolves");
    EXPECT_EQ(quest.Find("state")->Value(), "Active");
    EXPECT_EQ(quest.Find("stage")->Value(), "hunt");

    auto const& objective = quest.Child(0).Value().get();
    EXPECT_EQ(objective.Find("id")->Value(), "kill_wolves");
    EXPECT_EQ(objective.Find("progress")->Value(), "1");
}

TEST_F(QuestManagerTest, SaveProgress_UnstartedQuestHasNoStage)
{
    ASSERT_TRUE(Load("wolves.quest", k_WolvesQuest));

    auto const  save  = m_Manager.SaveProgress();
    auto const& quest = save.Child(0).Value().get();
    EXPECT_EQ(quest.Find("state")->Value(), "Available");
    EXPECT_EQ(quest.Find("stage"), nullptr);
}

TEST_F(QuestManagerTest, LoadProgress_RestoresACompletedQuest)
{
    ASSERT_TRUE(LoadWolvesSave("<Quest id=\"wolves\" state=\"Completed\" stage=\"done\"/>\n"));

    EXPECT_EQ(Wolves().m_State, QuestState::Completed);
    EXPECT_EQ(Wolves().m_Stage, k_Done);
    EXPECT_TRUE(Wolves().m_Progress.empty());
}

TEST_F(QuestManagerTest, LoadProgress_MissingObjectivesStartAtZero)
{
    ASSERT_TRUE(LoadWolvesSave("<Quest id=\"wolves\" state=\"Active\" stage=\"hunt\"/>\n"));
    EXPECT_EQ(Wolves().m_Progress, (std::vector<std::uint32_t>{ 0, 0 }));
}

TEST_F(QuestManagerTest, LoadProgress_ProgressAboveTheCountIsClamped)
{
    ASSERT_TRUE(LoadWolvesSave(
        "<Quest id=\"wolves\" state=\"Active\" stage=\"hunt\">\n"
        "  <Objective id=\"kill_wolves\" progress=\"99\"/>\n"
        "</Quest>\n"));
    EXPECT_EQ(Wolves().m_Progress[0], 2u);
}

TEST_F(QuestManagerTest, LoadProgress_QuestMissingFromTheSaveBecomesAvailable)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    ASSERT_TRUE(m_Manager.LoadProgress(ParseSave("<QuestSave/>\n")));
    EXPECT_EQ(Wolves().m_State, QuestState::Available);
    EXPECT_EQ(Wolves().m_Stage, k_NullStageNext);
    EXPECT_TRUE(Wolves().m_Progress.empty());
}

TEST_F(QuestManagerTest, LoadProgress_WrongRootReturnsInvalidSave)
{
    ExpectError(m_Manager.LoadProgress(ParseSave("<Save/>\n")), QuestError::Manager_InvalidSave);
}

TEST_F(QuestManagerTest, LoadProgress_UnknownQuestReturnsNoSuchQuest)
{
    ExpectError(LoadWolvesSave("<Quest id=\"bears\" state=\"Active\" stage=\"hunt\"/>\n"),
        QuestError::Manager_NoSuchQuest);
}

TEST_F(QuestManagerTest, LoadProgress_UnknownStateReturnsInvalidSave)
{
    ExpectError(LoadWolvesSave("<Quest id=\"wolves\" state=\"Sleeping\"/>\n"), QuestError::Manager_InvalidSave);
}

TEST_F(QuestManagerTest, LoadProgress_UnknownStageReturnsInvalidSave)
{
    ExpectError(LoadWolvesSave("<Quest id=\"wolves\" state=\"Active\" stage=\"swim\"/>\n"),
        QuestError::Manager_InvalidSave);
}

TEST_F(QuestManagerTest, LoadProgress_ObjectiveOfAnotherStageReturnsInvalidSave)
{
    ExpectError(LoadWolvesSave(
        "<Quest id=\"wolves\" state=\"Active\" stage=\"hunt\">\n"
        "  <Objective id=\"enter_village\" progress=\"1\"/>\n"
        "</Quest>\n"), QuestError::Manager_InvalidSave);
}

TEST_F(QuestManagerTest, LoadProgress_NonNumericProgressReturnsInvalidSave)
{
    ExpectError(LoadWolvesSave(
        "<Quest id=\"wolves\" state=\"Active\" stage=\"hunt\">\n"
        "  <Objective id=\"kill_wolves\" progress=\"lots\"/>\n"
        "</Quest>\n"), QuestError::Manager_InvalidSave);
}

TEST_F(QuestManagerTest, LoadProgress_SameQuestTwiceReturnsInvalidSave)
{
    ExpectError(LoadWolvesSave(
        "<Quest id=\"wolves\" state=\"Available\"/>\n"
        "<Quest id=\"wolves\" state=\"Available\"/>\n"), QuestError::Manager_InvalidSave);
}

TEST_F(QuestManagerTest, LoadProgress_InvalidSaveChangesNothing)
{
    StartWolves();
    m_Bus.Emit(EnemyKilled{ "wolf", 1 });

    ExpectError(m_Manager.LoadProgress(ParseSave(
        "<QuestSave>\n"
        "  <Quest id=\"wolves\" state=\"Sleeping\"/>\n"
        "</QuestSave>\n")), QuestError::Manager_InvalidSave);

    EXPECT_EQ(Wolves().m_State, QuestState::Active);
    EXPECT_EQ(Wolves().m_Progress[0], 1u);
}

}
