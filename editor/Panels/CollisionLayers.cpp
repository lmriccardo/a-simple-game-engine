#include "Panels/CollisionLayers.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cstdint>

bool DrawCollisionLayerCombo(
    char const* inLabel, asge::game::components::CollisionLayer& ioMask,
    CollisionLayerNames const& inNames, bool inMulti ) noexcept
{
    std::uint32_t const before = ioMask;

    std::string preview;
    if ( ioMask == 0u ) preview = "None";
    else if ( ioMask == ~0u ) preview = "Everything";
    else
    {
        for ( std::size_t i = 0; i < inNames.size(); ++i )
        {
            if ( !( ioMask & ( 1u << i ) ) ) continue;
            if ( !preview.empty() ) preview += ", ";
            preview += inNames[i].empty() ? "Layer " + std::to_string( i + 1 ) : inNames[i];
        }
    }

    if ( ImGui::BeginCombo( inLabel, preview.c_str() ) )
    {
        if ( inMulti )
        {
            if ( ImGui::SmallButton( "All" ) ) ioMask = ~0u;
            ImGui::SameLine();
            if ( ImGui::SmallButton( "None" ) ) ioMask = 0u;
            ImGui::Separator();
        }
        for ( std::size_t i = 0; i < inNames.size(); ++i )
        {
            std::uint32_t const bit = 1u << i;
            // Unnamed bits are listed only while set, so existing values can be seen and cleared.
            if ( inNames[i].empty() && !( ioMask & bit ) ) continue;

            ImGui::PushID( static_cast<int>( i ) );
            std::string const label = inNames[i].empty() ? "Layer " + std::to_string( i + 1 ) : inNames[i];
            bool selected = ( ioMask & bit ) != 0u;
            if ( inMulti )
            {
                if ( ImGui::Checkbox( label.c_str(), &selected ) ) ioMask ^= bit;
            }
            else if ( ImGui::Selectable( label.c_str(), selected ) ) ioMask = bit;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    return ioMask != before;
}

bool DrawAddCollisionLayer( CollisionLayerNames& ioNames, bool inOpen ) noexcept
{
    static std::string s_Name;
    if ( inOpen )
    {
        s_Name.clear();
        ImGui::OpenPopup( "New Collision Layer" );
    }
    if ( !ImGui::BeginPopup( "New Collision Layer" ) ) return false;

    if ( ImGui::IsWindowAppearing() ) ImGui::SetKeyboardFocusHere();
    bool const entered = ImGui::InputText( "Name", &s_Name, ImGuiInputTextFlags_EnterReturnsTrue );

    auto const freeSlot = std::find( ioNames.begin(), ioNames.end(), std::string{} );
    bool const taken = std::find( ioNames.begin(), ioNames.end(), s_Name ) != ioNames.end();
    bool const valid = !s_Name.empty() && !taken && freeSlot != ioNames.end();
    if ( freeSlot == ioNames.end() ) ImGui::TextDisabled( "All 32 layers are in use" );
    else if ( taken && !s_Name.empty() ) ImGui::TextDisabled( "Name already used" );

    if ( !valid ) ImGui::BeginDisabled();
    bool const added = ( ImGui::Button( "Add" ) || entered ) && valid;
    if ( !valid ) ImGui::EndDisabled();

    if ( added )
    {
        *freeSlot = s_Name;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return added;
}

bool DrawManageCollisionLayers( CollisionLayerNames& ioNames, bool inOpen ) noexcept
{
    static CollisionLayerNames s_Draft;
    static std::uint32_t       s_Rows = 0u; // slots listed in the modal

    if ( inOpen )
    {
        s_Draft = ioNames;
        s_Rows = 0u;
        for ( std::size_t i = 0; i < s_Draft.size(); ++i )
        {
            if ( !s_Draft[i].empty() ) s_Rows |= 1u << i;
        }
        ImGui::OpenPopup( "Collision Layers" );
    }
    if ( !ImGui::BeginPopupModal( "Collision Layers", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) ) return false;

    bool duplicate = false;
    for ( std::size_t i = 0; i < s_Draft.size(); ++i )
    {
        if ( !( s_Rows & ( 1u << i ) ) ) continue;

        ImGui::PushID( static_cast<int>( i ) );
        ImGui::AlignTextToFramePadding();
        ImGui::Text( "%2d", static_cast<int>( i + 1 ) );
        ImGui::SameLine();
        ImGui::InputText( "##name", &s_Draft[i] );
        ImGui::SameLine();
        if ( ImGui::SmallButton( "x" ) )
        {
            s_Draft[i].clear();
            s_Rows &= ~( 1u << i );
        }
        ImGui::PopID();

        duplicate |= !s_Draft[i].empty() && std::count( s_Draft.begin(), s_Draft.end(), s_Draft[i] ) > 1;
    }
    if ( s_Rows == 0u ) ImGui::TextDisabled( "No named layers" );
    if ( duplicate ) ImGui::TextDisabled( "Names must be unique" );

    ImGui::Separator();
    if ( duplicate ) ImGui::BeginDisabled();
    bool const saved = ImGui::Button( "Save", ImVec2( 80.0f, 0.0f ) );
    if ( duplicate ) ImGui::EndDisabled();
    ImGui::SameLine();
    bool const cancelled = ImGui::Button( "Cancel", ImVec2( 80.0f, 0.0f ) );

    if ( saved ) ioNames = s_Draft;
    if ( saved || cancelled ) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return saved;
}
