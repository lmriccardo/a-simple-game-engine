// ctest runs every case in its own process, so fixtures naming temp files after an
// address can collide. Give each process a private temp directory instead.
#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <random>
#include <string>

namespace
{

class TempDirEnvironment : public ::testing::Environment
{
public:
    void SetUp() override
    {
        m_Dir = std::filesystem::temp_directory_path() / ( "asge_tests_" + std::to_string( std::random_device{}() ) );
        std::filesystem::create_directories( m_Dir );
#ifdef _WIN32
        _putenv_s( "TMP", m_Dir.string().c_str() );
#else
        setenv( "TMPDIR", m_Dir.string().c_str(), 1 );
#endif
    }

    void TearDown() override
    {
        std::error_code ignored;
        std::filesystem::remove_all( m_Dir, ignored );
    }

private:
    std::filesystem::path m_Dir;  // this process's temp directory
};

[[maybe_unused]] auto* const s_TempDirEnvironment = ::testing::AddGlobalTestEnvironment( new TempDirEnvironment );

}
