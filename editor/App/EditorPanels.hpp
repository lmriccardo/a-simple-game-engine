#pragma once

#include "App/EditorState.hpp"
#include "Panels/Inspector.hpp"

/** @brief Draws the Entities panel and acts on its create requests; returns what it reported. */
EntityListResult DrawEntityPanel( EditorState& s );

/** @brief Applies the Entities panel's new-child, detach, remove or reparent request. */
void ApplyHierarchyAction( EditorState& s, EntityListResult const& entityListResult );

/** @brief Draws the Inspector and acts on its entity actions (duplicate, prefab, waypoints, colliders). */
void DrawInspectorSection( EditorState& s );

/** @brief Draws the bottom panel and acts on its asset picks and context actions. */
void DrawAssetsSection( EditorState& s );

/** @brief Draws the build output, animation graph, quest editor and clip set panels. */
void DrawDesignerPanels( EditorState& s );
