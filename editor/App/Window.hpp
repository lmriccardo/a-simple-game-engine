#pragma once

#include <optional>

#include <SDL3/SDL.h>

#include "Project/ProjectManager.hpp"

/** @brief Sets inWindow's icon from the editor's bundled icon.png; logs and keeps the default on failure. */
void SetWindowIcon( SDL_Window* inWindow ) noexcept;

/** @brief Titles inWindow after inProject, or plainly when there is none. */
void UpdateWindowTitle( SDL_Window* inWindow, Project const* inProject ) noexcept;
