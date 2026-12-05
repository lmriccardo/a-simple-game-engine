#pragma once

#include <chrono>
#include <ctime>
#include <sstream>
#include <cstdint>

#include <ASGE/Core/Strings.hpp>

namespace asge::time
{

using SystemClock = std::chrono::system_clock;
using SteadyClock = std::chrono::steady_clock;
using Seconds     = std::chrono::duration<float>;
using Timestamp   = SystemClock::time_point;
using Timepoint   = SteadyClock::time_point;
using Duration    = SteadyClock::duration;

struct TimeStruct
{
    float m_Hours;      // Hours; not wrapped at 24
    float m_Minutes;    // Minutes in [0, 60)
    float m_Seconds;    // Seconds in [0, 60)
};

inline constexpr float k_SecondsPerMinute    = 60.0f;
inline constexpr float k_MinutesPerHour      = 60.0f;
inline constexpr float k_HoursPerDay         = 24.0f;
inline constexpr float k_SecondsPerHour      = k_SecondsPerMinute * k_MinutesPerHour;
inline constexpr float k_SecondsPerDay       = k_SecondsPerHour * k_HoursPerDay;

/** @brief Converts the input time day from (h, m, s) into seconds */
float TimeStructToSeconds( TimeStruct inTimeStruct ) noexcept;

/** @brief Constructs a TimeStruct from input seconds */
TimeStruct TimeStructFromSeconds( float inSeconds ) noexcept;

/** @brief Advance the input time struct by the given number of seconds */
void UpdateTimeStruct( TimeStruct& inTimeStruct, float inSeconds ) noexcept;

/** @brief Computes how many days have passed from day 0 (0, 0, 0) */
unsigned int NumberOfDayPassed( TimeStruct inTimeStruct ) noexcept;

/** @brief Converts time struct into string hh:mm:ss */
str::String TsToString( TimeStruct inTimeStruct ) noexcept;

/**
 * @brief Get the current time as a chrono time point.
 *
 * Wall-clock time from the system clock; it can jump if the system time
 * changes. Use SteadyNow() to measure durations.
 */
inline Timestamp Now() noexcept { return SystemClock::now(); }

/**
 * @brief Get the current timepoint from the steady clock.
 *
 * Monotonic: never goes backwards, which makes it the right clock for
 * measuring elapsed time.
 */
inline Timepoint SteadyNow() noexcept { return SteadyClock::now(); }

/**
 * @brief Converts the input timestamp into a localtime (calendar time).
 *
 * Uses the machine's local time zone. The result is a plain std::tm value,
 * so it is safe to keep.
 */
std::tm LocalTime( Timestamp const& inTimestamp ) noexcept;

/**
 * @brief Format the input timestamp into string
 * 
 * Given an input timestamp and the formatting string
 * it returns the formatted string plus the milliseconds
 * precision like: `<format>.<ms>`. inFormat is a strftime format string
 * and the timestamp is a system clock time point, shown in local time.
 */
std::string FormatTimestamp( 
    Timestamp const& inTimestamp, char const* inFormat );

/**
 * @brief Returns the nanoseconds passed from the input timepoint.
 *
 * T is the clock type (system or steady), deduced from inStart. Compares
 * against T::now(), so inStart must come from the same clock.
 */
template<typename T>
std::int64_t NanosFrom( std::chrono::time_point<T> inStart ) noexcept
{
    auto elapsed = T::now() - inStart;
    auto nanos_d = std::chrono::duration_cast<std::chrono::nanoseconds>( elapsed );
    return nanos_d.count();
}

}