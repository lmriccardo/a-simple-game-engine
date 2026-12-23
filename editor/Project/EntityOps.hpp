#pragma once

#include <string>

#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/Strings.hpp>

#include "Panels/AssetBrowser.hpp"

/** @brief Moves a PathFollow entity onto its parent Path's start; a no-op without both. */
void SnapFollowerToPathStart( asge::ecs::Registry& inRegistry, asge::ecs::Entity inFollower ) noexcept;

/**
 * @brief Duplicates inSource and its children into the same parent, tagged with inScenePath.
 *
 * Returns Entity::Null() if the copy could not be created.
 */
asge::ecs::Entity DuplicateEntity(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSource, asge::str::String const& inScenePath ) noexcept;

/** @brief Tags inRoot and every entity under it with inScenePath's SceneId. */
void TagSceneSubtree(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inRoot, asge::str::String const& inScenePath ) noexcept;

/** @brief Gives inEntity the component matching an asset of inKind, pointed at inPath. */
void AttachAssetComponent(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity, AssetPickKind inKind, std::string const& inPath ) noexcept;
