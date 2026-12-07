#include "SystemEvents.hpp"

using namespace asge::sysevent;

SystemEvent asge::sysevent::_internal::ProcessEvent(void const *inPlftEvent) noexcept
{
    // If the input platform event point is a nullptr
    // it does not know which event is declared and
    // therefore return an UKNOWN system event
    if ( inPlftEvent == nullptr ) return SystemEvent::GetUnknown();

    SystemEvent rEvent;

/* #ifdef SDL_DEFINED */
    ProcessEvent_SDL( &rEvent, *static_cast<SDL_Event const*>(inPlftEvent) );
/* #else */

/* #endif */

    return rEvent;
}

bool asge::sysevent::SystemEvent::IsUnknown() const noexcept
{
    return std::holds_alternative<SystemUnknownEvent>( m_Event );
}

SystemEvent const &asge::sysevent::SystemEvent::GetUnknown() noexcept
{
    static SystemEvent se{ SystemUnknownEvent{} };
    return se;
}