#pragma once

/* #ifdef SDL_DEFINED */

#include <SDL3/SDL_events.h>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <ASGE/SystemEvents/Enums.hpp>
#include <ASGE/Input/Keycode.hpp>

namespace asge::sysevent
{
class SystemEvent; // Forward declaration of the system event class
}

namespace asge::sysevent::_internal
{

/**
 * @brief Maps a raw SDL event type value to asge's SystemEventType.
 *
 * Only the handful of SDL events the engine understands are mapped (quit,
 * window resize, key up/down, mouse motion/button/wheel). Everything else
 * returns SystemEventType::UKNOWN, which ProcessEvent_SDL treats as "drop it".
 */
SystemEventType ToSystemEventType( std::uint32_t inType ) noexcept;

/**
 * @brief Translates an SDL keycode into asge's dense internal Keycode.
 *
 * Covers letters, digits, arrows, Escape, Space and Enter (both Return and
 * keypad Enter map to Keycode::ENTER). Unmapped keys give Keycode::UNKNOWN.
 */
input::Keycode ToKeycode( SDL_Keycode inSdlKeycode ) noexcept;

/**
 * @brief The inverse of ToKeycode.
 *
 * Keycode::UNKNOWN and Keycode::COUNT map to SDLK_UNKNOWN. Not a perfect
 * round trip: keypad Enter comes back as plain SDLK_RETURN.
 */
SDL_Keycode ToSdlKeycode( input::Keycode inKeycode ) noexcept;

/**
 * @brief Classifies inSdlEvent and routes it to the matching __process* function.
 *
 * Always overwrites *inSysEvent: it is reset to the unknown event first, so
 * an SDL event the engine does not map leaves it unknown rather than stale.
 * Dispatch goes through GetProcessMap() keyed by SystemEventCategory.
 */
void ProcessEvent_SDL( SystemEvent* inSysEvent, SDL_Event const& inSdlEvent ) noexcept;

/**
 * @brief Fills the timestamp/type fields every asge event struct shares.
 *
 * Works for any asge event deriving from SystemCommonEvent paired with the SDL
 * sub-event (key, motion, ...) that carries a timestamp field. inType is
 * the SDL event type, converted through ToSystemEventType.
 */
template<typename TEvent, typename SIEvent>
inline void __processCommonEvent_SDL(
    TEvent& inSysEvent, std::uint32_t inType, SIEvent const& inSiEvent
) noexcept
{
    inSysEvent.s_Timestamp = inSiEvent.timestamp;
    inSysEvent.s_Type = ToSystemEventType(inType);
}

/**
 * @brief Translates an SDL quit event into inSysEvent.
 *
 * Produces a SystemQuitEvent carrying the SDL timestamp. Replaces the contents
 * of *inSysEvent.
 */
void __processQuit    ( SystemEvent* inSysEvent, SDL_Event const& inSdlEvent ) noexcept;

/**
 * @brief Translates an SDL window event into inSysEvent.
 *
 * Produces a SystemWindowEvent with the window id and SDL's two data fields
 * (for a resize, the new width and height). Replaces *inSysEvent.
 */
void __processWindow  ( SystemEvent* inSysEvent, SDL_Event const& inSdlEvent ) noexcept;

/**
 * @brief Translates an SDL key up/down event into inSysEvent.
 *
 * Produces a SystemKeyboardEvent with the translated Keycode, the modifier mask,
 * and the down/repeat flags. Replaces *inSysEvent.
 */
void __processKeyboard( SystemEvent* inSysEvent, SDL_Event const& inSdlEvent ) noexcept;

/**
 * @brief Translates an SDL motion/button/wheel event into inSysEvent.
 *
 * Picks SystemMouseMotionEvent, SystemMouseButtonEvent or SystemMouseWheelEvent from the SDL
 * event type. Any other type leaves *inSysEvent set to the unknown event.
 */
void __processMouse   ( SystemEvent* inSysEvent, SDL_Event const& inSdlEvent ) noexcept;

using ProcessFn = std::function<void(SystemEvent*, SDL_Event const&)>;

/**
 * @brief Lazily-built dispatch table from SystemEventCategory to its SDL processing function.
 *
 * Built once on first use (function-local static), so it is thread-safe to
 * initialise. It has no UKNOWN entry: callers must filter unknown types
 * before indexing it with at().
 */
inline std::unordered_map<SystemEventCategory, ProcessFn> const& GetProcessMap()
{
    static const std::unordered_map<SystemEventCategory, ProcessFn> map =
    {
        { SystemEventCategory::QUIT, &__processQuit },
        { SystemEventCategory::KEYBOARD, &__processKeyboard },
        { SystemEventCategory::WINDOW, &__processWindow },
        { SystemEventCategory::MOUSE, &__processMouse }
    };

    return map;
}

}

/* #endif */