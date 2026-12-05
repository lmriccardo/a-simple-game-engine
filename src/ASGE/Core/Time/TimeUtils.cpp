#include "TimeUtils.hpp"

#include <cmath>
#include <cstdio>
#include <iomanip>

float asge::time::TimeStructToSeconds(TimeStruct inTimeStruct) noexcept
{
    return inTimeStruct.m_Hours   * k_SecondsPerHour
        +  inTimeStruct.m_Minutes * k_SecondsPerMinute
        +  inTimeStruct.m_Seconds;
}

asge::time::TimeStruct asge::time::TimeStructFromSeconds(float inSeconds) noexcept
{
    const float clamped = (inSeconds < 0.0f) ? 0.0f : inSeconds;

    const float hours = std::floor(clamped / 3600.0f);
    const float remAfterHours = std::fmod(clamped, 3600.0f);
    const float minutes = std::floor(remAfterHours / 60.0f);
    const float seconds = std::fmod(remAfterHours, 60.0f);

    return TimeStruct{hours, minutes, seconds};
}

void asge::time::UpdateTimeStruct(TimeStruct &inTimeStruct, float inSeconds) noexcept
{
    float tsSeconds = TimeStructToSeconds( inTimeStruct );
    tsSeconds += inSeconds;
    inTimeStruct = TimeStructFromSeconds( tsSeconds );
}

unsigned int asge::time::NumberOfDayPassed(TimeStruct inTimeStruct) noexcept
{
    return static_cast<unsigned int>( TimeStructToSeconds(inTimeStruct) / k_SecondsPerDay );
}

asge::str::String asge::time::TsToString(TimeStruct inTimeStruct) noexcept
{
    // Truncate to whole seconds; hours are not wrapped at 24, so a total of
    // 30 hours prints as 30:00:00.
    char buf[32];
    std::snprintf( buf, sizeof(buf), "%02d:%02d:%02d",
        static_cast<int>( inTimeStruct.m_Hours ),
        static_cast<int>( inTimeStruct.m_Minutes ),
        static_cast<int>( inTimeStruct.m_Seconds ) );
    return buf;
}

std::tm asge::time::LocalTime(Timestamp const &inTimestamp) noexcept
{
    using namespace std::chrono;

    auto currTime = system_clock::to_time_t( inTimestamp );
    std::tm resLocalTime;

#ifdef _MSC_VER
    localtime_s(&resLocalTime, &currTime);
#else
    localtime_r(&currTime, &resLocalTime);
#endif

    return resLocalTime;
}

std::string asge::time::FormatTimestamp(Timestamp const &inTimestamp, char const *inFormat)
{
    using namespace std::chrono;

    std::tm currTimeCalendar = LocalTime( inTimestamp );
    auto currSeconds = time_point_cast<seconds>( inTimestamp );
    auto currMillisec = duration_cast<milliseconds>( inTimestamp - currSeconds ).count();

    std::ostringstream outStream;
    outStream << std::put_time(&currTimeCalendar, inFormat)
              << "." << std::setw(3) << std::setfill('0')
              << currMillisec;

    return outStream.str();
}