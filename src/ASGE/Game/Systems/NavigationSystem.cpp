#include "NavigationSystem.hpp"

#include <algorithm>
#include <functional>
#include <type_traits>

#include <ASGE/Game/Resources/NavState.hpp>
#include <ASGE/Game/Components/NavArea.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Core/Spatial/NavGrid/NavBake.hpp>
#include <ASGE/Core/Math/Geometry/Circle.hpp>
#include <ASGE/Core/Math/Geometry/Collision.hpp>

#include "PhysicsSystem.hpp"

namespace cc  = asge::game::components;
namespace rr  = asge::game::resources;
namespace nav = asge::spatial::navgrid;

namespace
{

nav::Obstacle ToWorldObstacle( cc::Transform const& inT, cc::Collider const& inC )
{
    auto const bounds = asge::game::systems::WorldBounds( inT, inC );
    if ( auto const* rect = std::get_if<asge::math::Rect>( &bounds ) )
        return {*rect, inC.m_Layer};
    else
    {
        auto const& circle = std::get<asge::math::Circle>( bounds );
        auto const bb = asge::math::BoundingRect( circle );
        return {bb, inC.m_Layer};
    }
}

rr::NavigationState::ObstacleMap CollectAllObstacles( asge::ecs::Registry const& inRegistry )
{
    rr::NavigationState::ObstacleMap result;

    for ( auto [e, t, c, tag] : 
        inRegistry.View<cc::Transform, cc::Collider, cc::NavObstacle>() )
    {
        auto obstacle = ToWorldObstacle( t.get(), c.get() );
        result.Insert( e, obstacle );
    }

    return result;
}

void MarkDirtyRegion( nav::Obstacle const& inObstacle, std::vector<asge::math::Rect>& outRegions )
{
    // If there is at least one region that overlaps with the
    // current new obstacle, we update that regione otherwise
    // we add it to the output vector.
    for ( auto& r : outRegions )
    {
        if ( asge::math::AabbOverlap( r, inObstacle.m_Rect ) )
        {
            r = asge::math::Merge( r, inObstacle.m_Rect );
            return;
        }
    }

    outRegions.push_back( inObstacle.m_Rect );
}

void CollectDirtyRegions(   asge::ecs::Registry const& inRegistry, 
                            rr::NavigationState::ObstacleMap& ioMap,
                            std::vector<asge::math::Rect>& outRegions )
{
    // In this first for loop the goal is to collect all obstacles from
    // the ECS registry, update the existing ones on the obstacle map
    // and add new ones. A second objective is to compute all the dirty
    // regions of the map.
    for ( auto [e, t, c, tag] : 
        inRegistry.View<cc::Transform, cc::Collider, cc::NavObstacle>() )
    {
        auto obstacle = ToWorldObstacle( t.get(), c.get() );
        auto* old = ioMap.Find( e );
        if ( old && *old == obstacle ) continue;

        if ( old )
        {
            // This is reached when the obstacle has a different
            // position/layer with respect to the cached one. In this
            // case we need both to mark where it was and where it
            // is now.
            MarkDirtyRegion( *old, outRegions );
            *old = obstacle;
        }
        else ioMap.Insert( e, obstacle );
        MarkDirtyRegion( obstacle, outRegions );
    }

    // This second loop handles removed obstacles
    for ( auto it = ioMap.begin(); it != ioMap.end(); )
    {
        auto [e, obstacle] = *it;
        if (    inRegistry.HasComponent<cc::Transform>( e ) 
            &&  inRegistry.HasComponent<cc::Collider>( e )
            &&  inRegistry.HasComponent<cc::NavObstacle>( e )
            && !inRegistry.IsDisabled( e ) )
        {
            ++it;
            continue;
        }

        MarkDirtyRegion( obstacle, outRegions );
        it = ioMap.Erase( it );
    }
}

}

void asge::game::systems::NavBakeSystem(ecs::Registry &ioRegistry)
{
    auto view = ioRegistry.View<cc::NavArea>();
    auto viewIt = std::begin( view );

    // I need to get the resource first and check if it is set or not
    auto navResource = ioRegistry.GetResource<rr::NavigationState>();
    bool const newResource = !static_cast<bool>( navResource );
    rr::NavigationState* navState = ( newResource ) ? nullptr : &navResource.Value().get();

    // If there is none holding that navigation system
    // I need to reset the navigation grid and return since there
    // nothing to bake. No NavArea component, no navigation grid
    if ( viewIt == view.end() )
    {
        if ( navState != nullptr ) navState->Reset();
        return;
    }

    // If the navigation state does not exists, we need to create it.
    // Once create ( or not ), we need to create the grid
    auto& area = std::get<1>( *viewIt ).get();
    nav::NavGridSpec spec = cc::SpecFromArea( area );

    if ( !navState ) navState = &ioRegistry.SetResource( rr::NavigationState{} );
    if ( navState->m_Grid == nullptr || navState->m_Grid->Spec() != spec
        || navState->m_BaseCost != area.m_BaseCost )
    {
        navState->Reset( true );
        navState->m_Grid = std::make_unique<nav::NavGrid>( spec );
        navState->m_BaseCost = area.m_BaseCost;
    }
    area.m_Grid = navState->m_Grid.get();

    // Now we have all setted up therefore we need to bake the grid
    if ( !navState->m_FullBaked )
    {
        // This is the case in which I need to bake the entire grid
        auto obstacles = CollectAllObstacles( ioRegistry );
        nav::BakeAll( *navState->m_Grid, obstacles.Values(), area.m_BaseCost );
        navState->m_Obstacles = std::move(obstacles);
        navState->m_FullBaked = true;
    }
    else
    {
        // Rebake based on dirty regions of the map. First we need to clear
        // the previously computed dirty regions
        navState->m_DirtyRegions.clear();
        CollectDirtyRegions( ioRegistry, navState->m_Obstacles, navState->m_DirtyRegions );

        if ( !navState->Dirty() ) return;
        
        for ( auto const& r : navState->m_DirtyRegions )
        {
            nav::Rebake( *navState->m_Grid, r, navState->m_Obstacles.Values(), false );
        }

        navState->m_Grid->RebuildIndex();
    }

    ++navState->m_Version;
}