#include "Panels/NavGridPreview.hpp"

#include <ASGE/Core/Search/AStarGraph.hpp>
#include <ASGE/Core/Spatial/NavGrid/NavGridGraph.hpp>
#include <ASGE/Game/Components/NavArea.hpp>
#include <ASGE/Game/Resources/NavState.hpp>
#include <ASGE/Game/Systems/NavigationSystem.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

using asge::game::components::NavArea;
namespace nav = asge::spatial::navgrid;
using asge::search::EAStarSearchResult;

namespace
{

// The points and agent of the path simulation
struct Simulation
{
    std::optional<nav::Cell> m_Start;           // First click
    std::optional<nav::Cell> m_Goal;            // Second click
    int                      m_Radius[2]{};     // Agent footprint, cells per side of the centre
    bool                     m_Active{ false }; // Simulation mode is on
    int                      m_Heuristic{ 0 };  // Index into the heuristic combo
    bool                     m_ShowExpanded{ false }; // Shade the cells searched
    std::vector<nav::NodeId> m_Expanded;        // Cells the last search expanded
    std::vector<nav::NodeId> m_Path;            // Last path found
};

char const* ResultText( EAStarSearchResult inResult ) noexcept
{
    switch ( inResult )
    {
        case EAStarSearchResult::Found:        return "Path found";
        case EAStarSearchResult::NotFound:     return "No path";
        case EAStarSearchResult::StartBlocked: return "Start is blocked for this agent";
        case EAStarSearchResult::GoalBlocked:  return "Goal is blocked for this agent";
        case EAStarSearchResult::OverBudget:   return "Over budget";
        case EAStarSearchResult::Cancelled:    return "Cancelled";
    }
    return "";
}

}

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

    static Simulation s_Sim;
    ImGui::Checkbox( "Simulate path", &s_Sim.m_Active );
    if ( s_Sim.m_Active )
    {
        ImGui::SameLine();
        ImGui::SetNextItemWidth( 120.0f );
        ImGui::SliderInt2( "Agent radius (cells)", s_Sim.m_Radius, 0, 8, "%d", ImGuiSliderFlags_AlwaysClamp );
        ImGui::SameLine();
        if ( ImGui::Button( "Clear" ) ) { s_Sim.m_Start.reset(); s_Sim.m_Goal.reset(); }
        ImGui::SetNextItemWidth( 120.0f );
        ImGui::Combo( "Heuristic", &s_Sim.m_Heuristic, "Octile\0Manhattan\0Chebyshev\0Euclidean\0" );
        ImGui::SameLine();
        ImGui::Checkbox( "Show expanded cells", &s_Sim.m_ShowExpanded );
    }

    // ponytail: searches every frame; cache on grid version and inputs if large grids lag
    std::optional<EAStarSearchResult> result;
    if ( s_Sim.m_Active && s_Sim.m_Start && s_Sim.m_Goal )
    {
        nav::NavGridGraph const graph( grid );
        asge::search::AStarGraph<nav::NavGridGraph> search( graph );
        auto const run = [&]<typename H>( H )
        {
            nav::NavGridQueryFilter<H> const filter( grid, { s_Sim.m_Radius[0], s_Sim.m_Radius[1], s_Mask } );
            return search.FindPath( graph.RefOf( *s_Sim.m_Start ), graph.RefOf( *s_Sim.m_Goal ), 0,
                filter, s_Sim.m_Path, s_Sim.m_ShowExpanded ? &s_Sim.m_Expanded : nullptr );
        };

        switch ( s_Sim.m_Heuristic )
        {
            case 1:  result = run( nav::Manhattan<nav::AxisType>{} ); break;
            case 2:  result = run( nav::Chebyshev<nav::AxisType>{} ); break;
            case 3:  result = run( nav::Euclidean<nav::AxisType>{} ); break;
            default: result = run( nav::Octile<nav::AxisType>{} ); break;
        }
    }

    if ( s_Sim.m_Active )
    {
        ImGui::TextUnformatted( result ? ResultText( *result )
            : s_Sim.m_Start ? "Click the goal" : "Click the start" );
        if ( result && s_Sim.m_ShowExpanded )
        {
            ImGui::SameLine();
            ImGui::Text( "(%zu cells expanded)", s_Sim.m_Expanded.size() );
        }
    }

    auto const shape = grid.Shape();
    int const width = static_cast<int>( shape.x() );
    int const height = static_cast<int>( shape.y() );

    ImVec2 const avail = ImGui::GetContentRegionAvail();
    float const size = std::max( std::min( avail.x / width, avail.y / height ), 1.0f );
    ImVec2 const origin = ImGui::GetCursorScreenPos();
    auto const corner = [&]( int x, int y ) { return ImVec2{ origin.x + x * size, origin.y + y * size }; };

    // A button, not a dummy, so clicking the grid does not drag the window
    if ( ImGui::InvisibleButton( "##grid", { width * size, height * size } ) && s_Sim.m_Active )
    {
        ImVec2 const mouse = ImGui::GetIO().MousePos;
        nav::Cell const cell{ static_cast<int>( ( mouse.x - origin.x ) / size ),
                              static_cast<int>( ( mouse.y - origin.y ) / size ) };
        if ( grid.InBounds( cell ) )
        {
            if ( !s_Sim.m_Start || s_Sim.m_Goal ) { s_Sim.m_Start = cell; s_Sim.m_Goal.reset(); }
            else s_Sim.m_Goal = cell;
        }
    }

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

    if ( s_Sim.m_Active )
    {
        auto const fill = [&]( nav::Cell const& c, ImU32 inColor )
        {
            int const x = static_cast<int>( c.x() ), y = static_cast<int>( c.y() );
            draw->AddRectFilled( corner( x, y ), corner( x + 1, y + 1 ), inColor );
        };

        // Under the path, so the path stays visible
        if ( result && s_Sim.m_ShowExpanded )
            for ( auto const n : s_Sim.m_Expanded ) fill( grid.CellOf( n ), IM_COL32( 150, 190, 240, 255 ) );

        if ( result == EAStarSearchResult::Found )
            for ( auto const n : s_Sim.m_Path ) fill( grid.CellOf( n ), IM_COL32( 70, 190, 90, 255 ) );

        // Start and goal in yellow, outlined with the agent's footprint
        for ( auto const& point : { s_Sim.m_Start, s_Sim.m_Goal } )
        {
            if ( !point || !grid.InBounds( *point ) ) continue;
            fill( *point, IM_COL32( 240, 200, 40, 255 ) );
            int const x = static_cast<int>( point->x() ), y = static_cast<int>( point->y() );
            draw->AddRect(
                corner( x - s_Sim.m_Radius[0], y - s_Sim.m_Radius[1] ),
                corner( x + s_Sim.m_Radius[0] + 1, y + s_Sim.m_Radius[1] + 1 ),
                IM_COL32( 240, 200, 40, 255 ), 0.0f, 0, 2.0f );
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

    ImGui::End();
}
