#include <gtest/gtest.h>

#include <fstream>
#include <string>

#include <ASGE/Core/Meta/Reflection/ModuleLoader.hpp>

namespace
{

using namespace asge::reflection;
using asge::errors::ModuleError;

class ModuleLoaderTest : public ::testing::Test
{
protected:
    TypeRegistry m_Registry;
    ModuleLoader m_Loader{ m_Registry };

    // Asserts that loading inPath fails with inError and adds nothing
    void ExpectFailure( asge::filesystem::Path const& inPath, ModuleError inError )
    {
        auto result = m_Loader.Load( inPath );
        ASSERT_FALSE( result.IsOk() );
        EXPECT_EQ( result.Code(), make_error_code( inError ) );
        EXPECT_EQ( m_Loader.Count(), 0u );
        EXPECT_EQ( m_Registry.Find( "module_test::Extra" ), nullptr );
    }
};

// ─── Load ─────────────────────────────────────────────

TEST_F(ModuleLoaderTest, Load_RegistersTheModuleTypes)
{
    auto result = m_Loader.Load( ASGE_MODULE_GOOD );
    ASSERT_TRUE( result.IsOk() ) << result.Error().s_Detail;

    EXPECT_EQ( result.Value().size(), 2u );
    ASSERT_NE( m_Registry.Find( "module_test::BossQuest" ), nullptr );
}

TEST_F(ModuleLoaderTest, Load_TypesCanBeConstructedWrittenAndDestroyed)
{
    ASSERT_TRUE( m_Loader.Load( ASGE_MODULE_GOOD ) );
    TypeInfo const* boss = m_Registry.Find( "module_test::BossQuest" );
    ASSERT_NE( boss, nullptr );

    ObjectRef const object = boss->Construct();
    std::string const title( 64, 'x' ); // Too long for the small buffer: reallocates
    EXPECT_TRUE( boss->GetField( "m_Reward" ).Set<int>( object, 50 ) );
    EXPECT_TRUE( boss->GetField( "m_Title" ).Set<std::string>( object, title ) );

    auto read = boss->GetField( "m_Title" ).Get<std::string>( object );
    ASSERT_TRUE( read.IsOk() );
    EXPECT_EQ( *read.Value(), title );
    EXPECT_TRUE( boss->Destroy( object ) );
}

// ─── Load failures ────────────────────────────────────

TEST_F(ModuleLoaderTest, Load_MissingFileReturnsCopyFailed)
{
    ExpectFailure( "no_such_module.dll", ModuleError::CopyFailed );
}

TEST_F(ModuleLoaderTest, Load_NotALibraryReturnsOpenFailed)
{
    auto const path = std::filesystem::temp_directory_path() / "asge_not_a_library.dll";
    std::ofstream( path ) << "text";
    ExpectFailure( path, ModuleError::OpenFailed );
    std::filesystem::remove( path );
}

TEST_F(ModuleLoaderTest, Load_NoExportsReturnsMissingEntryPoint)
{
    ExpectFailure( ASGE_MODULE_NO_ENTRY, ModuleError::MissingEntryPoint );
}

TEST_F(ModuleLoaderTest, Load_OtherAbiReturnsAbiMismatch)
{
    ExpectFailure( ASGE_MODULE_WRONG_ABI, ModuleError::AbiMismatch );
}

TEST_F(ModuleLoaderTest, Load_EntryReturningFalseRollsBack)
{
    ExpectFailure( ASGE_MODULE_FAILING, ModuleError::RegistrationFailed );
}

// ─── Unload ───────────────────────────────────────────

TEST_F(ModuleLoaderTest, UnloadLast_RemovesOnlyTheLastModule)
{
    ASSERT_TRUE( m_Loader.Load( ASGE_MODULE_GOOD ) );
    ASSERT_TRUE( m_Loader.Load( ASGE_MODULE_EXTRA ) );

    EXPECT_TRUE( m_Loader.UnloadLast() );
    EXPECT_EQ( m_Registry.Find( "module_test::Extra" ), nullptr );
    EXPECT_NE( m_Registry.Find( "module_test::Quest" ), nullptr );
}

TEST_F(ModuleLoaderTest, UnloadLast_NothingLoadedReturnsFalse)
{
    EXPECT_FALSE( m_Loader.UnloadLast() );
}

TEST_F(ModuleLoaderTest, UnloadAll_ThenLoadAgainFindsTheTypes)
{
    ASSERT_TRUE( m_Loader.Load( ASGE_MODULE_GOOD ) );
    m_Loader.UnloadAll();
    EXPECT_EQ( m_Registry.Find( "module_test::Quest" ), nullptr );

    ASSERT_TRUE( m_Loader.Load( ASGE_MODULE_GOOD ) );
    EXPECT_NE( m_Registry.Find( "module_test::Quest" ), nullptr );
}

TEST_F(ModuleLoaderTest, Destructor_UnregistersTheModuleTypes)
{
    {
        ModuleLoader loader( m_Registry );
        ASSERT_TRUE( loader.Load( ASGE_MODULE_GOOD ) );
    }
    EXPECT_EQ( m_Registry.Find( "module_test::Quest" ), nullptr );
}

TEST_F(ModuleLoaderTest, Load_LeavesTheOriginalFileWritable)
{
    ASSERT_TRUE( m_Loader.Load( ASGE_MODULE_GOOD ) );
    EXPECT_TRUE( std::ofstream( ASGE_MODULE_GOOD, std::ios::app | std::ios::binary ).is_open() );
}

} // namespace
