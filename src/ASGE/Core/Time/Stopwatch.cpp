#include "Stopwatch.hpp"

void asge::time::Stopwatch::Start() noexcept
{
    if ( m_Running ) return;
    m_Start = SteadyNow();
    m_Running = true;
}

void asge::time::Stopwatch::Stop() noexcept
{
    if ( !m_Running ) return;
    m_Accum += SteadyNow() - m_Start;
    m_Running = false;
}

void asge::time::Stopwatch::Reset() noexcept
{
    m_Accum = Duration{};
    m_Running = false;
}

void asge::time::Stopwatch::Restart() noexcept
{
    Reset();
    Start();
}

bool asge::time::Stopwatch::IsRunning() const noexcept
{
    return m_Running;
}

asge::time::Duration asge::time::Stopwatch::Elapsed() const noexcept
{
    return m_Running ? m_Accum + ( SteadyNow() - m_Start ) : m_Accum;
}

float asge::time::Stopwatch::ElapsedSeconds() const noexcept
{
    return std::chrono::duration_cast<Seconds>( Elapsed() ).count();
}
