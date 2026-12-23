#pragma once

#include "App/EditorState.hpp"

/** @brief Resets the waypoint and collider edit modes when their target entity has lost its component. */
void HealEditModes( EditorState& s );

/** @brief Drains SDL events: shortcuts, picking, entity/waypoint/collider drags, camera pan and zoom. */
void ProcessEvents( EditorState& s );
