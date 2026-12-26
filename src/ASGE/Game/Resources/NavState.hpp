#pragma once

#include <memory>

#include <ASGE/Core/Spatial/NavGrid/NavGrid.hpp>
#include <ASGE/Core/IndexedMap.hpp>

namespace asge::game::resources
{

namespace nav = spatial::navgrid;

struct NavigationState
{
    using ObstacleMap = IndexedMap<ecs::Entity, nav::Obstacle>;

    std::unique_ptr<nav::NavGrid>   m_Grid          { nullptr };  // The actual grid
    ObstacleMap                     m_Obstacles     {};           // The obstacles memory for rebaking
    std::vector<asge::math::Rect>   m_DirtyRegions  {};           // Dirty regions to rebake
    std::int32_t                    m_Version       {-1};         // Current version of the grid

    /** @brief Resets the entire state */
    inline void Reset() noexcept
    {
        m_Grid.reset();
        m_Obstacles.Clear();
        m_DirtyRegions.clear();
        m_Version = -1;
    }

    bool Dirty() const noexcept { return !m_DirtyRegions.empty(); }
};

}