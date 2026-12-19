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
    math::Float2      m_Origin       { .0f, .0f }; // The Y origin position in world coordinates
    float             m_Resolution   {     1.0f }; // Whatever resolution means
    GridDirectionType m_Connectivity { GridDirectionType::Way8 };

    inline bool operator==( NavGridSpec const& inOther ) const noexcept
    {
        return m_Shape == inOther.m_Shape && m_Origin == inOther.m_Origin 
            && m_Resolution == inOther.m_Resolution
            && m_Connectivity == inOther.m_Connectivity;
    }

    inline bool operator!=( NavGridSpec const& inOther ) const noexcept
    { return !operator==(inOther); }
};

}