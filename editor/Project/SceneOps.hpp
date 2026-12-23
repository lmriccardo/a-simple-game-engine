#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/Errors.hpp>
#include <ASGE/Game/Assets/AssetManager.hpp>
#include <ASGE/Game/Scene/SceneManager.hpp>
#include <ASGE/Video/Graphics/Renderer.hpp>

#include "Panels/Inspector.hpp"
#include "Project/ProjectManager.hpp"

/** @brief Marks the active scene unsaved; a no-op without a project or active scene. */
void MarkActiveSceneDirty( std::optional<Project>& inProject ) noexcept;

/** @brief Saves the active scene together with its entity groups; every scene save goes through here. */
asge::BoolResult SaveSceneWithGroups(
    asge::game::scene::SceneManager& inSceneManager, std::filesystem::path const& inPath ) noexcept;

/** @brief Renames the active scene, carrying its groups over to the new identity. */
void RenameActiveSceneWithGroups(
    asge::game::scene::SceneManager& inSceneManager, std::string const& inNewPath ) noexcept;

/** @brief Loads inScene read-only next to the active scene; false (logged) on failure. */
bool LoadAdditiveScene(
    ProjectScene const& inScene, asge::game::scene::SceneManager& inSceneManager,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer ) noexcept;

/** @brief Previews the layers the active screen shows; does nothing for a non-screen scene. */
void LoadActiveScreenLayers(
    Project& ioProject, asge::game::scene::SceneManager& inSceneManager,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer ) noexcept;

/** @brief Destroys every live layer preview; the screens' attached layers are untouched. */
void UnloadAdditiveScenes( Project& ioProject, asge::game::scene::SceneManager& inSceneManager ) noexcept;

/** @brief Index of the first scene a project can start on (first screen, else first scene); -1 if none. */
int FirstPrimaryScene( Project const& inProject ) noexcept;

/** @brief Each live additive scene's entities with its display name. */
std::vector<AdditiveSceneEntities> CollectAdditiveEntities(
    asge::game::scene::SceneManager const& inSceneManager, Project const* inProject ) noexcept;

/**
 * @brief Makes inProject's scene at inNewIndex the active one, saving the outgoing scene first if dirty.
 *
 * Clears the selection. A scene that fails to load leaves the active scene unchanged.
 */
void SwitchToScene(
    Project& inOutProject, int inNewIndex,
    asge::game::scene::SceneManager& inSceneManager, asge::game::asset::AssetManager& inAssets,
    asge::video::IRenderer& inRenderer, asge::ecs::Entity& ioSelected ) noexcept;

/**
 * @brief Adds an empty scene named inName beside the project file and makes it active.
 *
 * Saves the outgoing scene first if dirty. Returns false (logged) if the new scene's file could not be
 * written; the project still lists it.
 */
bool CreateSceneInProject(
    Project& inOutProject, std::string const& inName,
    asge::game::scene::SceneManager& inSceneManager, SceneKind inKind = SceneKind::Screen ) noexcept;
