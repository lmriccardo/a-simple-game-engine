#pragma once

#include "TimeUtils.hpp"

namespace asge::time
{

/**
 * @brief An in-game clock: a day count plus a time of day, advanced per frame.
 *
 * Follows the engine's scaled time (DeltaTime()), multiplied by its own rate,
 * so the global time scale and time::Pause() both affect it. Use it for day
 * and night cycles or in-game hours; use Stopwatch to measure real time.
 * Call Update() once per frame.
 */
class Clock
{
private:
    float       m_SecondsRatio  {1.0f};                 // In-game seconds per real second
    TimeStruct  m_TimeDay       {0.0f, 0.0f, 0.0f};     // Total elapsed time; hours exceed 24 across days
    float       m_SecondsAcc    {0.0f};                 // Fractional seconds not yet applied
    bool        m_IsPaused      {false};                // Paused on this clock only

public:
    /**
     * @brief Set how many in-game seconds pass per real second.
     *
     * 1 is real time, 60 makes one real second one in-game minute. Negative
     * values are clamped to 0, which stops the clock.
     */
    void SetRate( float inRate ) noexcept;

    /**
     * @brief Set the current day and the time of that day (h, m, s).
     *
     * Drops any fractional seconds collected so far. inTs is normalized, so
     * 90 minutes becomes 1h 30m.
     */
    void SetTime( unsigned int inDay, TimeStruct inTs ) noexcept;

    /**
     * @brief Pause or resume this clock only.
     *
     * Independent of time::Pause(): the clock advances only when neither is
     * paused.
     */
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

    /** @brief Returns true if the clock is paused, false Otherwise */
    /** @brief True if this clock was paused with Pause(); says nothing about time::Pause() */
    bool IsPaused() const noexcept;
};

}