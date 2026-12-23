#pragma once

#include "App/EditorState.hpp"

/** @brief Applies the native file dialogs' queued results (create/save/open project, open scene, prefab). */
void HandleDialogResults( EditorState& s );
