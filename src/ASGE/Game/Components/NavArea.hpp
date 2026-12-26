#pragma once

#include <ASGE/Core/Spatial/NavGrid/NavGrid.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

namespace nav = spatial::navgrid;

/**
 * @brief Defines a NavArea component for a specific scene in which
 *        a navgrid must be created so that navigation system is enabled.
 */
struct NavArea
{
    // Serializable components
    math::Float2           m_Origin       { .0f, .0f }; // The origin world coordinates
    math::Size2            m_Shape        {  1u,  1u }; // The shape of the navgrid in cells
    float                  m_Resolution   {     1.0f }; // World units per cell
    nav::GridDirectionType m_Connectivity { nav::GridDirectionType::Way8 };
    std::size_t            m_LayerCount   {       1u }; // Obstacle layers, 1 to 32
    nav::Cost              m_BaseCost     {     1.0f }; // The base cost for each grid cell

    // Runtime attributes
    nav::NavGrid * m_Grid{ nullptr };
};

/** @brief Identifies which scene component is also a nav obstacle */
struct NavObstacle {};

inline nav::NavGridSpec const SpecFromArea( NavArea const& inArea ) noexcept
{
    return { inArea.m_Shape, inArea.m_Origin, inArea.m_Resolution, 
        inArea.m_Connectivity, inArea.m_LayerCount };
}

}

ASGE_REFLECT_ENUM( asge::spatial::navgrid::GridDirectionType,
    asge::reflection::Named( "Way4", T::Way4 ),
    asge::reflection::Named( "Way8", T::Way8 ) );

ASGE_REFLECT( asge::game::components::NavArea,
    &T::m_Origin,
    &T::m_Shape,
    &T::m_Resolution,
    &T::m_Connectivity,
    &T::m_LayerCount,
    &T::m_BaseCost );

namespace asge::game::scene
{

template<>
struct Serializer<components::NavObstacle>
{
    using T = components::NavObstacle;
    static constexpr str::StringView kTableName = "NavObstacle";

    static void ToToml( 
        T, formats::toml::TOMLTableView inTview, SaveContext const& ) noexcept
    { inTview.Table( str::String( kTableName ) ); }

    static T FromToml( 
        formats::toml::TOMLTableView, LoadContext const& ) noexcept 
    { return {}; }
};

}