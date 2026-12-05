#include "Clock.hpp"

#include <cmath>
#include <limits>

#include <ASGE/Core/Math/Scalar.hpp>
#include "Time.hpp"

constexpr float k_MaxFloat = std::numeric_limits<float>::max();

void asge::time::Clock::SetRate(float inRate) noexcept
{
    m_SecondsRatio = math::Clamp( inRate, 0.0f, k_MaxFloat );
}

void asge::time::Clock::SetTime(unsigned int inDay, TimeStruct inTs) noexcept
{
    const float daySeconds = inDay * k_SecondsPerDay;
    UpdateTimeStruct( inTs, daySeconds );
    m_TimeDay = inTs;
    m_SecondsAcc = 0.0f;
}

void asge::time::Clock::Pause(bool inPauseState) noexcept
{
    m_IsPaused = inPauseState;
}

void asge::time::Clock::Update() noexcept
{
    if ( m_IsPaused ) return;

    // Collect the fractional seconds and only apply whole ones: adding a tiny
    // per-frame step to a large total would lose precision in a float.
    m_SecondsAcc += DeltaTime() * m_SecondsRatio;

    const float whole = std::floor( m_SecondsAcc );
    if ( whole < 1.0f ) return;

    UpdateTimeStruct( m_TimeDay, whole );
    m_SecondsAcc -= whole;
}

float asge::time::Clock::Rate() const noexcept
{
    return m_SecondsRatio;
}

unsigned int asge::time::Clock::Day() const noexcept
{
    return NumberOfDayPassed( m_TimeDay );
}

asge::time::TimeStruct asge::time::Clock::TimeOfDay() const noexcept
{
    const float dayStart = static_cast<float>( Day() ) * k_SecondsPerDay;
    return TimeStructFromSeconds( TotalSeconds() - dayStart );
}

float asge::time::Clock::TotalSeconds() const noexcept
{
    return TimeStructToSeconds( m_TimeDay );
}

bool asge::time::Clock::IsPaused() const noexcept
{
    return m_IsPaused;
}
