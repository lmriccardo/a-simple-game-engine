#pragma once

#include <ASGE/Game/Components/Collider.hpp>

#include <array>
#include <string>

/** @brief A project's collision layer names: slot i names bit i, empty means unnamed. */
using CollisionLayerNames = std::array<std::string, 32>;

/** @brief The names of a project that has none saved: "Default" on bit 0. */
inline CollisionLayerNames DefaultCollisionLayers() { return { "Default" }; }

/**
 * @brief Draws a dropdown editing ioMask's bits by name.
 *
 * Returns true if ioMask changed. inMulti allows several layers and adds "All"
 * and "None" entries; otherwise picking a layer replaces the value.
 */
bool DrawCollisionLayerCombo(
    char const* inLabel, asge::game::components::CollisionLayer& ioMask,
    CollisionLayerNames const& inNames, bool inMulti ) noexcept;

/**
 * @brief Draws the popup naming one new layer; inOpen opens it.
 *
 * Call every frame at the same ImGui ID level. Returns true once a layer is added.
 */
bool DrawAddCollisionLayer( CollisionLayerNames& ioNames, bool inOpen ) noexcept;

/**
 * @brief Draws the modal renaming and removing layers; inOpen opens it.
 *
 * Call every frame at the same ImGui ID level. Returns true once changes are saved.
 */
bool DrawManageCollisionLayers( CollisionLayerNames& ioNames, bool inOpen ) noexcept;
