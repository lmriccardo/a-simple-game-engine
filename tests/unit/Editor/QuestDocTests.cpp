#include "Designers/Quest/QuestDoc.hpp"

#include <ASGE/Core/Meta/Reflection/ReflectionErrors.hpp>
#include <ASGE/Game/Design/Quests/QuestLoader.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace
{

using namespace asge::game::quest;

QuestTypesDoc Types()
{
    return {
        .m_Events     = { { "AreaEntered", { "target" } }, { "DialogueFinished", { "target" } },
                          { "NpcDied", { "target" } } },
        .m_Actions    = { { "give_reward", {} } },
        .m_Conditions = { { "MinLevel", { "value" } } },
    };
}

constexpr char const* kQuestXml = R"(<Quest id="the_hunters_trust" title="The Hunter's Trust">
  <Prerequisites>
    <QuestCompleted quest="wolves_of_the_forest"/>
  </Prerequisites>
  <Excludes quest="the_poachers_deal"/>
  <FailIf>
    <Event type="NpcDied" target="hunter"/>
  </FailIf>
  <Stage id="track" next="decide" initial="true">
    <Description>Find the den of the wolf pack.</Description>
    <Objective id="find_pup" type="AreaEntered" target="wolf_den"/>
  </Stage>
  <Stage id="decide" next="complete">
    <Description>Tell the hunter what you found.</Description>
    <Objective id="talk_verdict" type="DialogueFinished" target="hunter_verdict" count="2"/>
    <Transition goto="mercy_end">
      <Flag name="spared_pup"/>
      <Not>
        <Condition name="MinLevel" value="3"/>
      </Not>
    </Transition>
  </Stage>
  <Stage id="mercy_end" final="true">
    <OnEnter>
      <SetFlag name="hunter_trusts_you" value="true"/>
      <Action name="give_reward"/>
    </OnEnter>
  </Stage>
  <Stage id="complete" final="true"/>
</Quest>
)";

constexpr char const* kQuestSetXml = R"(<QuestSet>
  <Flags>
    <Flag name="spared_pup"/>
    <Flag name="hunter_trusts_you"/>
  </Flags>
  <Quest name="wolves_of_the_forest" path="assets/quest_1.xml"/>
  <Quest name="the_hunters_trust" path="assets/quest_2.xml"/>
</QuestSet>
)";

class QuestDocTest : public ::testing::Test
{
protected:
    std::filesystem::path m_Dir;

    void SetUp() override
    {
        m_Dir = std::filesystem::temp_directory_path()
            / ( "asge_quest_doc_" + std::to_string( reinterpret_cast<std::uintptr_t>( this ) ) );
        std::filesystem::create_directories( m_Dir );
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all( m_Dir, ec );
    }

    std::filesystem::path Write( std::string const& inName, char const* inText ) const
    {
        auto const path = m_Dir / inName;
        std::ofstream( path, std::ios::trunc ) << inText;
        return path;
    }
};

TEST_F( QuestDocTest, Readers_RejectAFileOfAnotherKind )
{
    auto const types = Write( "other.xml", "<Other/>" );
    auto const set = Write( "set.xml", kQuestSetXml );

    EXPECT_FALSE( ReadQuestSet( types ) );
    EXPECT_FALSE( ReadQuest( set ) );
    EXPECT_TRUE( ReadQuestSet( set ) );
}

TEST_F( QuestDocTest, ReadQuest_KeepsEveryElement )
{
    auto quest = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( quest );

    auto const& doc = quest.Value();
    EXPECT_EQ( doc.m_Id, "the_hunters_trust" );
    EXPECT_EQ( doc.m_Excludes, std::vector<std::string>{ "the_poachers_deal" } );
    ASSERT_EQ( doc.m_Prerequisites.size(), 1u );
    EXPECT_EQ( doc.m_Prerequisites[0].m_Kind, "QuestCompleted" );
    ASSERT_EQ( doc.m_FailIf.size(), 1u );
    EXPECT_EQ( doc.m_FailIf[0].m_Type, "NpcDied" );

    ASSERT_EQ( doc.m_Stages.size(), 4u );
    EXPECT_TRUE( doc.m_Stages[0].m_Initial );
    EXPECT_EQ( doc.m_Stages[1].m_Objectives[0].m_Count, 2u );
    ASSERT_EQ( doc.m_Stages[1].m_Transitions.size(), 1u );
    auto const& conditions = doc.m_Stages[1].m_Transitions[0].m_Conditions;
    ASSERT_EQ( conditions.size(), 2u );
    EXPECT_EQ( conditions[1].m_Kind, "Not" );
    EXPECT_EQ( conditions[1].m_Children[0].m_Kind, "Condition" );
    EXPECT_EQ( doc.m_Stages[2].m_OnEnter.size(), 2u );
}

TEST_F( QuestDocTest, WriteQuest_ReadsBackAndLoadsInTheEngine )
{
    QuestTypesDoc const types = Types();
    DocCatalog catalog( types );

    auto first = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( first );

    auto const rewritten = m_Dir / "rewritten.xml";
    ASSERT_TRUE( BuildQuestXml( first.Value() ).SaveToFile( rewritten ) );

    auto second = ReadQuest( rewritten );
    ASSERT_TRUE( second );
    EXPECT_EQ( BuildQuestXml( first.Value() ).ToString().Value(), BuildQuestXml( second.Value() ).ToString().Value() );

    // The engine accepts the rewritten file, checked against the types alone
    QuestSet set;
    for ( auto const* flag : { "spared_pup", "hunter_trusts_you" } ) set.m_Flags.Declare( flag );
    for ( auto const* name : { "wolves_of_the_forest", "the_hunters_trust", "the_poachers_deal" } )
    {
        set.m_QuestLookup.emplace( name, set.m_Quests.size() );
        set.m_Quests.emplace_back();
    }

    asge::filesystem::VirtualFileSystem vfs;
    QuestDef loaded;
    auto result = QuestLoader( rewritten, QuestLoaderContext{ catalog, vfs }, set, loaded );
    EXPECT_TRUE( result ) << result.Error().s_Detail;
}

TEST_F( QuestDocTest, WriteQuestSet_ReadsBack )
{
    auto first = ReadQuestSet( Write( "set.xml", kQuestSetXml ) );
    ASSERT_TRUE( first );
    EXPECT_EQ( first.Value().m_Flags.size(), 2u );
    ASSERT_EQ( first.Value().m_Quests.size(), 2u );
    EXPECT_EQ( first.Value().m_Quests[1].m_Path, "assets/quest_2.xml" );

    auto const rewritten = m_Dir / "rewritten_set.xml";
    ASSERT_TRUE( BuildQuestSetXml( first.Value() ).SaveToFile( rewritten ) );

    auto second = ReadQuestSet( rewritten );
    ASSERT_TRUE( second );
    EXPECT_EQ( second.Value().m_Flags, first.Value().m_Flags );
    EXPECT_EQ( second.Value().m_Quests[0].m_Name, "wolves_of_the_forest" );
}

TEST_F( QuestDocTest, Catalog_AnswersFromTheTypes )
{
    QuestTypesDoc const types = Types();
    DocCatalog catalog( types );

    EXPECT_TRUE( catalog.HasEvent( "NpcDied" ) );
    EXPECT_FALSE( catalog.HasEvent( "BossKilled" ) );
    EXPECT_TRUE( catalog.HasEventField( "NpcDied", "target" ) );
    EXPECT_FALSE( catalog.HasEventField( "NpcDied", "level" ) );
    EXPECT_EQ( catalog.FindActionId( "nope" ), k_InvalidIndex );
    EXPECT_TRUE( catalog.IsValidConditionArg( catalog.FindConditionId( "MinLevel" ), "value", "3" ) );
    EXPECT_FALSE( catalog.IsValidConditionArg( catalog.FindConditionId( "MinLevel" ), "level", "3" ) );
    EXPECT_FALSE( catalog.IsValidActionArg( catalog.FindActionId( "give_reward" ), "amount", "3" ) );
}

TEST_F( QuestDocTest, ValidateQuest_ReportsWhatTheLoaderRejects )
{
        auto setFile = ReadQuestSet( Write( "set.xml", kQuestSetXml ) );
    auto questFile = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( setFile && questFile );

    QuestTypesDoc const types = Types();
    QuestSetDoc set = setFile.Value();
    QuestDoc quest = questFile.Value();

    // The demo quest excludes a quest this small set does not list
    EXPECT_FALSE( ValidateQuest( set, types, quest ) );

    set.m_Quests.push_back( { .m_Name = "the_poachers_deal", .m_Path = "assets/quest_3.xml" } );
    auto ok = ValidateQuest( set, types, quest );
    EXPECT_TRUE( ok ) << ok.Error().s_Detail;

    quest.m_Stages[0].m_Objectives[0].m_Type = "BossKilled";
    EXPECT_FALSE( ValidateQuest( set, types, quest ) );
}

TEST_F( QuestDocTest, ValidateQuest_AcceptsAnEventWithoutFields )
{
        auto setFile = ReadQuestSet( Write( "set.xml", kQuestSetXml ) );
    auto questFile = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( setFile && questFile );

    QuestTypesDoc types = Types();
    QuestSetDoc set = setFile.Value();
    QuestDoc quest = questFile.Value();
    set.m_Quests.push_back( { .m_Name = "the_poachers_deal", .m_Path = "assets/quest_3.xml" } );

    types.m_Events.push_back( { .m_Name = "BossKilled" } );
    quest.m_Stages[0].m_Objectives[0].m_Type = "BossKilled";
    quest.m_Stages[0].m_Objectives[0].m_Filters.clear();

    auto result = ValidateQuest( set, types, quest );
    EXPECT_TRUE( result ) << result.Error().s_Detail;
}

// ─── Module types ─────────────────────────────────────

TEST_F( QuestDocTest, ReadModuleTypes_SortsByBaseAndNamesAsQuestFilesDo )
{
    auto types = ReadModuleTypes( ASGE_MODULE_QUEST );
    ASSERT_TRUE( types ) << types.Error().s_Detail;

    ASSERT_EQ( types.Value().m_Events.size(), 1u );
    EXPECT_EQ( types.Value().m_Events[0].m_Name, "Quest" );
    EXPECT_EQ( types.Value().m_Events[0].m_Fields, ( std::vector<std::string>{ "reward", "title" } ) );
    ASSERT_EQ( types.Value().m_Actions.size(), 1u );
    EXPECT_EQ( types.Value().m_Actions[0].m_Name, "Reward" );
    // m_Internal is Hidden, so it is not offered
    EXPECT_EQ( types.Value().m_Actions[0].m_Fields, std::vector<std::string>{ "amount" } );
    EXPECT_EQ( types.Value().m_Actions[0].m_FieldTypes.size(), 1u );
    ASSERT_EQ( types.Value().m_Conditions.size(), 1u );
    EXPECT_TRUE( types.Value().m_Conditions[0].m_Fields.empty() );
}

TEST_F( QuestDocTest, Catalog_ChecksValuesAgainstTheFieldType )
{
    auto types = ReadModuleTypes( ASGE_MODULE_QUEST );
    ASSERT_TRUE( types ) << types.Error().s_Detail;
    DocCatalog catalog( types.Value() );

    EXPECT_TRUE( catalog.IsValidFilter( "Quest", "reward", "50" ) );
    EXPECT_FALSE( catalog.IsValidFilter( "Quest", "reward", "abc" ) );
    EXPECT_FALSE( catalog.IsValidFilter( "Quest", "reward", "5x" ) );
    EXPECT_TRUE( catalog.IsValidFilter( "Quest", "title", "anything at all" ) );
    EXPECT_FALSE( catalog.IsValidFilter( "Quest", "missing", "1" ) );

    auto const reward = catalog.FindActionId( "Reward" );
    EXPECT_TRUE( catalog.IsValidActionArg( reward, "amount", "3" ) );
    EXPECT_FALSE( catalog.IsValidActionArg( reward, "amount", "three" ) );
}

TEST_F( QuestDocTest, Catalog_BoolFieldsTakeTrueOrFalseAndUnknownTypesAnything )
{
    struct Custom {};
    QuestTypesDoc const types{
        .m_Events = { { "Toggled", { "on", "who" },
                        { asge::rtti::TypeIdOf<bool>(), asge::rtti::TypeIdOf<Custom>() } } },
    };
    DocCatalog catalog( types );

    EXPECT_TRUE( catalog.IsValidFilter( "Toggled", "on", "false" ) );
    EXPECT_FALSE( catalog.IsValidFilter( "Toggled", "on", "yes" ) );
    EXPECT_TRUE( catalog.IsValidFilter( "Toggled", "who", "whatever" ) );
}

TEST_F( QuestDocTest, ReadModuleTypes_MissingModuleFails )
{
    auto types = ReadModuleTypes( m_Dir / "none.dll" );
    ASSERT_FALSE( types );
    EXPECT_EQ( types.Error().s_Code, make_error_code( asge::errors::ModuleError::CopyFailed ) );
}

}
