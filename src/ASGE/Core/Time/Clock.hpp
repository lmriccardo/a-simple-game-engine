#pragma once

#include "TimeUtils.hpp"

namespace asge::time
{

class Clock
{
private:
    float       m_SecondsRatio  {1.0f};
    TimeStruct  m_TimeDay       {0.0f, 0.0f, 0.0f};
    float       m_SecondsAcc    {0.0f};
    bool        m_IsPaused      {false};

public:
    /**
     * @brief Set how many in-game seconds pass per real second.
     *
     * 1 is real time, 60 makes one real second one in-game minute. Negative
     * values are clamped to 0, which stops the clock.
     */
    void SetRate( float inRate ) noexcept;

    /** @brief Set the current day and the time of that day (h, m, s) */
    void SetTime( unsigned int inDay, TimeStruct inTs ) noexcept;

    /** @brief Pause or resume this clock only; independent of time::Pause() */
    void Pause( bool inPauseState ) noexcept;

    /**
     * @brief Advances the clock by this frame's scaled delta times the rate.
     *
     * Call once per frame. Uses DeltaTime(), so the global time scale and
     * time::Pause() apply on top of the rate. Does nothing while this clock
     * is paused.
     */
    void Update() noexcept;

    /** @brief The in-game seconds per real second */
    float Rate() const noexcept;

    /** @brief Whole days elapsed since day 0 */
    unsigned int Day() const noexcept;

    /** @brief The time of the current day, hours in [0, 24) */
    TimeStruct TimeOfDay() const noexcept;

    /** @brief Total in-game seconds since day 0 00:00:00 */
    float TotalSeconds() const noexcept;

    bool IsPaused() const noexcept;
};

}