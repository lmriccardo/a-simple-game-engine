#pragma once

#include <cstddef>

#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>

namespace asge::spatial::navgrid
{

enum class GridDirectionType { Way4, Way8 };

/** @brief Specs for a navgrid */
struct NavGridSpec
{
    math::Size2       m_Shape        {  0,   0  }; // The shape of the grid
    math::Float2      m_Origin       { .0f, .0f }; // World position of the grid's first corner
    float             m_Resolution   {     1.0f }; // World units per cell
    GridDirectionType m_Connectivity { GridDirectionType::Way8 };
    std::size_t       m_LayerCount   {       1u }; // Obstacle layers, 1 to 32

    inline bool operator==( NavGridSpec const& inOther ) const noexcept
    {
        return m_Shape == inOther.m_Shape && m_Origin == inOther.m_Origin 
            && m_Resolution == inOther.m_Resolution
            && m_Connectivity == inOther.m_Connectivity
            && m_LayerCount == inOther.m_LayerCount;
    }

    inline bool operator!=( NavGridSpec const& inOther ) const noexcept
    { return !operator==(inOther); }
};

}