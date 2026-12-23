#include "Viewport/Picking.hpp"

#include <algorithm>
#include <cmath>

#include <ASGE/Game/Systems/RenderSystem.hpp>

#include "Viewport/ViewportOverlay.hpp"

using asge::game::components::Transform;

asge::ecs::Entity PickEntityAt(
    asge::ecs::Registry& inRegistry, asge::math::Float2 inWorldPos,
    std::vector<AdditiveSceneEntities> const& inAdditive ) noexcept
{
    auto picked = asge::ecs::Entity::Null();
    for ( auto entity : inRegistry.AllEntities() )
    {
        // Additive scenes are read-only context -- never pickable.
        if ( std::ranges::any_of( inAdditive, [&]( AdditiveSceneEntities const& inScene )
             { return std::ranges::find( inScene.m_Entities, entity ) != inScene.m_Entities.end(); } ) ) continue;
        auto transformResult = inRegistry.GetComponent<Transform>( entity );
        if ( !transformResult ) continue;

        auto const hitRect = GetEntityWorldBounds( inRegistry, entity, transformResult.Value().get() );
        bool const hit = inWorldPos.x() >= hitRect.m_X && inWorldPos.x() <= hitRect.m_X + hitRect.m_Width
                       && inWorldPos.y() >= hitRect.m_Y && inWorldPos.y() <= hitRect.m_Y + hitRect.m_Height;
        if ( !hit ) continue;

        if ( picked == asge::ecs::Entity::Null() || asge::game::systems::IsDrawnAbove( inRegistry, entity, picked ) )
        {
            picked = entity;
        }
    }
    return picked;
}

int PickWaypointAt(
    asge::video::IRenderer const& inRenderer, Transform const& inRoute,
    std::vector<asge::math::Float2> const& inWaypoints, asge::math::Float2 inScreenPos ) noexcept
{
    constexpr float kPickRadius = 10.0f;
    auto const& camera = inRenderer.GetCamera();
    auto const& viewport = inRenderer.GetViewport();

    int closest = -1;
    float closestDistSq = kPickRadius * kPickRadius;
    for ( std::size_t i = 0; i < inWaypoints.size(); ++i )
    {
        auto const screen = asge::video::WorldToScreen( camera, viewport, PathLocalToWorld( inRoute, inWaypoints[i] ) );
        float const dx = screen.x() - inScreenPos.x();
        float const dy = screen.y() - inScreenPos.y();
        float const distSq = dx * dx + dy * dy;
        if ( distSq <= closestDistSq )
        {
            closest = static_cast<int>( i );
            closestDistSq = distSq;
        }
    }
    return closest;
}

asge::math::Float2 SnapWaypointWorld(
    asge::math::Float2 inWorld, std::optional<asge::math::Float2> inPreviousWorld,
    bool inShift, bool inSnapToGrid, float inGridSpacing ) noexcept
{
    if ( inSnapToGrid && inGridSpacing > 0.0f )
    {
        inWorld = { std::round( inWorld.x() / inGridSpacing ) * inGridSpacing,
                    std::round( inWorld.y() / inGridSpacing ) * inGridSpacing };
    }
    if ( inShift && inPreviousWorld )
    {
        float const dx = std::abs( inWorld.x() - inPreviousWorld->x() );
        float const dy = std::abs( inWorld.y() - inPreviousWorld->y() );
        if ( dx <= dy ) inWorld.x() = inPreviousWorld->x(); // closer to the previous X: keep that X
        else            inWorld.y() = inPreviousWorld->y();
    }
    return inWorld;
}
