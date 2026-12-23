#pragma once

#include "App/EditorState.hpp"

/** @brief Creates the window, ImGui and the panels' state and resumes the last session; false if the video system failed. */
bool InitEditor( EditorState& s );

/** @brief Runs one frame: events, UI, drawing and autosave. */
void RunFrame( EditorState& s );

/** @brief Saves session and prefs and tears ImGui down. */
void ShutdownEditor( EditorState& s );
