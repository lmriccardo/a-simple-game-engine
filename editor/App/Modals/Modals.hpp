#pragma once

#include "App/EditorState.hpp"

/** @brief Opens the modals the s.m_Open* flags asked for, at the top-level ID-stack depth. */
void OpenRequestedPopups( EditorState& s );

/** @brief Opens the native file dialogs the s.m_Open* flags asked for. */
void OpenRequestedDialogs( EditorState& s );

/** @brief Draws the View > Grid settings modal. */
void DrawGridModal( EditorState& s );

/** @brief Draws the View > Game Window settings modal. */
void DrawGameWindowModal( EditorState& s );

/** @brief Draws the Create a Project modal. */
void DrawCreateProjectModal( EditorState& s );

/** @brief Draws the Create a Scene modal. */
void DrawCreateSceneModal( EditorState& s );

/** @brief Draws the Rename Scene and Delete Scene modals. */
void DrawSceneModals( EditorState& s );

/** @brief Draws the Delete C++ Project modal. */
void DrawDeleteCppModal( EditorState& s );

/** @brief Draws the Switch Toolchain confirmation modal. */
void DrawSwitchToolchainModal( EditorState& s );

/** @brief Draws the New C++ Project modal. */
void DrawNewCppProjectModal( EditorState& s );

/** @brief Draws the Preferences modal. */
void DrawPreferencesModal( EditorState& s );

/** @brief Draws the Select UI Element Type and Create UI Element modals. */
void DrawUIElementModals( EditorState& s, EntityListResult const& entityListResult );

/** @brief Draws every modal and opens the dialogs and popups this frame asked for. */
void DrawEditorModals( EditorState& s );
