#include "Panels/NavGridPreview.hpp"

#include <ASGE/Game/Components/NavArea.hpp>
#include <ASGE/Game/Resources/NavState.hpp>
#include <ASGE/Game/Systems/NavigationSystem.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

using asge::game::components::NavArea;

bool SyncNavLayerCount( asge::ecs::Registry& ioRegistry, CollisionLayerNames const& inNames ) noexcept
{
    // Layers are bits, so the grid needs every slot up to the last named one
    std::size_t count = 1;
    for ( std::size_t i = 0; i < inNames.size(); ++i )
        if ( !inNames[i].empty() ) count = i + 1;

    bool changed = false;
    for ( auto [e, area] : ioRegistry.View<NavArea>().IncludeDisabled() )
    {
        if ( area.get().m_LayerCount == count ) continue;
        area.get().m_LayerCount = count;
        changed = true;
    }
    return changed;
}

unsigned NavCells( float inLength, float inCellSize ) noexcept
{
    return static_cast<unsigned>( std::clamp( std::ceil( inLength / std::max( inCellSize, 1.0f ) ), 1.0f, 512.0f ) );
}

void FitNavArea(
    asge::ecs::Registry& ioRegistry, asge::ecs::Entity inEntity, asge::math::Float2 inSize,
    float inCellSize ) noexcept
{
    auto area = ioRegistry.GetComponent<NavArea>( inEntity );
    if ( !area ) return;

    float const cell = std::max( inCellSize, 1.0f );
    area.Value().get().m_Resolution = cell;
    area.Value().get().m_Shape = { NavCells( inSize.x(), cell ), NavCells( inSize.y(), cell ) };
}

void DrawNavGridPreview(
    bool& ioOpen, asge::ecs::Registry& ioRegistry, CollisionLayerNames const& inNames ) noexcept
{
    ImGui::SetNextWindowSize( { 640.0f, 480.0f }, ImGuiCond_FirstUseEver );
    if ( !ImGui::Begin( "NavGrid Preview", &ioOpen ) )
    {
        ImGui::End();
        return;
    }

    // The same system the game runs, so the preview follows every edit
    asge::game::systems::NavBakeSystem( ioRegistry );

    auto const state = ioRegistry.GetResource<asge::game::resources::NavigationState>();
    if ( !state || !state.Value().get().m_Grid )
    {
        ImGui::TextWrapped( "Add a NavArea component to an entity to bake a grid. "
            "Entities with a NavObstacle, a Collider and a Transform block it." );
        ImGui::End();
        return;
    }
    auto const& grid = *state.Value().get().m_Grid;

    static std::uint32_t s_Mask = ~0u;
    for ( std::size_t i = 0; i < grid.Spec().m_LayerCount; ++i )
    {
        std::string const label = inNames[i].empty() ? "Layer " + std::to_string( i + 1 ) : inNames[i];
        bool on = ( s_Mask & ( 1u << i ) ) != 0u;
        ImGui::PushID( static_cast<int>( i ) );
        if ( i > 0 ) ImGui::SameLine();
        if ( ImGui::Checkbox( label.c_str(), &on ) ) s_Mask ^= 1u << i;
        ImGui::PopID();
    }

    auto const shape = grid.Shape();
    int const width = static_cast<int>( shape.x() );
    int const height = static_cast<int>( shape.y() );

    ImVec2 const avail = ImGui::GetContentRegionAvail();
    float const size = std::max( std::min( avail.x / width, avail.y / height ), 1.0f );
    ImVec2 const origin = ImGui::GetCursorScreenPos();
    auto const corner = [&]( int x, int y ) { return ImVec2{ origin.x + x * size, origin.y + y * size }; };

    ImDrawList* const draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled( origin, corner( width, height ), IM_COL32_WHITE );

    // One rectangle per run of blocked cells keeps large grids cheap
    for ( int y = 0; y < height; ++y )
    {
        int start = -1;
        for ( int x = 0; x <= width; ++x )
        {
            bool const blocked = x < width && !grid.Walkable( { x, y }, s_Mask );
            if ( blocked && start < 0 ) start = x;
            if ( !blocked && start >= 0 )
            {
                draw->AddRectFilled( corner( start, y ), corner( x, y + 1 ), IM_COL32_BLACK );
                start = -1;
            }
        }
    }

    if ( size >= 6.0f )
    {
        ImU32 const line = IM_COL32( 128, 128, 128, 255 );
        for ( int x = 0; x <= width; ++x ) draw->AddLine( corner( x, 0 ), corner( x, height ), line );
        for ( int y = 0; y <= height; ++y ) draw->AddLine( corner( 0, y ), corner( width, y ), line );
    }

    // Costs only once the cells are large enough to hold the text
    if ( size >= 28.0f )
    {
        for ( int y = 0; y < height; ++y )
        {
            for ( int x = 0; x < width; ++x )
            {
                bool const walkable = grid.Walkable( { x, y }, s_Mask );
                char text[16];
                std::snprintf( text, sizeof( text ), "%g", walkable ? grid.CostAt( { x, y } ) : 0.0f );
                ImVec2 const extent = ImGui::CalcTextSize( text );
                ImVec2 const at = corner( x, y );
                draw->AddText( { at.x + ( size - extent.x ) * 0.5f, at.y + ( size - extent.y ) * 0.5f },
                    walkable ? IM_COL32_BLACK : IM_COL32_WHITE, text );
            }
        }
    }

    ImGui::Dummy( { width * size, height * size } );
    ImGui::End();
}
