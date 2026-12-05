#include <ASGE/Core/Time/Clock.hpp>
#include <ASGE/Core/Time/Time.hpp>

#include <chrono>
#include <thread>

#include <gtest/gtest.h>

namespace
{

using asge::time::Clock;
using asge::time::TimeStruct;

// Ticks the global TimeSystem after a real sleep, with a huge scale so one
// frame is many in-game seconds. Returns nothing: callers only assert bounds.
void TickFrame( float inScale )
{
    asge::time::Scale( inScale );
    asge::time::Pause( false );
    GET_TIMESYSTEM.Tick();
    std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
    GET_TIMESYSTEM.Tick();
}

void ResetGlobalTime()
{
    asge::time::Scale( 1.0f );
    asge::time::Pause( false );
}

}

TEST(ClockTest, StartsAtDayZeroMidnightRunningAtRealTime)
{
    Clock c;
    EXPECT_EQ( c.Day(), 0u );
    EXPECT_FLOAT_EQ( c.TotalSeconds(), 0.0f );
    EXPECT_FLOAT_EQ( c.Rate(), 1.0f );
    EXPECT_FALSE( c.IsPaused() );
}

TEST(ClockTest, SetTimeSplitsIntoDayAndTimeOfDay)
{
    Clock c;
    c.SetTime( 3, TimeStruct{ 14.0f, 30.0f, 15.0f } );

    EXPECT_EQ( c.Day(), 3u );
    auto const tod = c.TimeOfDay();
    EXPECT_FLOAT_EQ( tod.m_Hours, 14.0f );
    EXPECT_FLOAT_EQ( tod.m_Minutes, 30.0f );
    EXPECT_FLOAT_EQ( tod.m_Seconds, 15.0f );
    EXPECT_FLOAT_EQ( c.TotalSeconds(), 3 * 86400.0f + 14 * 3600.0f + 30 * 60.0f + 15.0f );
}

TEST(ClockTest, SetRateClampsNegativeToZero)
{
    Clock c;
    c.SetRate( 60.0f );
    EXPECT_FLOAT_EQ( c.Rate(), 60.0f );
    c.SetRate( -5.0f );
    EXPECT_FLOAT_EQ( c.Rate(), 0.0f );
}

TEST(ClockTest, PauseFlagRoundTrips)
{
    Clock c;
    c.Pause( true );
    EXPECT_TRUE( c.IsPaused() );
    c.Pause( false );
    EXPECT_FALSE( c.IsPaused() );
}

TEST(ClockTest, UpdateAdvancesByScaledDeltaTimesRate)
{
    Clock c;
    c.SetRate( 1.0f );
    TickFrame( 1000.0f ); // ~20 ms * 1000 = ~20 in-game seconds
    c.Update();
    ResetGlobalTime();

    EXPECT_GE( c.TotalSeconds(), 1.0f );
}

TEST(ClockTest, PausedClockDoesNotAdvance)
{
    Clock c;
    c.Pause( true );
    TickFrame( 1000.0f );
    c.Update();
    ResetGlobalTime();

    EXPECT_FLOAT_EQ( c.TotalSeconds(), 0.0f );
}

TEST(ClockTest, ZeroRateStopsTheClock)
{
    Clock c;
    c.SetRate( 0.0f );
    TickFrame( 1000.0f );
    c.Update();
    ResetGlobalTime();

    EXPECT_FLOAT_EQ( c.TotalSeconds(), 0.0f );
}

TEST(ClockTest, GlobalPauseStopsTheClock)
{
    Clock c;
    asge::time::Scale( 1000.0f );
    asge::time::Pause( true );
    GET_TIMESYSTEM.Tick();
    std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
    GET_TIMESYSTEM.Tick();
    c.Update();
    ResetGlobalTime();

    EXPECT_FLOAT_EQ( c.TotalSeconds(), 0.0f );
}

TEST(ClockTest, CrossingMidnightRollsTheDayOver)
{
    Clock c;
    c.SetTime( 0, TimeStruct{ 23.0f, 59.0f, 59.0f } );
    TickFrame( 1000.0f ); // pushes well past midnight
    c.Update();
    ResetGlobalTime();

    EXPECT_GE( c.Day(), 1u );
    EXPECT_LT( c.TimeOfDay().m_Hours, 24.0f );
}

TEST(TimeUtilsTest, TsToStringFormatsZeroPaddedHhMmSs)
{
    EXPECT_EQ( asge::time::TsToString( TimeStruct{ 0.0f, 0.0f, 0.0f } ), "00:00:00" );
    EXPECT_EQ( asge::time::TsToString( TimeStruct{ 7.0f, 5.0f, 9.0f } ), "07:05:09" );
    EXPECT_EQ( asge::time::TsToString( TimeStruct{ 23.0f, 59.0f, 59.0f } ), "23:59:59" );
}

TEST(TimeUtilsTest, TsToStringTruncatesFractionalSecondsAndDoesNotWrapHours)
{
    EXPECT_EQ( asge::time::TsToString( TimeStruct{ 1.0f, 2.0f, 3.9f } ), "01:02:03" );
    EXPECT_EQ( asge::time::TsToString( TimeStruct{ 30.0f, 0.0f, 0.0f } ), "30:00:00" );
}
