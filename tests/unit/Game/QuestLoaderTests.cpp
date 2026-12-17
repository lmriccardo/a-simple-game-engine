#include <ASGE/Game/Design/Quests/QuestLoader.hpp>
#include <ASGE/Game/Design/Quests/QuestEventRegistry.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace
{

using namespace asge::game::quest;
using asge::errors::QuestError;

struct EnemyKilled
{
    std::string m_Target;
    int         m_Level{};
};

}

ASGE_REFLECT( EnemyKilled, &T::m_Target, &T::m_Level );

namespace
{

// A final stage every test can end on
constexpr char const* k_EndStage = "<Stage id=\"end\" final=\"true\"/>\n";

class QuestLoaderTest : public ::testing::Test
{
protected:
    asge::events::EventBus m_Bus;
    QuestEventRegistry     m_Registry{ m_Bus };
    asge::filesystem::VirtualFileSystem m_Vfs;
    QuestSet               m_Set; // Stands in for the set that lists the quests being loaded
    std::filesystem::path  m_XmlPath;

    // Lists inId in the quest set, as a <Quest name> entry would
    void AddToSet(std::string const& inId)
    {
        m_Set.m_QuestLookup.emplace(inId, m_Set.m_Quests.size());
        m_Set.m_Quests.emplace_back();
    }

    asge::Result<QuestDef> Run(asge::filesystem::Path const& inPath) const
    {
        QuestDef quest;
        if ( auto r = QuestLoader(inPath, QuestLoaderContext{ m_Registry, m_Vfs }, m_Set, quest); !r )
            return asge::Result<QuestDef>::Err(r.Error());

        return asge::Result<QuestDef>::Ok(std::move(quest));
    }

    void SetUp() override
    {
        auto const uniqueName = "asge_quest_test_"
            + std::to_string(reinterpret_cast<std::uintptr_t>(this)) + ".xml";
        m_XmlPath = std::filesystem::temp_directory_path() / uniqueName;

        AddToSet("q");
        AddToSet("wolves");

        ASSERT_TRUE( m_Registry.Register<EnemyKilled>( "EnemyKilled" ) );
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove(m_XmlPath, ec);
    }

    asge::Result<QuestDef> LoadText(std::string const& inContent) const
    {
        {
            std::ofstream file(m_XmlPath, std::ios::trunc);
            file << inContent;
        }
        return Run(m_XmlPath);
    }

    // Wraps stage XML in a valid <Quest> root
    asge::Result<QuestDef> LoadStages(std::string const& inStages) const
    {
        return LoadText("<Quest id=\"q\" title=\"Q\">\n" + inStages + "</Quest>\n");
    }

    // A valid two-stage quest whose first stage holds only inObjective
    asge::Result<QuestDef> LoadObjective(std::string const& inObjective) const
    {
        return LoadStages(
            "<Stage id=\"s\" initial=\"true\" next=\"end\">\n"
            "  " + inObjective + "\n"
            "</Stage>\n" + k_EndStage);
    }

    static void ExpectError(asge::Result<QuestDef> const& inResult, QuestError inError)
    {
        ASSERT_FALSE(inResult);
        EXPECT_EQ(inResult.Error().s_Code, make_error_code(inError)) << inResult.Error().s_Detail;
    }
};

// ─── Success ──────────────────────────────────────────────────────────────────

TEST_F(QuestLoaderTest, Load_SampleQuestBuildsEveryStageAndObjective)
{
    auto result = LoadText(
        "<Quest id=\"wolves\" title=\"Wolves of the Forest\">\n"
        "  <Stage id=\"hunt\" initial=\"true\" next=\"report\">\n"
        "    <Description>Kill 5 wolves in the forest.</Description>\n"
        "    <Objective id=\"kill_wolves\" type=\"EnemyKilled\" target=\"wolf\" count=\"5\"/>\n"
        "    <Objective id=\"kill_alpha\" type=\"EnemyKilled\" target=\"alpha\" optional=\"true\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"report\" next=\"done\">\n"
        "    <Objective id=\"kill_boss\" type=\"EnemyKilled\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"done\" final=\"true\">\n"
        "    <Description>The hunter thanks you.</Description>\n"
        "  </Stage>\n"
        "</Quest>\n");
    ASSERT_TRUE(result) << result.Error().s_Detail;

    QuestDef const& quest = result.Value();
    EXPECT_EQ(quest.m_Id, "wolves");
    EXPECT_EQ(quest.m_Title, "Wolves of the Forest");
    ASSERT_EQ(quest.m_Stages.size(), 3u);

    StageDef const& hunt = quest.m_Stages[0];
    EXPECT_EQ(hunt.m_Name, "hunt");
    EXPECT_EQ(hunt.m_Description, "Kill 5 wolves in the forest.");
    EXPECT_EQ(hunt.m_Next, 1u);
    EXPECT_TRUE(hunt.m_Initial);
    EXPECT_FALSE(hunt.m_Final);
    ASSERT_EQ(hunt.m_Objectives.size(), 2u);

    ObjectiveDef const& wolves = hunt.m_Objectives[0];
    EXPECT_EQ(wolves.m_Id, "kill_wolves");
    EXPECT_EQ(wolves.m_Type, "EnemyKilled");
    EXPECT_EQ(wolves.m_Count, 5u);
    EXPECT_FALSE(wolves.m_Optional);
    ASSERT_EQ(wolves.m_Filters.size(), 1u);
    EXPECT_EQ(wolves.m_Filters[0].first, "target");
    EXPECT_EQ(wolves.m_Filters[0].second, "wolf");

    EXPECT_TRUE(hunt.m_Objectives[1].m_Optional);
    EXPECT_EQ(hunt.m_Objectives[1].m_Count, 1u);

    EXPECT_EQ(quest.m_Stages[1].m_Next, 2u);
    EXPECT_FALSE(quest.m_Stages[1].m_Initial);

    StageDef const& done = quest.m_Stages[2];
    EXPECT_TRUE(done.m_Final);
    EXPECT_FALSE(done.m_Initial);
    EXPECT_EQ(done.m_Next, k_NullStageNext);
    EXPECT_TRUE(done.m_Objectives.empty());
}

TEST_F(QuestLoaderTest, Load_InitialStageNeedNotBeFirst)
{
    auto result = LoadStages(
        std::string(k_EndStage) +
        "<Stage id=\"s\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n");
    ASSERT_TRUE(result) << result.Error().s_Detail;
    EXPECT_FALSE(result.Value().m_Stages[0].m_Initial);
    EXPECT_TRUE(result.Value().m_Stages[1].m_Initial);
}

TEST_F(QuestLoaderTest, Load_ObjectiveWithoutFiltersHasNone)
{
    auto result = LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\"/>");
    ASSERT_TRUE(result) << result.Error().s_Detail;
    EXPECT_TRUE(result.Value().m_Stages[0].m_Objectives[0].m_Filters.empty());
}

// ─── Document errors ──────────────────────────────────────────────────────────

TEST_F(QuestLoaderTest, Load_MissingFileReturnsParserError)
{
    auto result = Run(m_XmlPath);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.Error().s_Code, std::make_error_code(std::errc::no_such_file_or_directory));
}

TEST_F(QuestLoaderTest, Load_WrongRootReturnsInvalidXmlNodeName)
{
    ExpectError(LoadText("<Dialogue id=\"q\" title=\"Q\"/>\n"), QuestError::Loader_InvalidXmlNodeName);
}

TEST_F(QuestLoaderTest, Load_QuestNotInTheSetReturnsInvalidQuestName)
{
    ExpectError(LoadText("<Quest id=\"unlisted\" title=\"U\"/>\n"), QuestError::Loader_InvalidQuestName);
}

TEST_F(QuestLoaderTest, Load_EmptyTransitionReturnsInvalidConditionGroup)
{
    ExpectError(LoadText(
        "<Quest id=\"q\" title=\"Q\">\n"
        "  <Stage id=\"a\" initial=\"true\" next=\"b\">\n"
        "    <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "    <Transition goto=\"b\"/>\n"
        "  </Stage>\n"
        "  <Stage id=\"b\" final=\"true\"/>\n"
        "</Quest>\n"), QuestError::Loader_InvalidConditionGroup);
}

TEST_F(QuestLoaderTest, Load_TransitionLoopReturnsStageCycle)
{
    ExpectError(LoadText(
        "<Quest id=\"q\" title=\"Q\">\n"
        "  <Stage id=\"a\" initial=\"true\" next=\"b\">\n"
        "    <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "    <Transition goto=\"a\">\n<QuestCompleted quest=\"wolves\"/>\n</Transition>\n"
        "  </Stage>\n"
        "  <Stage id=\"b\" final=\"true\"/>\n"
        "</Quest>\n"), QuestError::Loader_StageCycle);
}

TEST_F(QuestLoaderTest, Load_BadTransitionsAndOnEnterStepsFail)
{
    // (what the first stage holds besides its objective, expected error)
    std::pair<char const*, QuestError> const cases[] = {
        { "<Transition goto=\"x\">\n<QuestCompleted quest=\"wolves\"/>\n</Transition>", QuestError::Loader_UnknownStage },
        { "<Transition goto=\"end\">\n<Not>\n<QuestCompleted quest=\"q\"/>\n<QuestCompleted quest=\"wolves\"/>\n</Not>\n</Transition>",
            QuestError::Loader_InvalidConditionGroup },
        { "<Transition goto=\"end\">\n<QuestCompleted quest=\"nope\"/>\n</Transition>", QuestError::Loader_InvalidQuestName },
        { "<Transition goto=\"end\">\n<QuestStatus quest=\"q\" is=\"Done\"/>\n</Transition>",
            QuestError::Loader_InvalidAttributeValue },
        { "<Transition goto=\"end\">\n<Flag name=\"nope\"/>\n</Transition>", QuestError::Loader_InvalidFlagName },
        { "<OnEnter>\n<SetFlag name=\"nope\" value=\"true\"/>\n</OnEnter>", QuestError::Loader_InvalidFlagName },
        { "<OnEnter>\n<Action name=\"nope\"/>\n</OnEnter>", QuestError::Loader_InvalidActionName },
        { "<OnEnter>\n<Action/>\n</OnEnter>", QuestError::Loader_RequiredAttributeNotFound },
    };

    for (auto const& [body, error] : cases)
    {
        SCOPED_TRACE(body);
        ExpectError(LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\"/>\n" + std::string(body)), error);
    }
}

TEST_F(QuestLoaderTest, Load_EmptyOrRepeatedPrerequisitesFail)
{
    std::string const block = "<Prerequisites>\n<QuestCompleted quest=\"wolves\"/>\n</Prerequisites>\n";

    ExpectError(LoadStages("<Prerequisites/>\n"), QuestError::Loader_InvalidConditionGroup);
    ExpectError(LoadStages(block + block), QuestError::Loader_InvalidChildName);
}


TEST_F(QuestLoaderTest, Load_BadExcludesAndFailIfFail)
{
    ExpectError(LoadStages("<Excludes quest=\"nope\"/>\n"), QuestError::Loader_InvalidQuestName);
    ExpectError(LoadStages("<Excludes quest=\"q\"/>\n"), QuestError::Loader_InvalidQuestName);
    ExpectError(LoadStages("<FailIf/>\n"), QuestError::Loader_InvalidConditionGroup);
    ExpectError(LoadStages("<FailIf>\n<Event type=\"Nope\"/>\n</FailIf>\n"), QuestError::Loader_UnknownEvent);
}

TEST_F(QuestLoaderTest, Load_FinalStageWithTransitionsFails)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"
        "<Stage id=\"end\" final=\"true\">\n"
        "  <Transition goto=\"s\">\n<QuestCompleted quest=\"q\"/>\n</Transition>\n"
        "</Stage>\n"), QuestError::Loader_FinalStageHasTransitions);
}

TEST_F(QuestLoaderTest, Load_MissingTitleReturnsRequiredAttributeNotFound)
{
    ExpectError(LoadText("<Quest id=\"q\"/>\n"), QuestError::Loader_RequiredAttributeNotFound);
}

TEST_F(QuestLoaderTest, Load_UnknownQuestChildReturnsInvalidChildName)
{
    ExpectError(LoadStages("<Reward id=\"gold\"/>\n"), QuestError::Loader_InvalidChildName);
}

TEST_F(QuestLoaderTest, Load_UnknownStageChildReturnsInvalidChildName)
{
    ExpectError(LoadObjective("<Reward id=\"gold\"/>"), QuestError::Loader_InvalidChildName);
}

// ─── Objective errors ─────────────────────────────────────────────────────────

TEST_F(QuestLoaderTest, Load_MissingObjectiveTypeReturnsRequiredAttributeNotFound)
{
    ExpectError(LoadObjective("<Objective id=\"o\"/>"), QuestError::Loader_RequiredAttributeNotFound);
}

TEST_F(QuestLoaderTest, Load_NonNumericCountReturnsInvalidAttributeValue)
{
    ExpectError(LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\" count=\"many\"/>"),
        QuestError::Loader_InvalidAttributeValue);
}

TEST_F(QuestLoaderTest, Load_ZeroCountReturnsInvalidAttributeValue)
{
    ExpectError(LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\" count=\"0\"/>"),
        QuestError::Loader_InvalidAttributeValue);
}

TEST_F(QuestLoaderTest, Load_UnregisteredEventReturnsUnknownEvent)
{
    ExpectError(LoadObjective("<Objective id=\"o\" type=\"ItemPickedUp\"/>"), QuestError::Loader_UnknownEvent);
}

TEST_F(QuestLoaderTest, Load_UnexposedFilterFieldReturnsUnknownEventField)
{
    ExpectError(LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\" weapon=\"sword\"/>"),
        QuestError::Loader_UnknownEventField);
}

TEST_F(QuestLoaderTest, Load_FilterValueRejectedByFieldTypeReturnsInvalidFilterValue)
{
    ExpectError(LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\" level=\"abc\"/>"),
        QuestError::Loader_InvalidFilterValue);
}

TEST_F(QuestLoaderTest, Load_FilterValueAcceptedByFieldTypeIsKept)
{
    auto result = LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\" level=\"3\"/>");
    ASSERT_TRUE(result) << result.Error().s_Detail;
    ASSERT_EQ(result.Value().m_Stages[0].m_Objectives[0].m_Filters.size(), 1u);
    EXPECT_EQ(result.Value().m_Stages[0].m_Objectives[0].m_Filters[0].second, "3");
}

TEST_F(QuestLoaderTest, Load_DuplicateObjectiveIdAcrossStagesReturnsDuplicateId)
{
    ExpectError(LoadStages(
        "<Stage id=\"a\" initial=\"true\" next=\"b\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"
        "<Stage id=\"b\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_DuplicateId);
}

// ─── Stage errors ─────────────────────────────────────────────────────────────

TEST_F(QuestLoaderTest, Load_NonBooleanInitialReturnsInvalidAttributeValue)
{
    ExpectError(LoadStages("<Stage id=\"s\" initial=\"yes\"/>\n"), QuestError::Loader_InvalidAttributeValue);
}

TEST_F(QuestLoaderTest, Load_DuplicateStageIdReturnsDuplicateId)
{
    ExpectError(LoadStages(
        "<Stage id=\"end\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_DuplicateId);
}

TEST_F(QuestLoaderTest, Load_UnknownNextReturnsUnknownStage)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\" next=\"missing\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_UnknownStage);
}

TEST_F(QuestLoaderTest, Load_FinalStageWithNextReturnsFinalStageHasNext)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"
        "<Stage id=\"end\" final=\"true\" next=\"s\"/>\n"), QuestError::Loader_FinalStageHasNext);
}

TEST_F(QuestLoaderTest, Load_FinalStageWithObjectivesReturnsFinalStageHasObjectives)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"
        "<Stage id=\"end\" final=\"true\">\n"
        "  <Objective id=\"p\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"), QuestError::Loader_FinalStageHasObjectives);
}

TEST_F(QuestLoaderTest, Load_InitialFinalStageReturnsInitialStageIsFinal)
{
    ExpectError(LoadStages("<Stage id=\"s\" initial=\"true\" final=\"true\"/>\n"),
        QuestError::Loader_InitialStageIsFinal);
}

TEST_F(QuestLoaderTest, Load_StageWithoutNextReturnsStageHasNoNext)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_StageHasNoNext);
}

TEST_F(QuestLoaderTest, Load_StageWithoutObjectivesReturnsStageHasNoRequiredObjectives)
{
    ExpectError(LoadStages("<Stage id=\"s\" initial=\"true\" next=\"end\"/>\n" + std::string(k_EndStage)),
        QuestError::Loader_StageHasNoRequiredObjectives);
}

TEST_F(QuestLoaderTest, Load_StageWithOnlyOptionalObjectivesReturnsStageHasNoRequiredObjectives)
{
    ExpectError(LoadObjective("<Objective id=\"o\" type=\"EnemyKilled\" optional=\"true\"/>"),
        QuestError::Loader_StageHasNoRequiredObjectives);
}

// ─── Quest flow errors ────────────────────────────────────────────────────────

TEST_F(QuestLoaderTest, Load_NoFinalStageReturnsNoFinalStage)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\" next=\"s\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"), QuestError::Loader_NoFinalStage);
}

TEST_F(QuestLoaderTest, Load_NoStagesReturnsNoFinalStage)
{
    ExpectError(LoadText("<Quest id=\"q\" title=\"Q\"/>\n"), QuestError::Loader_NoFinalStage);
}

TEST_F(QuestLoaderTest, Load_NoInitialStageReturnsNoInitialStage)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_NoInitialStage);
}

TEST_F(QuestLoaderTest, Load_TwoInitialStagesReturnsMultipleInitialStages)
{
    ExpectError(LoadStages(
        "<Stage id=\"a\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"
        "<Stage id=\"b\" initial=\"true\" next=\"end\">\n"
        "  <Objective id=\"p\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_MultipleInitialStages);
}

TEST_F(QuestLoaderTest, Load_SelfNextReturnsStageCycle)
{
    ExpectError(LoadStages(
        "<Stage id=\"s\" initial=\"true\" next=\"s\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_StageCycle);
}

TEST_F(QuestLoaderTest, Load_NextLoopReturnsStageCycle)
{
    ExpectError(LoadStages(
        "<Stage id=\"a\" initial=\"true\" next=\"b\">\n"
        "  <Objective id=\"o\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n"
        "<Stage id=\"b\" next=\"a\">\n"
        "  <Objective id=\"p\" type=\"EnemyKilled\"/>\n"
        "</Stage>\n" + std::string(k_EndStage)), QuestError::Loader_StageCycle);
}

// A catalog that only knows names, like a tool without the game's C++ types
class NamesOnlyCatalog : public QuestCatalog
{
public:
    bool HasEvent( std::string const& inEvent ) const noexcept override { return inEvent == "EnemyKilled"; }
    bool HasEventField( std::string const& inEvent, std::string_view inField ) const noexcept override
    {
        return HasEvent( inEvent ) && inField == "target";
    }
    bool IsValidFilter( std::string const&, std::string_view, std::string_view inValue ) const override
    {
        return inValue != "dragon";
    }
    std::size_t FindActionId( std::string_view ) const noexcept override { return k_InvalidIndex; }
    std::size_t FindConditionId( std::string_view ) const noexcept override { return k_InvalidIndex; }
    bool IsValidActionArg( std::size_t, std::string_view, std::string_view ) const override { return false; }
    bool IsValidConditionArg( std::size_t, std::string_view, std::string_view ) const override { return false; }
};

TEST_F(QuestLoaderTest, Load_ValidatesAgainstAnyCatalog)
{
    NamesOnlyCatalog catalog;
    auto const load = [&]( std::string const& inObjective )
    {
        {
            std::ofstream file(m_XmlPath, std::ios::trunc);
            file << "<Quest id=\"q\" title=\"Q\">\n<Stage id=\"s\" initial=\"true\" next=\"end\">\n"
                 << inObjective << "\n</Stage>\n" << k_EndStage << "</Quest>\n";
        }
        QuestDef quest;
        return QuestLoader(m_XmlPath, QuestLoaderContext{ catalog, m_Vfs }, m_Set, quest);
    };

    EXPECT_TRUE( load("<Objective id=\"o\" type=\"EnemyKilled\" target=\"wolf\"/>") );
    EXPECT_FALSE( load("<Objective id=\"o\" type=\"ItemPickedUp\"/>") );
    EXPECT_FALSE( load("<Objective id=\"o\" type=\"EnemyKilled\" level=\"3\"/>") );
    EXPECT_FALSE( load("<Objective id=\"o\" type=\"EnemyKilled\" target=\"dragon\"/>") );
}

}
