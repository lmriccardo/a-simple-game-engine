#pragma once

#include "TimeUtils.hpp"

namespace asge::time
{

/**
 * @brief Measures elapsed real time between Start() and Stop().
 *
 * Reads the steady clock directly, so it ignores the global time scale and
 * time::Pause(): it is meant for real-time measurements, not gameplay time
 * (see Clock for that). Start/Stop can be repeated and the time accumulates
 * until Reset().
 */
class Stopwatch
{
private:
    Timepoint m_Start   {};     // When the current run began; valid only while running
    Duration  m_Accum   {};     // Time from earlier, already stopped runs
    bool      m_Running {false};    // True between Start() and Stop()

public:
    /** @brief Starts or resumes counting; does nothing if already running */
    void Start() noexcept;

    /** @brief Stops counting and keeps the elapsed time; does nothing if stopped */
    void Stop() noexcept;

    /** @brief Stops and clears the elapsed time back to zero */
    void Reset() noexcept;

    /** @brief Clears the elapsed time and starts counting again */
    void Restart() noexcept;

    bool IsRunning() const noexcept;

    /**
     * @brief Total counted time as a duration.
     *
     * Includes the current run while the stopwatch is running.
     */
    Duration Elapsed() const noexcept;

    /** @brief Total counted time in seconds */
    float ElapsedSeconds() const noexcept;
};

}
