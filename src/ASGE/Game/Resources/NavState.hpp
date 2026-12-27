#pragma once

#include <memory>

#include <ASGE/Core/Spatial/NavGrid/NavGrid.hpp>
#include <ASGE/Core/Containers/IndexedMap.hpp>

namespace asge::game::resources
{

namespace nav = spatial::navgrid;

struct NavigationState
{
    using ObstacleMap = containers::IndexedMap<ecs::Entity, nav::Obstacle>;

    std::unique_ptr<nav::NavGrid>   m_Grid          { nullptr };  // The actual grid
    ObstacleMap                     m_Obstacles     {};           // The obstacles memory for rebaking
    std::vector<asge::math::Rect>   m_DirtyRegions  {};           // Dirty regions to rebake
    std::int32_t                    m_Version       {-1};         // Current version of the grid
    bool                            m_FullBaked     {false};      // If the grid has been full baked once
    nav::Cost                       m_BaseCost      {1.0f};       // Cost the grid was baked with

    /** @brief Resets the entire state */
    inline void Reset( bool inKeepVersion = false ) noexcept
    {
        m_Grid.reset();
        m_Obstacles.Clear();
        m_DirtyRegions.clear();
        m_FullBaked = false;
        if (!inKeepVersion) m_Version = -1;
    }

    bool Dirty() const noexcept { return !m_DirtyRegions.empty(); }
};

}