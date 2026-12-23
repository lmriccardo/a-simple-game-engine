#pragma once

#include "App/EditorState.hpp"

/** @brief Draws the main menu bar; its items raise the s.m_Open* request flags. */
void DrawMainMenuBar( EditorState& s );

/** @brief Runs what the menu or a shortcut asked for: open a recent project, a pending C++ action. */
void RunMenuRequests( EditorState& s );
