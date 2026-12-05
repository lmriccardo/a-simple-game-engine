#include <ASGE/Core/Time/Stopwatch.hpp>
#include <ASGE/Core/Time/Time.hpp>

#include <chrono>
#include <thread>

#include <gtest/gtest.h>

namespace
{

void Sleep( int inMs ) { std::this_thread::sleep_for( std::chrono::milliseconds( inMs ) ); }

}

using asge::time::Stopwatch;

TEST(StopwatchTest, StartsStoppedAtZero)
{
    Stopwatch s;
    EXPECT_FALSE( s.IsRunning() );
    EXPECT_FLOAT_EQ( s.ElapsedSeconds(), 0.0f );
}

TEST(StopwatchTest, CountsWhileRunning)
{
    Stopwatch s;
    s.Start();
    Sleep( 30 );
    EXPECT_TRUE( s.IsRunning() );
    EXPECT_GE( s.ElapsedSeconds(), 0.029f );
}

TEST(StopwatchTest, StopFreezesTheElapsedTime)
{
    Stopwatch s;
    s.Start();
    Sleep( 20 );
    s.Stop();
    float const frozen = s.ElapsedSeconds();
    Sleep( 20 );

    EXPECT_FALSE( s.IsRunning() );
    EXPECT_GE( frozen, 0.019f );
    EXPECT_FLOAT_EQ( s.ElapsedSeconds(), frozen );
}

TEST(StopwatchTest, StartAfterStopResumesAndAccumulates)
{
    auto const wallStart = asge::time::SteadyNow();
    Stopwatch s;
    s.Start();
    Sleep( 20 );
    s.Stop();
    Sleep( 20 ); // not counted
    s.Start();
    Sleep( 20 );
    s.Stop();

    EXPECT_GE( s.ElapsedSeconds(), 0.039f );
    float const wall = std::chrono::duration<float>( asge::time::SteadyNow() - wallStart ).count();
    EXPECT_LE( s.ElapsedSeconds(), wall - 0.019f ); // the 20 ms stopped gap is not counted
}

TEST(StopwatchTest, StartWhileRunningDoesNotRestartTheRun)
{
    Stopwatch s;
    s.Start();
    Sleep( 25 );
    s.Start();
    EXPECT_GE( s.ElapsedSeconds(), 0.024f );
}

TEST(StopwatchTest, ResetStopsAndZeroes)
{
    Stopwatch s;
    s.Start();
    Sleep( 10 );
    s.Reset();

    EXPECT_FALSE( s.IsRunning() );
    EXPECT_FLOAT_EQ( s.ElapsedSeconds(), 0.0f );
}

TEST(StopwatchTest, RestartClearsThenRuns)
{
    Stopwatch s;
    s.Start();
    Sleep( 40 );
    s.Restart();

    EXPECT_TRUE( s.IsRunning() );
    EXPECT_LT( s.ElapsedSeconds(), 0.035f );
}

TEST(StopwatchTest, IgnoresGlobalTimeScaleAndPause)
{
    asge::time::Scale( 0.0f );
    asge::time::Pause( true );

    Stopwatch s;
    s.Start();
    Sleep( 25 );
    float const e = s.ElapsedSeconds();

    asge::time::Scale( 1.0f );
    asge::time::Pause( false );

    EXPECT_GE( e, 0.024f );
}
