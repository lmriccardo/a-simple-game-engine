#include "QuestDoc.hpp"

#include <ASGE/Core/Meta/Reflection/ReflectionErrors.hpp>
#include <ASGE/Game/Design/Quests/QuestLoader.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace
{

using namespace asge::game::quest;

constexpr char const* kVocabularyXml = R"(<QuestVocabulary>
  <Event name="AreaEntered">
    <Field name="target" values="wolf_den,forest"/>
  </Event>
  <Event name="DialogueFinished">
    <Field name="target"/>
  </Event>
  <Event name="NpcDied">
    <Field name="target" values="hunter"/>
  </Event>
  <Action name="give_reward"/>
  <Condition name="MinLevel">
    <Arg name="value"/>
  </Condition>
</QuestVocabulary>
)";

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
    auto const vocabulary = Write( "vocabulary.xml", kVocabularyXml );
    auto const set = Write( "set.xml", kQuestSetXml );

    EXPECT_FALSE( ReadQuestSet( vocabulary ) );
    EXPECT_FALSE( ReadQuest( set ) );
    EXPECT_FALSE( ReadVocabulary( set ) );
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
    auto const vocabularyDoc = ReadVocabulary( Write( "vocabulary.xml", kVocabularyXml ) );
    ASSERT_TRUE( vocabularyDoc );
    DocVocabulary vocabulary( vocabularyDoc.Value() );

    auto first = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( first );

    auto const rewritten = m_Dir / "rewritten.xml";
    ASSERT_TRUE( BuildQuestXml( first.Value() ).SaveToFile( rewritten ) );

    auto second = ReadQuest( rewritten );
    ASSERT_TRUE( second );
    EXPECT_EQ( BuildQuestXml( first.Value() ).ToString().Value(), BuildQuestXml( second.Value() ).ToString().Value() );

    // The engine accepts the rewritten file, checked against the vocabulary file alone
    QuestSet set;
    for ( auto const* flag : { "spared_pup", "hunter_trusts_you" } ) set.m_Flags.Declare( flag );
    for ( auto const* name : { "wolves_of_the_forest", "the_hunters_trust", "the_poachers_deal" } )
    {
        set.m_QuestLookup.emplace( name, set.m_Quests.size() );
        set.m_Quests.emplace_back();
    }

    asge::filesystem::VirtualFileSystem vfs;
    QuestDef loaded;
    auto result = QuestLoader( rewritten, QuestLoaderContext{ vocabulary, vfs }, set, loaded );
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

TEST_F( QuestDocTest, Vocabulary_AnswersFromTheFile )
{
    auto doc = ReadVocabulary( Write( "vocabulary.xml", kVocabularyXml ) );
    ASSERT_TRUE( doc );
    DocVocabulary vocabulary( doc.Value() );

    EXPECT_TRUE( vocabulary.HasEvent( "NpcDied" ) );
    EXPECT_FALSE( vocabulary.HasEvent( "BossKilled" ) );
    EXPECT_TRUE( vocabulary.HasEventField( "NpcDied", "target" ) );
    EXPECT_FALSE( vocabulary.HasEventField( "NpcDied", "level" ) );
    EXPECT_TRUE( vocabulary.IsValidFilter( "AreaEntered", "target", "wolf_den" ) );
    EXPECT_FALSE( vocabulary.IsValidFilter( "AreaEntered", "target", "moon" ) );
    EXPECT_TRUE( vocabulary.IsValidFilter( "DialogueFinished", "target", "anything" ) ); // No values: free text
    EXPECT_NE( vocabulary.FindActionId( "give_reward" ), k_InvalidIndex );
    EXPECT_EQ( vocabulary.FindActionId( "nope" ), k_InvalidIndex );
    EXPECT_NE( vocabulary.FindConditionId( "MinLevel" ), k_InvalidIndex );
}

TEST_F( QuestDocTest, StarterVocabulary_WritesAndReadsBack )
{
    auto const path = m_Dir / "starter.xml";
    ASSERT_TRUE( BuildVocabularyXml( StarterVocabulary() ).SaveToFile( path ) );

    auto read = ReadVocabulary( path );
    ASSERT_TRUE( read );
    DocVocabulary vocabulary( read.Value() );
    EXPECT_TRUE( vocabulary.IsValidFilter( "EnemyKilled", "target", "wolf" ) );
    EXPECT_FALSE( vocabulary.IsValidFilter( "EnemyKilled", "target", "dragon" ) );
    EXPECT_NE( vocabulary.FindActionId( "give_reward" ), asge::game::quest::k_InvalidIndex );
    EXPECT_NE( vocabulary.FindConditionId( "MinLevel" ), asge::game::quest::k_InvalidIndex );
}

TEST_F( QuestDocTest, ValidateQuest_ReportsWhatTheLoaderRejects )
{
    auto vocabularyFile = ReadVocabulary( Write( "vocabulary.xml", kVocabularyXml ) );
    auto setFile = ReadQuestSet( Write( "set.xml", kQuestSetXml ) );
    auto questFile = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( vocabularyFile && setFile && questFile );

    VocabularyDoc const vocabulary = vocabularyFile.Value();
    QuestSetDoc set = setFile.Value();
    QuestDoc quest = questFile.Value();

    // The demo quest excludes a quest this small set does not list
    EXPECT_FALSE( ValidateQuest( set, vocabulary, quest ) );

    set.m_Quests.push_back( { .m_Name = "the_poachers_deal", .m_Path = "assets/quest_3.xml" } );
    auto ok = ValidateQuest( set, vocabulary, quest );
    EXPECT_TRUE( ok ) << ok.Error().s_Detail;

    quest.m_Stages[0].m_Objectives[0].m_Type = "BossKilled";
    EXPECT_FALSE( ValidateQuest( set, vocabulary, quest ) );
}

TEST_F( QuestDocTest, ValidateQuest_AcceptsAnEventWithoutFields )
{
    auto vocabularyFile = ReadVocabulary( Write( "vocabulary.xml", kVocabularyXml ) );
    auto setFile = ReadQuestSet( Write( "set.xml", kQuestSetXml ) );
    auto questFile = ReadQuest( Write( "q.xml", kQuestXml ) );
    ASSERT_TRUE( vocabularyFile && setFile && questFile );

    VocabularyDoc vocabulary = vocabularyFile.Value();
    QuestSetDoc set = setFile.Value();
    QuestDoc quest = questFile.Value();
    set.m_Quests.push_back( { .m_Name = "the_poachers_deal", .m_Path = "assets/quest_3.xml" } );

    vocabulary.m_Events.push_back( { .m_Name = "BossKilled" } );
    quest.m_Stages[0].m_Objectives[0].m_Type = "BossKilled";
    quest.m_Stages[0].m_Objectives[0].m_Filters.clear();

    auto result = ValidateQuest( set, vocabulary, quest );
    EXPECT_TRUE( result ) << result.Error().s_Detail;
}

// ─── Module events ────────────────────────────────────

TEST_F( QuestDocTest, ReadModuleEvents_NamesEventsAndFieldsAsQuestFilesDo )
{
    auto events = ReadModuleEvents( ASGE_MODULE_GOOD );
    ASSERT_TRUE( events ) << events.Error().s_Detail;
    ASSERT_EQ( events.Value().size(), 2u );

    auto const& boss = events.Value()[1];
    EXPECT_EQ( boss.m_Name, "BossQuest" );
    ASSERT_EQ( boss.m_Fields.size(), 3u );
    EXPECT_EQ( boss.m_Fields[0].m_Name, "rage" );
    EXPECT_EQ( boss.m_Fields[1].m_Name, "reward" );
}

TEST_F( QuestDocTest, ReadModuleEvents_MissingModuleFails )
{
    auto events = ReadModuleEvents( m_Dir / "none.dll" );
    ASSERT_FALSE( events );
    EXPECT_EQ( events.Error().s_Code, make_error_code( asge::errors::ModuleError::CopyFailed ) );
}

TEST_F( QuestDocTest, WithModuleEvents_ReplacesEventsAndKeepsAllowedValues )
{
    VocabularyDoc file = StarterVocabulary();
    auto merged = WithModuleEvents( file,
        { { .m_Name = "EnemyKilled", .m_Fields = { { .m_Name = "target" }, { .m_Name = "level" } } } } );

    ASSERT_EQ( merged.m_Events.size(), 1u );
    EXPECT_EQ( merged.m_Events[0].m_Fields[0].m_Values, file.m_Events[0].m_Fields[0].m_Values );
    EXPECT_TRUE( merged.m_Events[0].m_Fields[1].m_Values.empty() );
    EXPECT_EQ( merged.m_Actions, file.m_Actions );
}

TEST_F( QuestDocTest, WithModuleEvents_NoModuleEventsKeepsTheFile )
{
    EXPECT_EQ( WithModuleEvents( StarterVocabulary(), {} ).m_Events.size(), 1u );
}

}
