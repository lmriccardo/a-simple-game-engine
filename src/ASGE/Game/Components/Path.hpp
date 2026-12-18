#pragma once

#include <ASGE/Core/Math/Interpolation/CatmullRomSpline.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief A route that child entities carrying a PathFollow walk along.
 *
 * Waypoints are local to this entity's Transform, so moving, rotating or
 * scaling the route entity moves the whole path. asset::Resolver<Path>
 * builds m_Path from m_Waypoints once, same deferred-resolve shape as
 * Sprite::m_Texture; call RebuildPath after mutating the waypoints later.
 */
struct Path
{
    // Serializable values
    std::vector<math::Float2> m_Waypoints  {};        // Control points the path passes through, in order, local to this entity
    std::size_t               m_Resolution { 32 };    // Arc-length samples per segment, passed to CatmullRomSpline
    bool                      m_Loop       { false }; // Whether a follower reaching the end wraps to the start instead of stopping
    bool                      m_Linear     { false }; // Straight segments with sharp corners instead of a Catmull-Rom curve (m_Resolution then unused)

    // Runtime values only
    math::CatmullRomSpline m_Path; // Built from m_Waypoints by asset::Resolver<Path>; no segments until then
};

/**
 * @brief Rebuilds inPath.m_Path from its current m_Waypoints/m_Resolution/m_Linear.
 *
 * Call it after mutating either field, since the resolver only builds the
 * spline once.
 */
void RebuildPath( Path& inPath ) noexcept;

}

// m_Path is runtime state, built by asset::Resolver<Path>.
ASGE_REFLECT( asge::game::components::Path,
    asge::reflection::Field<&T::m_Waypoints>( asge::game::scene::Key{ "m_Waypoint" } ), // m_WaypointX and m_WaypointY
    &T::m_Resolution, &T::m_Loop, &T::m_Linear );
