#include "Panels/BottomPanel.hpp"
#include "Panels/ConsolePanel.hpp"
#include "Panels/VfsPanel.hpp"

#include <imgui.h>

#include <algorithm>

namespace
{
constexpr float kSplitterWidth = 6.0f;
constexpr float kMinColumnWidth = 120.0f;
constexpr float kMinHeight = 80.0f;
constexpr float kReservedAbove = 60.0f; // menu bar and a little room above the panel, never covered by it

BottomPanelLayout g_Layout;     // height, minimized state and column widths, saved in asge.prefs
bool g_ForceHeight = false;    // set on restore/SetBottomPanelLayout: the window's own size must be overridden once
AssetExplorerState g_Explorer; // selected mountpoint and open folder, shared by the mounts and asset columns

// A thin vertical grip between two columns: dragging it changes ioWidth
// (the column to its left) within [kMinColumnWidth, inMaxWidth].
void Splitter( char const* inId, float& ioWidth, float inHeight, float inMaxWidth ) noexcept
{
    ImGui::SameLine( 0.0f, 0.0f );
    ImGui::InvisibleButton( inId, ImVec2( kSplitterWidth, inHeight ) );
    bool const active = ImGui::IsItemActive();
    if ( ImGui::IsItemHovered() || active ) ImGui::SetMouseCursor( ImGuiMouseCursor_ResizeEW );
    if ( active ) ioWidth += ImGui::GetIO().MouseDelta.x;
    ioWidth = std::clamp( ioWidth, kMinColumnWidth, std::max( kMinColumnWidth, inMaxWidth ) );

    ImVec2 const lo = ImGui::GetItemRectMin();
    ImVec2 const hi = ImGui::GetItemRectMax();
    float const x = ( lo.x + hi.x ) * 0.5f;
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2( x, lo.y ), ImVec2( x, hi.y ),
        ImGui::GetColorU32( active ? ImGuiCol_SeparatorActive : ImGuiCol_Separator ) );
    ImGui::SameLine( 0.0f, 0.0f );
}
}

BottomPanelLayout const& GetBottomPanelLayout() noexcept
{
    return g_Layout;
}

void SetBottomPanelLayout( BottomPanelLayout const& inLayout ) noexcept
{
    g_Layout = inLayout;
    g_ForceHeight = true;
}

float BottomPanelHeight() noexcept
{
    return g_Layout.m_Minimized ? ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 2.0f : g_Layout.m_Height;
}

AssetBrowserResult DrawBottomPanel(
    asge::ecs::Registry& inRegistry, asge::filesystem::VirtualFileSystem& inVfs,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer,
    SDL_Window* inWindow, bool inHasProject, AssetPick const& inSelectedAsset ) noexcept
{
    ImGuiIO const& io = ImGui::GetIO();
    ImGuiStyle const& style = ImGui::GetStyle();
    float const width = io.DisplaySize.x;

    // Minimized: just the header row. Otherwise g_Layout.m_Height, which the user can
    // drag (the width stays locked to the window's, so only the top edge moves).
    float const minimizedHeight = ImGui::GetFrameHeight() + style.WindowPadding.y * 2.0f;
    // Anchored by the bottom-left corner so the top edge stays draggable (ImGui disables the anchored edges)
    ImGui::SetNextWindowPos( ImVec2( 0.0f, io.DisplaySize.y ), ImGuiCond_Always, ImVec2( 0.0f, 1.0f ) );
    if ( g_Layout.m_Minimized )
    {
        ImGui::SetNextWindowSize( ImVec2( width, minimizedHeight ), ImGuiCond_Always );
    }
    else
    {
        ImGui::SetNextWindowSize( ImVec2( width, g_Layout.m_Height ), g_ForceHeight ? ImGuiCond_Always : ImGuiCond_FirstUseEver );
        g_ForceHeight = false;
        ImGui::SetNextWindowSizeConstraints(
            ImVec2( width, kMinHeight ), ImVec2( width, std::max( kMinHeight, io.DisplaySize.y - kReservedAbove ) ) );
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove
        | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    if ( g_Layout.m_Minimized ) flags |= ImGuiWindowFlags_NoResize;

    AssetBrowserResult result;
    ImGui::Begin( "Bottom Panel", nullptr, flags );

    if ( ImGui::ArrowButton( "##minimize", g_Layout.m_Minimized ? ImGuiDir_Up : ImGuiDir_Down ) )
    {
        g_Layout.m_Minimized = !g_Layout.m_Minimized;
        g_ForceHeight = !g_Layout.m_Minimized;
    }
    if ( ImGui::IsItemHovered() ) ImGui::SetTooltip( g_Layout.m_Minimized ? "Restore the bottom panel" : "Minimize the bottom panel" );
    ImGui::SameLine();
    ImGui::TextUnformatted( "Assets & Log" );

    if ( !g_Layout.m_Minimized )
    {
        // Picks up this frame's drag-resize (if any) for next frame's anchor.
        // Not read while minimized, or the header-only height would stick.
        if ( !g_ForceHeight ) g_Layout.m_Height = ImGui::GetWindowSize().y; // not on the restore frame: the window still has its minimized size

        ImGui::Separator();
        float const columnsHeight = std::max( 1.0f, ImGui::GetContentRegionAvail().y );
        float const available = ImGui::GetContentRegionAvail().x - 2.0f * kSplitterWidth;

        // Leave the Log at least a minimum-width column when the window is narrow.
        g_Layout.m_MountsWidth = std::clamp( g_Layout.m_MountsWidth, kMinColumnWidth, std::max( kMinColumnWidth, available - 2.0f * kMinColumnWidth ) );
        g_Layout.m_AssetsWidth = std::clamp( g_Layout.m_AssetsWidth, kMinColumnWidth, std::max( kMinColumnWidth, available - g_Layout.m_MountsWidth - kMinColumnWidth ) );
        float const logWidth = std::max( 1.0f, available - g_Layout.m_MountsWidth - g_Layout.m_AssetsWidth );

        if ( ImGui::BeginChild( "##mounts", ImVec2( g_Layout.m_MountsWidth, columnsHeight ), ImGuiChildFlags_Borders ) )
        {
            DrawMountList( inVfs, inRegistry, inAssets, inRenderer, inWindow, inHasProject, g_Explorer );
        }
        ImGui::EndChild();

        Splitter( "##splitMounts", g_Layout.m_MountsWidth, columnsHeight, available - g_Layout.m_AssetsWidth - kMinColumnWidth );

        if ( ImGui::BeginChild( "##assets", ImVec2( g_Layout.m_AssetsWidth, columnsHeight ), ImGuiChildFlags_Borders ) )
        {
            result = DrawAssetExplorer(
                inRegistry, inVfs, inAssets, inRenderer, inWindow, inHasProject, g_Explorer, inSelectedAsset );
        }
        ImGui::EndChild();

        Splitter( "##splitAssets", g_Layout.m_AssetsWidth, columnsHeight, available - g_Layout.m_MountsWidth - kMinColumnWidth );

        if ( ImGui::BeginChild( "##log", ImVec2( logWidth, columnsHeight ), ImGuiChildFlags_Borders ) )
        {
            DrawConsoleContents( inWindow );
        }
        ImGui::EndChild();
    }

    ImGui::End();
    return result;
}
