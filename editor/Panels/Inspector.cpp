#include "Panels/Inspector.hpp"
#include "Panels/AssetBrowser.hpp"
#include "Panels/BottomPanel.hpp"

#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/Velocity.hpp>
#include <ASGE/Game/Components/Rigidbody.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Camera.hpp>
#include <ASGE/Game/Components/AudioSource.hpp>
#include <ASGE/Game/Components/Animator.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/UI/UIButton.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Game/Components/UI/UICheckbox.hpp>
#include <ASGE/Game/Components/UI/UISlider.hpp>
#include <ASGE/Game/Components/UI/UIProgressBar.hpp>
#include <ASGE/Game/Components/UI/UIPanel.hpp>
#include <ASGE/Game/Components/UI/UILayoutItem.hpp>
#include <ASGE/Game/Components/UI/UIStateAppearance.hpp>
#include <ASGE/Game/Systems/UISystem.hpp>
#include <ASGE/Core/ECS/Markers.hpp>

#include <ASGE/Game/Components/NavArea.hpp>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <array>
#include <cstring>
#include <optional>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>

#include <ASGE/Game/Components/Name.hpp>

using namespace asge::game::components;

namespace
{

// inEntity.m_Index is a recyclable ECS storage slot (FreeList reuses freed
// indices LIFO -- see its own doc comment), not a creation-order counter --
// using it directly (for the "Entity #N" fallback label, or for list
// ordering via Registry::AllEntities(), itself just a raw slot scan) made
// both jump around non-monotonically after any delete. This assigns every
// entity (named or not, index+generation so a recycled slot's new
// generation is correctly a fresh key) a stable, ever-increasing id the
// first time it's seen, reset to 0 per scene by ResetEntityDisplayIds (see
// DialogResults.cpp's File > New handler) -- both GetEntityLabel's numbering and
// DrawEntityListPanel's ordering are built on this one shared source.
std::unordered_map<asge::ecs::Entity, std::uint32_t> g_EntityDisplayIds;
std::uint32_t g_NextEntityDisplayId = 0;

// Entity rows that have children and are currently expanded in the Entities panel. Kept here (not
// only in ImGui's own tree state) so "Collapse All" can also reset rows hidden inside a closed group
// or row, which ImGui isn't drawing and so can't be told to close.
std::unordered_set<asge::ecs::Entity> g_ExpandedEntityNodes;

std::uint32_t GetOrAssignDisplayId( asge::ecs::Entity inEntity ) noexcept
{
    auto const [it, inserted] = g_EntityDisplayIds.try_emplace( inEntity, g_NextEntityDisplayId );
    if ( inserted ) ++g_NextEntityDisplayId;
    return it->second;
}

constexpr float kMinViewportWidth = 200.0f; // scene space the docked panels always leave between them
constexpr float kMinWidgetWidth   = 120.0f; // narrowest a labelled Inspector widget may get

// Width of one row of buttons with these labels, window padding included.
float ButtonRowWidth( std::initializer_list<char const*> inLabels ) noexcept
{
    ImGuiStyle const& style = ImGui::GetStyle();
    float width = style.WindowPadding.x * 2.0f + style.ItemSpacing.x * static_cast<float>( inLabels.size() - 1 );
    for ( char const* label : inLabels ) width += ImGui::CalcTextSize( label ).x + style.FramePadding.x * 2.0f;
    return width;
}

// Opens a window docked to the left or right edge, from under the menu bar to
// the top of the bottom panel. Only its width can be dragged (written back to
// ioWidth), never below inMinWidth nor so wide the scene viewport gets narrower
// than kMinViewportWidth next to the other panel's inOtherWidth. Always pair
// with ImGui::End().
void BeginDocked( char const* inName, float& ioWidth, float inOtherWidth, float inMinWidth, bool inRight,
                  ImGuiWindowFlags inExtraFlags = 0 ) noexcept
{
    ImVec2 const display = ImGui::GetIO().DisplaySize;
    float const top = ImGui::GetFrameHeight();
    float const height = std::max( 1.0f, display.y - BottomPanelHeight() - top );
    float const maxWidth = std::max( inMinWidth, display.x - inOtherWidth - kMinViewportWidth );
    ioWidth = std::clamp( ioWidth, inMinWidth, maxWidth );

    // Anchored by the screen-edge side (pivot) so the opposite, inner edge stays draggable:
    // ImGui disables resizing from the edge a window is anchored by
    ImGui::SetNextWindowPos( ImVec2( inRight ? display.x : 0.0f, top ), ImGuiCond_Always, ImVec2( inRight ? 1.0f : 0.0f, 0.0f ) );
    ImGui::SetNextWindowSize( ImVec2( ioWidth, height ), ImGuiCond_Always );
    ImGui::SetNextWindowSizeConstraints( ImVec2( inMinWidth, height ), ImVec2( maxWidth, height ) );
    ImGui::Begin( inName, nullptr,
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus | inExtraFlags );
    ioWidth = ImGui::GetWindowWidth(); // this frame's drag, for next frame's anchor
}

// Edits a std::string field through a scratch fixed-size buffer, re-synced
// from inValue every call -- the standard immediate-mode pattern for
// InputText, which needs a char* rather than a std::string.
bool DrawTextField( char const* inLabel, std::string& ioValue ) noexcept
{
    char buf[256];
    std::snprintf( buf, sizeof(buf), "%s", ioValue.c_str() );
    if ( ImGui::InputText( inLabel, buf, sizeof(buf) ) )
    {
        ioValue = buf;
        return true;
    }
    return false;
}

// Multi-line counterpart to DrawTextField: edits the std::string in place
// through imgui_stdlib's resizing callback, so there is no length cap and
// Enter inserts a newline.
bool DrawMultilineTextField( char const* inLabel, std::string& ioValue ) noexcept
{
    return ImGui::InputTextMultiline( inLabel, &ioValue, ImVec2( 0.0f, ImGui::GetTextLineHeight() * 4.0f ) );
}

// Phase 11: every DrawInspector now returns bool (true if it changed
// anything) -- not for the ResolveAssets trigger DrawSection<T>'s bool
// detection originally existed for (that stays scoped to just Sprite/
// Animation/AudioSource's own path-changed signal below, unchanged), but as
// a second, independent signal DrawInspectorPanel ORs separately into
// whether the active scene should be marked unsaved. Deliberately not the
// same signal as componentsChanged: a continuously-dragged field (Position,
// Zoom, ...) fires every frame it's held, and ResolveAssets isn't safe to
// call that often -- a still-broken asset's resolve failure would get
// re-logged every one of those frames instead of once (the exact bug Phase
// 7 already fixed by narrowing ResolveAssets' trigger in the first place).
bool DrawInspector( Name& inName ) noexcept
{
    return DrawTextField( "Name", inName.m_Name );
}

bool DrawInspector( Transform& inT ) noexcept
{
    bool changed = false;

    if ( ImGui::Checkbox( "Locked", &inT.m_Locked ) ) changed = true;

    // A locked entity can't be moved from here either, same as in the viewport.
    ImGui::BeginDisabled( inT.m_Locked );
    float pos[2]{ inT.m_LocalCoordinates.x(), inT.m_LocalCoordinates.y() };
    if ( ImGui::DragFloat2( "Position", pos ) )
    {
        inT.m_LocalCoordinates = { pos[0], pos[1] };
        inT.m_Dirty = true;
        changed = true;
    }
    ImGui::EndDisabled();

    if ( ImGui::DragFloat( "Rotation (rad)", &inT.m_LocalRotation, 0.01f ) ) { inT.m_Dirty = true; changed = true; }

    float scale[2]{ inT.m_LocalScale.x(), inT.m_LocalScale.y() };
    if ( ImGui::DragFloat2( "Scale", scale ) )
    {
        inT.m_LocalScale = { scale[0], scale[1] };
        inT.m_Dirty = true;
        changed = true;
    }

    return changed;
}

bool DrawInspector( Velocity& inVelocity ) noexcept
{
    float vel[2]{ inVelocity.m_DX, inVelocity.m_DY };
    if ( ImGui::DragFloat2( "Velocity", vel ) ) { inVelocity.m_DX = vel[0]; inVelocity.m_DY = vel[1]; return true; }
    return false;
}

bool DrawInspector( Rigidbody& inRigidbody ) noexcept
{
    bool changed = ImGui::DragFloat( "Mass", &inRigidbody.m_Mass, 0.1f, 0.0f, 1000.0f );
    if ( ImGui::Checkbox( "Affected By Gravity", &inRigidbody.m_AffectedByGravity ) ) changed = true;
    return changed;
}

// m_SourceRect editing is out of scope here (asset-browsing/viewport gizmo
// territory); it's only shown, read-only, and greyed out with a hint while
// inAnimationOwned -- the entity's Animator has a resolved clip set and so
// overwrites it every frame (see components::Animator). m_VirtualPath is a dropdown restricted to inKnownTextures
// (Phase 10) -- its return reports only whether the path selection changed,
// since only a path change needs AssetManager::ResolveAssets re-run (see the
// DrawInspector doc comment above for why that trigger has to stay this
// narrow). Draw order (layer/y-sort/screen-space) moved out to its own
// components::RenderInfo section, below.
bool DrawColorField( char const* inLabel, asge::graphics::RGBA_Color& ioColor ) noexcept;

/** @brief True while inEntity's Animator is playing and so owns its Sprite's m_SourceRect. */
bool SpriteCropOwnedByAnimator( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
{
    auto anim = inRegistry.GetComponent<Animator>( inEntity );
    return anim && anim.Value().get().m_OwnsRect;
}

/** @brief Selection state shared by the source-rect picking widgets (Sprite's Pick... and the UI state crops panel). */
struct RectPickerState
{
    int m_CellW{32};
    int m_CellH{32};
    bool m_Free{false};
    bool m_HasRect{false};
    ImVec2 m_Anchor{};
    asge::math::Rect m_Rect{};
};

/**
 * @brief Draws inTexture with a grid/free drag selection into ioPicker.m_Rect.
 *
 * Returns true on frames the rect was changed by dragging, and sets outReleased on the frame the drag ended.
 * inOverlay(drawList, imagePos, scale) draws anything extra over the image, below the selection.
 */
template<typename Overlay>
bool DrawRectCanvas( asge::video::ITexture& inTexture, RectPickerState& s, bool& outReleased, Overlay&& inOverlay ) noexcept
{
    auto const size = inTexture.Size();
    float const texW = static_cast<float>( size.x() );
    float const texH = static_cast<float>( size.y() );
    // Same preview sizing as the asset inspector's Create Clip dialog.
    auto const viewportSize = ImGui::GetMainViewport()->Size;
    float const maxDim = std::clamp( 0.6f * std::min( viewportSize.x, viewportSize.y ), 256.0f, 720.0f );
    float const scale = maxDim / std::max( texW, texH );
    ImVec2 const imageSize( texW * scale, texH * scale );

    ImVec2 const imagePos = ImGui::GetCursorScreenPos();
    ImGui::Image( inTexture.NativeHandle(), imageSize );
    ImGui::SetCursorScreenPos( imagePos );
    ImGui::InvisibleButton( "##pick", imageSize );
    // Read now: IsItem*() refers to the last widget drawn, which the controls below would replace.
    bool const pressed = ImGui::IsItemActivated();
    bool const dragging = ImGui::IsItemActive();
    outReleased = ImGui::IsItemDeactivated();

    ImGui::Checkbox( "Free drag (no grid snap)", &s.m_Free );
    ImGui::BeginDisabled( s.m_Free );
    if ( ImGui::InputInt( "Cell W", &s.m_CellW ) ) s.m_CellW = std::max( 1, s.m_CellW );
    if ( ImGui::InputInt( "Cell H", &s.m_CellH ) ) s.m_CellH = std::max( 1, s.m_CellH );
    ImGui::EndDisabled();

    // Mouse position in texel coordinates, kept just inside the texture.
    auto const mouseTexel = [&]() {
        ImVec2 const m = ImGui::GetIO().MousePos;
        return ImVec2( std::clamp( ( m.x - imagePos.x ) / scale, 0.0f, texW - 0.01f ),
                       std::clamp( ( m.y - imagePos.y ) / scale, 0.0f, texH - 0.01f ) );
    };
    if ( pressed ) s.m_Anchor = mouseTexel();
    if ( dragging )
    {
        ImVec2 const p = mouseTexel();
        s.m_HasRect = true;
        if ( s.m_Free )
        {
            float const x0 = std::floor( std::min( s.m_Anchor.x, p.x ) );
            float const y0 = std::floor( std::min( s.m_Anchor.y, p.y ) );
            s.m_Rect = { x0, y0, std::max( 1.0f, std::ceil( std::max( s.m_Anchor.x, p.x ) ) - x0 ),
                                 std::max( 1.0f, std::ceil( std::max( s.m_Anchor.y, p.y ) ) - y0 ) };
        }
        else
        {
            // Every cell from the one pressed on to the one under the cursor.
            auto const cw = static_cast<float>( s.m_CellW );
            auto const ch = static_cast<float>( s.m_CellH );
            float const c0 = std::min( std::floor( s.m_Anchor.x / cw ), std::floor( p.x / cw ) );
            float const c1 = std::max( std::floor( s.m_Anchor.x / cw ), std::floor( p.x / cw ) );
            float const r0 = std::min( std::floor( s.m_Anchor.y / ch ), std::floor( p.y / ch ) );
            float const r1 = std::max( std::floor( s.m_Anchor.y / ch ), std::floor( p.y / ch ) );
            s.m_Rect = { c0 * cw, r0 * ch, std::min( ( c1 - c0 + 1.0f ) * cw, texW - c0 * cw ),
                                           std::min( ( r1 - r0 + 1.0f ) * ch, texH - r0 * ch ) };
        }
    }

    auto* drawList = ImGui::GetWindowDrawList();
    if ( !s.m_Free && s.m_CellW * scale >= 3.0f && s.m_CellH * scale >= 3.0f )
    {
        constexpr ImU32 kGridColor = IM_COL32( 255, 255, 255, 70 );
        for ( float x = 0.0f; x <= texW; x += static_cast<float>( s.m_CellW ) )
            drawList->AddLine( ImVec2( imagePos.x + x * scale, imagePos.y ), ImVec2( imagePos.x + x * scale, imagePos.y + imageSize.y ), kGridColor );
        for ( float y = 0.0f; y <= texH; y += static_cast<float>( s.m_CellH ) )
            drawList->AddLine( ImVec2( imagePos.x, imagePos.y + y * scale ), ImVec2( imagePos.x + imageSize.x, imagePos.y + y * scale ), kGridColor );
    }
    inOverlay( drawList, imagePos, scale );
    if ( s.m_HasRect )
    {
        ImVec2 const p0( imagePos.x + s.m_Rect.m_X * scale, imagePos.y + s.m_Rect.m_Y * scale );
        drawList->AddRect( p0, ImVec2( p0.x + s.m_Rect.m_Width * scale, p0.y + s.m_Rect.m_Height * scale ), IM_COL32( 255, 220, 0, 255 ), 0.0f, 0, 2.0f );
        ImGui::Text( "Rect: %.0f, %.0f, %.0f x %.0f", s.m_Rect.m_X, s.m_Rect.m_Y, s.m_Rect.m_Width, s.m_Rect.m_Height );
    }
    else
    {
        ImGui::TextDisabled( "Drag on the image to select" );
    }
    return dragging;
}

/**
 * @brief Draws a "Pick..." button that opens a modal showing inSprite's texture, where dragging selects its
 *        source rect: snapped to a cell grid by default, or free-form. Returns true when Apply wrote a rect.
 */
bool DrawSourceRectPicker( Sprite& inSprite, bool inDisabled ) noexcept
{
    static RectPickerState s;
    constexpr char const* kPopup = "Pick Source Rect";

    ImGui::BeginDisabled( inDisabled || !inSprite.m_Texture );
    if ( ImGui::Button( "Pick..." ) )
    {
        s.m_HasRect = inSprite.m_SourceRect.has_value();
        if ( s.m_HasRect )
        {
            s.m_Rect = *inSprite.m_SourceRect;
            s.m_CellW = std::max( 1, static_cast<int>( s.m_Rect.m_Width ) );
            s.m_CellH = std::max( 1, static_cast<int>( s.m_Rect.m_Height ) );
        }
        ImGui::OpenPopup( kPopup );
    }
    ImGui::EndDisabled();

    bool applied = false;
    if ( !ImGui::BeginPopupModal( kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize ) ) return false;

    if ( !inSprite.m_Texture )
    {
        ImGui::TextDisabled( "(texture unavailable)" );
        if ( ImGui::Button( "Close" ) ) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return false;
    }

    bool released = false;
    DrawRectCanvas( *inSprite.m_Texture, s, released, []( ImDrawList*, ImVec2, float ) noexcept {} );

    if ( ImGui::Button( "Cancel" ) ) ImGui::CloseCurrentPopup();
    ImGui::SameLine();
    ImGui::BeginDisabled( !s.m_HasRect );
    if ( ImGui::Button( "Apply" ) )
    {
        inSprite.m_SourceRect = s.m_Rect;
        applied = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();

    ImGui::EndPopup();
    return applied;
}

bool DrawInspector( Sprite& inSprite, std::vector<std::string> const& inKnownTextures, bool inAnimationOwned, bool& outRectChanged ) noexcept
{
    bool const changed = DrawAssetPathCombo( "Virtual Path", inSprite.m_VirtualPath, inKnownTextures );

    // "Crop" off = the whole texture (m_SourceRect == nullopt). Reported through outRectChanged, not the
    // return value: a drag fires every frame it's held, which must mark the scene dirty but not re-run ResolveAssets.
    ImGui::BeginDisabled( inAnimationOwned );
    bool crop = inSprite.m_SourceRect.has_value();
    if ( ImGui::Checkbox( "Crop", &crop ) )
    {
        if ( !crop )
        {
            inSprite.m_SourceRect = std::nullopt;
        }
        else
        {
            auto const size = inSprite.m_Texture ? inSprite.m_Texture->Size() : asge::math::Int2{ 0, 0 };
            inSprite.m_SourceRect = asge::math::Rect{ 0.0f, 0.0f, static_cast<float>( size.x() ), static_cast<float>( size.y() ) };
        }
        outRectChanged = true;
    }
    if ( inSprite.m_SourceRect )
    {
        auto& r = *inSprite.m_SourceRect;
        outRectChanged |= ImGui::DragFloat2( "Source XY", &r.m_X, 1.0f, 0.0f, 0.0f, "%.0f" );
        outRectChanged |= ImGui::DragFloat2( "Source WH", &r.m_Width, 1.0f, 0.0f, 0.0f, "%.0f" );
    }
    ImGui::EndDisabled();
    outRectChanged |= DrawSourceRectPicker( inSprite, inAnimationOwned );
    if ( inAnimationOwned ) ImGui::TextDisabled( "Source Rect is driven by the Animator." );
    DrawColorField( "Tint", inSprite.m_Tint ); // not an asset change, so not part of the return

    bool slice = inSprite.m_Slice.has_value();
    if ( ImGui::Checkbox( "Nine-slice", &slice ) ) inSprite.m_Slice = slice ? std::optional<SliceBorders>{ SliceBorders{} } : std::nullopt;
    if ( inSprite.m_Slice )
    {
        auto& b = *inSprite.m_Slice;
        auto const tex = inSprite.m_Texture ? inSprite.m_Texture->Size() : asge::math::Int2{ 4096, 4096 };
        float const w = inSprite.m_SourceRect ? inSprite.m_SourceRect->m_Width  : static_cast<float>( tex.x() );
        float const h = inSprite.m_SourceRect ? inSprite.m_SourceRect->m_Height : static_cast<float>( tex.y() );
        ImGui::DragFloat2( "Margin L/R", &b.m_Left, 0.5f, 0.0f, 4096.0f, "%.0f" );
        ImGui::DragFloat2( "Margin T/B", &b.m_Top, 0.5f, 0.0f, 4096.0f, "%.0f" );
        // Keep 1px of center: each margin may use whatever the opposite one leaves
        b.m_Left   = std::clamp( b.m_Left,   0.0f, std::max( w - 1.0f - b.m_Right,  0.0f ) );
        b.m_Right  = std::clamp( b.m_Right,  0.0f, std::max( w - 1.0f - b.m_Left,   0.0f ) );
        b.m_Top    = std::clamp( b.m_Top,    0.0f, std::max( h - 1.0f - b.m_Bottom, 0.0f ) );
        b.m_Bottom = std::clamp( b.m_Bottom, 0.0f, std::max( h - 1.0f - b.m_Top,    0.0f ) );
    }

    static char const* const kBlendNames[]{ "None", "Alpha", "Additive (glow)", "Modulate" };
    int blendIndex = static_cast<int>( inSprite.m_BlendMode );
    if ( ImGui::Combo( "Blend", &blendIndex, kBlendNames, 4 ) )
    {
        inSprite.m_BlendMode = static_cast<asge::video::BlendMode>( blendIndex );
    }
    return changed;
}

// Phase 14: every field round-trips through Serializer<RenderInfo> verbatim
// (no asset path/entity reference to reconcile), so unlike Sprite's own
// section every edit here can just report "changed" directly.
//
// An entity that inherits its sort from a parent draws with that parent's
// resolved layer and y-sort, so its own are ignored (RenderSystem's
// ResolveRenderInfo) -- but only if it actually has a parent, which is what
// inHasParent says. Both fields are greyed out then, rather than left
// looking editable while doing nothing.
bool DrawInspector( RenderInfo& inRenderInfo, bool inHasParent ) noexcept
{
    bool const inherits = inRenderInfo.m_InheritSortFromParent && inHasParent;

    ImGui::BeginDisabled( inherits );
    bool changed = ImGui::DragInt( "Layer", &inRenderInfo.m_Layer );
    if ( ImGui::Checkbox( "Y-Sort", &inRenderInfo.m_YSort ) ) changed = true;
    ImGui::EndDisabled();

    if ( ImGui::Checkbox( "Screen Space", &inRenderInfo.m_ScreenSpace ) ) changed = true;
    if ( ImGui::Checkbox( "Inherit Sort From Parent", &inRenderInfo.m_InheritSortFromParent ) ) changed = true;
    if ( inherits ) ImGui::TextDisabled( "Layer and Y-Sort come from the parent." );
    if ( ImGui::DragInt( "Local Order", &inRenderInfo.m_LocalOrder ) ) changed = true;
    if ( ImGui::DragFloat( "Sort Offset Y", &inRenderInfo.m_SortOffsetY ) ) changed = true;
    return changed;
}

// Per-entity cache of each shape's own last-seen dimensions, so switching
// Rect -> Circle -> Rect restores what was there before rather than always
// resetting to a fresh default (Phase 12 step 4). Never pruned, same as
// g_EntityDisplayIds above -- a stale entry for a since-deleted entity just
// sits unused.
std::unordered_map<asge::ecs::Entity, std::pair<asge::math::Rect, asge::math::Circle>> g_ColliderShapeCache;

bool DrawInspector( Collider& inCollider, asge::ecs::Entity inEntity, ColliderDrawState& ioColliderDraw,
    CollisionLayerNames* ioLayers, bool& outLayersChanged ) noexcept
{
    bool changed = false;
    auto& [cachedRect, cachedCircle] = g_ColliderShapeCache[inEntity];

    // Mirrors whatever's currently live every frame -- picks up edits made
    // either by the fields below or by the "Draw Collider" viewport mode
    // (ViewportInput.cpp mutates inCollider.m_LocalBounds directly, not through
    // here), so a later shape switch always restores the true last state.
    if ( auto* rect = std::get_if<asge::math::Rect>( &inCollider.m_LocalBounds ) ) cachedRect = *rect;
    else if ( auto* circle = std::get_if<asge::math::Circle>( &inCollider.m_LocalBounds ) ) cachedCircle = *circle;

    static char const* const kShapeNames[]{ "Rect", "Circle" };
    int shapeIndex = static_cast<int>( inCollider.m_LocalBounds.index() );
    if ( ImGui::Combo( "Collider Shape", &shapeIndex, kShapeNames, 2 ) )
    {
        inCollider.m_LocalBounds = shapeIndex == 0
            ? ColliderShape{ cachedRect }
            : ColliderShape{ cachedCircle };
        changed = true;
    }

    if ( auto* rect = std::get_if<asge::math::Rect>( &inCollider.m_LocalBounds ) )
    {
        float vals[4]{ rect->m_X, rect->m_Y, rect->m_Width, rect->m_Height };
        if ( ImGui::DragFloat4( "Rect (x,y,w,h)", vals ) )
        {
            rect->m_X = vals[0]; rect->m_Y = vals[1]; rect->m_Width = vals[2]; rect->m_Height = vals[3];
            changed = true;
        }
    }
    else if ( auto* circle = std::get_if<asge::math::Circle>( &inCollider.m_LocalBounds ) )
    {
        float center[2]{ circle->m_Center.x(), circle->m_Center.y() };
        if ( ImGui::DragFloat2( "Circle Center", center ) )
        {
            circle->m_Center = asge::math::Float2{ center[0], center[1] };
            changed = true;
        }
        if ( ImGui::DragFloat( "Radius", &circle->m_Radius ) ) changed = true;
    }

    bool const drawingThis = ioColliderDraw.m_Active && ioColliderDraw.m_Entity == inEntity;
    if ( drawingThis )
    {
        ImGui::TextDisabled( "Drag on the viewport to define the shape; ESC to cancel." );
    }
    else
    {
        if ( ImGui::Button( "Draw Collider" ) )
        {
            ioColliderDraw.m_Active = true;
            ioColliderDraw.m_Entity = inEntity;
            ioColliderDraw.m_Snapshot = inCollider.m_LocalBounds;
        }
        ImGui::SameLine();
        if ( ImGui::Button( "Reset Collider" ) )
        {
            if ( auto* rect = std::get_if<asge::math::Rect>( &inCollider.m_LocalBounds ) ) *rect = asge::math::Rect{};
            else if ( auto* circle = std::get_if<asge::math::Circle>( &inCollider.m_LocalBounds ) ) *circle = asge::math::Circle{};
            changed = true;
        }
    }

    static char const* const kResolutionNames[]{ "Unknown", "Trigger", "Solid" };
    int resIndex = static_cast<int>( inCollider.m_Resolution );
    if ( ImGui::Combo( "Resolution", &resIndex, kResolutionNames, 3 ) )
    {
        inCollider.m_Resolution = static_cast<ResolutionType>( resIndex );
        changed = true;
    }

    CollisionLayerNames const names = ioLayers ? *ioLayers : DefaultCollisionLayers();
    changed |= DrawCollisionLayerCombo( "Layer", inCollider.m_Layer, names, false );
    changed |= DrawCollisionLayerCombo( "Mask", inCollider.m_Mask, names, true );
    if ( ioLayers )
    {
        bool const openAdd = ImGui::Button( "+ Named Layer" );
        ImGui::SameLine();
        bool const openManage = ImGui::Button( "Manage" );
        outLayersChanged |= DrawAddCollisionLayer( *ioLayers, openAdd );
        outLayersChanged |= DrawManageCollisionLayers( *ioLayers, openManage );
    }

    return changed;
}

bool DrawInspector( Camera& inCamera ) noexcept
{
    bool changed = ImGui::DragFloat( "Zoom", &inCamera.m_Zoom, 0.01f, 0.01f, 100.0f );
    if ( ImGui::DragFloat( "Smoothing", &inCamera.m_Smoothing, 0.01f, 0.0f, 100.0f ) ) changed = true;
    return changed;
}

// The layer count is not edited here: it follows the project's named layers (see SyncNavLayerCount).
bool DrawInspector(
    NavArea& inArea, InspectorResult* outFit, bool inHasSprite,
    std::vector<std::string> const& inKnownTextures ) noexcept
{
    namespace nav = asge::spatial::navgrid;

    bool changed = false;
    float origin[2]{ inArea.m_Origin.x(), inArea.m_Origin.y() };
    if ( ImGui::DragFloat2( "Origin", origin ) )
    {
        inArea.m_Origin = { origin[0], origin[1] };
        changed = true;
    }

    int shape[2]{ static_cast<int>( inArea.m_Shape.x() ), static_cast<int>( inArea.m_Shape.y() ) };
    if ( ImGui::DragInt2( "Cells", shape, 1.0f, 1, 512, "%d", ImGuiSliderFlags_AlwaysClamp ) )
    {
        inArea.m_Shape = { static_cast<unsigned>( shape[0] ), static_cast<unsigned>( shape[1] ) };
        changed = true;
    }

    changed |= ImGui::DragFloat( "Cell Size", &inArea.m_Resolution, 0.5f, 1.0f, 1024.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp );
    changed |= ImGui::DragFloat( "Base Cost", &inArea.m_BaseCost, 0.1f, 0.1f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp );

    int way = inArea.m_Connectivity == nav::GridDirectionType::Way4 ? 0 : 1;
    if ( ImGui::Combo( "Connectivity", &way, "4-way\0" "8-way\0" ) )
    {
        inArea.m_Connectivity = way == 0 ? nav::GridDirectionType::Way4 : nav::GridDirectionType::Way8;
        changed = true;
    }

    ImGui::TextDisabled( "Layers: %zu (from the named layers)", inArea.m_LayerCount );
    if ( !outFit ) return changed;

    using NavFit = InspectorResult::NavFit;
    if ( inHasSprite && ImGui::Button( "Fit to Sprite" ) ) outFit->m_NavFit = NavFit::Sprite;
    if ( ImGui::Button( "Fit to Image..." ) ) ImGui::OpenPopup( "NavFitImage" );
    if ( ImGui::BeginPopup( "NavFitImage" ) )
    {
        if ( inKnownTextures.empty() ) ImGui::TextDisabled( "No textures loaded" );
        for ( auto const& path : inKnownTextures )
        {
            if ( !ImGui::Selectable( path.c_str() ) ) continue;
            outFit->m_NavFit = NavFit::Image;
            outFit->m_NavFitImage = path;
        }
        ImGui::EndPopup();
    }
    if ( ImGui::Button( "Fit to Game Window" ) ) outFit->m_NavFit = NavFit::Window;
    return changed;
}

void DrawInspector( NavObstacle& ) noexcept
{
    ImGui::TextDisabled( "Blocks the NavGrid; needs a Transform and a Collider" );
}

// Only m_VirtualClipPath round-trips through save (see Serializer<AudioSource>'s
// doc comment) -- playback state is runtime-only, so it isn't exposed here.
// m_VirtualClipPath is a dropdown restricted to inKnownAudio (Phase 10); the
// return reports whether that selection changed.
bool DrawInspector( AudioSource& inAudioSource, std::vector<std::string> const& inKnownAudio ) noexcept
{
    return DrawAssetPathCombo( "Clip Path", inAudioSource.m_VirtualClipPath, inKnownAudio );
}

// Only m_ClipSetPath/m_PlaybackSpeed/m_StartPlaying round-trip (see
// Serializer<Animator>'s doc comment); the rest is runtime state, shown read-only
// below. m_ClipSetPath is picked from the loaded clip sets; the return reports only whether the path
// changed, since only that needs AssetManager::ResolveAssets re-run.
bool DrawInspector( Animator& inAnimator ) noexcept
{
    bool changed = false;
    std::string path = inAnimator.m_ClipSetPath;
    if ( DrawAssetPathCombo( "Clip Set", path, KnownClipSetPaths() ) )
    {
        inAnimator.m_ClipSetPath = path;
        changed = true;
    }
    ImGui::DragFloat( "Playback Speed", &inAnimator.m_PlaybackSpeed, 0.05f, 0.0f, 10.0f );
    ImGui::Checkbox( "Start Playing", &inAnimator.m_StartPlaying );

    ImGui::BeginDisabled();
    if ( inAnimator.m_ClipSet )
    {
        ImGui::Text( "State: %u", static_cast<unsigned>( inAnimator.m_State ) );
        ImGui::Text( "Frame: %u", inAnimator.m_Frame );
    }
    else
    {
        ImGui::TextUnformatted( "Clip set not resolved" );
    }
    ImGui::EndDisabled();

    return changed;
}

// Waypoints are authored by clicking the viewport ("Select Waypoints" mode),
// not typed here -- see ViewportInput.cpp's WaypointEditState handling for the actual
// click-to-add/ESC-to-cancel logic and the overlay that shows points as
// they're placed. This just owns the toggle button and the snapshot taken
// when entering the mode, so cancelling can restore it. Waypoint 0 is always
// the route entity's own origin, so it is created here if missing.
bool DrawInspector( Path& inPath, asge::ecs::Entity inEntity, WaypointEditState& ioWaypointEdit ) noexcept
{
    ImGui::Text( "Waypoints: %zu", inPath.m_Waypoints.size() );

    bool changed = false;
    bool const editingThis = ioWaypointEdit.m_Active && ioWaypointEdit.m_Entity == inEntity;
    if ( ImGui::Button( editingThis ? "End Selection" : "Select Waypoints" ) )
    {
        if ( editingThis )
        {
            ioWaypointEdit.Reset(); // commit -- keep whatever was placed
        }
        else
        {
            ioWaypointEdit.m_Active = true;
            ioWaypointEdit.m_Entity = inEntity;
            ioWaypointEdit.m_Snapshot = inPath.m_Waypoints;
            if ( inPath.m_Waypoints.empty() )
            {
                inPath.m_Waypoints.push_back( asge::math::Float2{ 0.0f, 0.0f } );
                RebuildPath( inPath );
                changed = true;
            }
        }
    }
    if ( editingThis )
    {
        ImGui::SameLine();
        ImGui::TextDisabled( "(click the viewport to add; ESC to cancel)" );

        ImGui::Checkbox( "Snap to grid", &ioWaypointEdit.m_SnapToGrid );
        ImGui::TextDisabled( "Hold Shift to lock to the previous point's X or Y." );

        // Numeric editing of one waypoint, picked by clicking it in the
        // viewport or in this list. Waypoint 0 is locked to the origin.
        if ( ImGui::BeginListBox( "##waypoints", ImVec2( -FLT_MIN, 5 * ImGui::GetTextLineHeightWithSpacing() ) ) )
        {
            for ( std::size_t i = 0; i < inPath.m_Waypoints.size(); ++i )
            {
                char label[64];
                std::snprintf( label, sizeof( label ), "#%zu (%.1f, %.1f)%s", i,
                    inPath.m_Waypoints[i].x(), inPath.m_Waypoints[i].y(), i == 0 ? " [origin]" : "" );
                bool const selected = ioWaypointEdit.m_SelectedIndex == static_cast<int>( i );
                if ( ImGui::Selectable( label, selected ) ) ioWaypointEdit.m_SelectedIndex = static_cast<int>( i );
            }
            ImGui::EndListBox();
        }
        int const selectedIndex = ioWaypointEdit.m_SelectedIndex;
        if ( selectedIndex >= 0 && selectedIndex < static_cast<int>( inPath.m_Waypoints.size() ) )
        {
            auto& waypoint = inPath.m_Waypoints[static_cast<std::size_t>( selectedIndex )];
            float xy[2]{ waypoint.x(), waypoint.y() };
            ImGui::BeginDisabled( selectedIndex == 0 );
            if ( ImGui::DragFloat2( "Position", xy ) )
            {
                waypoint = asge::math::Float2{ xy[0], xy[1] };
                RebuildPath( inPath );
                changed = true;
            }
            ImGui::EndDisabled();
        }
    }

    if ( ImGui::Checkbox( "Loop", &inPath.m_Loop ) ) changed = true;
    if ( ImGui::Checkbox( "Linear", &inPath.m_Linear ) )
    {
        RebuildPath( inPath ); // changes the curve shape, so m_Path must be rebuilt
        changed = true;
    }
    ImGui::SliderFloat( "Preview", &ioWaypointEdit.m_PreviewProgress, 0.0f, 1.0f ); // ghosts of child followers, see DrawPathFollowerGhosts

    int resolution = static_cast<int>( inPath.m_Resolution );
    if ( ImGui::DragInt( "Resolution", &resolution, 1.0f, 1, 256 ) )
    {
        inPath.m_Resolution = static_cast<std::size_t>( resolution );
        RebuildPath( inPath ); // m_Path's sampling density depends on this, unlike Loop
        changed = true;
    }
    return changed;
}

// The follower's Transform is driven by PathFollowingSystem from its
// parent's Path, so the section only edits how it follows, and warns when
// the parent link that makes it work is missing.
bool DrawInspector( PathFollow& inPathFollow, asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
{
    auto const hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inEntity );
    auto const parent = hierarchy ? hierarchy.Value().get().m_Parent : asge::ecs::Entity::Null();
    if ( parent == asge::ecs::Entity::Null() )
    {
        ImGui::TextColored( ImVec4( 1.0f, 0.7f, 0.2f, 1.0f ), "No parent: drag this entity under a Path entity." );
    }
    else if ( !inRegistry.HasComponent<Path>( parent ) )
    {
        ImGui::TextColored( ImVec4( 1.0f, 0.7f, 0.2f, 1.0f ), "Parent has no Path component." );
    }
    else
    {
        ImGui::TextDisabled( "Transform is driven by the parent's Path." );
    }

    bool changed = ImGui::DragFloat( "Speed", &inPathFollow.m_Speed );
    if ( ImGui::DragFloat( "Offset H", &inPathFollow.m_OffsetH ) ) changed = true;
    if ( ImGui::DragFloat( "Offset V", &inPathFollow.m_OffsetV ) ) changed = true;
    if ( ImGui::Checkbox( "Align Rotation", &inPathFollow.m_AlignRotation ) ) changed = true;

    // Runtime-only (never saved to the scene): written by PathFollowingSystem, so it only moves while that system runs, not while editing.
    ImGui::TextDisabled( "Heading: (%.2f, %.2f)", inPathFollow.m_Heading.x(), inPathFollow.m_Heading.y() );
    if ( ImGui::IsItemHovered() )
    {
        ImGui::SetTooltip( "Runtime only: the path tangent PathFollowingSystem last wrote for this follower.\nNot saved to the scene." );
    }
    return changed;
}

// ImGui::ColorEdit4 works in float[4] (0..1); RGBA_Color is uint8 (0..255) --
// converts both ways, same round-trip shape DrawTextField's scratch buffer
// is for std::string/InputText.
bool DrawColorField( char const* inLabel, asge::graphics::RGBA_Color& ioColor ) noexcept
{
    float rgba[4]{ ioColor.r / 255.0f, ioColor.g / 255.0f, ioColor.b / 255.0f, ioColor.a / 255.0f };
    if ( !ImGui::ColorEdit4( inLabel, rgba ) ) return false;

    auto const toU8 = []( float inV ) noexcept
    { return static_cast<std::uint8_t>( std::clamp( inV, 0.0f, 1.0f ) * 255.0f + 0.5f ); };
    ioColor = { toU8( rgba[0] ), toU8( rgba[1] ), toU8( rgba[2] ), toU8( rgba[3] ) };
    return true;
}

// Phase 16: UIRect/Interactable/UIButton/UILabel are never in kComponentEntries
// (see DrawSection's own "no entry -> no remove button" fallback) -- a UI
// widget is a bundle CreateButton/CreateLabel assembles together (see
// src/ASGE/Game/UI.hpp), not something addable/removable component-by-
// component; deleting the whole entity is how one goes away.
// inEntity/inRegistry are only for checking a sibling UILabel's m_AutoSize
// (Phase 16) -- RenderSystem overwrites m_Size from the label's own measured
// text every frame while that's set (see RenderSystem.hpp's own doc
// comment), so editing it here would just get silently stomped right back.
bool DrawInspector( UIRect& inRect, asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
{
    bool const autoSized = [&]
    {
        auto label = inRegistry.GetComponent<UILabel>( inEntity );
        return label && label.Value().get().m_AutoSize;
    }();

    if ( autoSized )
    {
        ImGui::BeginDisabled();
        float size[2]{ inRect.m_Size.x(), inRect.m_Size.y() };
        ImGui::DragFloat2( "Size", size );
        ImGui::EndDisabled();
        ImGui::TextDisabled( "(sized automatically -- see UILabel's Auto Size)" );
        return false;
    }

    float size[2]{ inRect.m_Size.x(), inRect.m_Size.y() };
    if ( !ImGui::DragFloat2( "Size", size, 1.0f, 1.0f, 4096.0f ) ) return false;
    inRect.m_Size = { size[0], size[1] };
    return true;
}

// m_Hovered/m_Held/m_Clicked are runtime-only (systems::UIInteractionSystem
// recomputes them every frame -- see Interactable's own doc comment), so
// only m_Enabled is exposed here.
bool DrawInspector( Interactable& inInteractable ) noexcept
{
    return ImGui::Checkbox( "Enabled", &inInteractable.m_Enabled );
}

// m_OnClick is a runtime signal, not something a scene file describes --
// nothing here to expose.
bool DrawInspector( UIButton& inButton ) noexcept
{
    bool changed = DrawColorField( "Color", inButton.m_Colors.m_Color );
    if ( DrawColorField( "Hover Color", inButton.m_Colors.m_HoverColor ) ) changed = true;
    if ( DrawColorField( "Pressed Color", inButton.m_Colors.m_PressedColor ) ) changed = true;
    return changed;
}

// m_FontPath is a dropdown restricted to inKnownFonts (Phase 16, same
// "picked from what's known to be loaded" treatment Sprite/Animation/
// AudioSource's own paths already get) -- the return reports only whether
// that selection changed, since only a font change needs
// AssetManager::ResolveAssets re-run (same narrow-trigger reasoning as
// Sprite's own DrawInspector above).
bool DrawInspector( UILabel& inLabel, std::vector<std::string> const& inKnownFonts ) noexcept
{
    bool changed = DrawAssetPathCombo( "Font Path", inLabel.m_FontPath, inKnownFonts );

    DrawMultilineTextField( "Text", inLabel.m_Text );

    static char const* const kAlignNames[]{ "None", "Left", "Center", "Right" };
    int align = static_cast<int>( inLabel.m_Align );
    if ( ImGui::Combo( "Align", &align, kAlignNames, 4 ) )
    {
        inLabel.m_Align = static_cast<asge::str::TextAlign>( align );
    }

    static char const* const kVAlignNames[]{ "Top", "Center", "Bottom" };
    int valign = static_cast<int>( inLabel.m_VerticalAlign );
    if ( ImGui::Combo( "Vertical Align", &valign, kVAlignNames, 3 ) )
    {
        inLabel.m_VerticalAlign = static_cast<VerticalAlign>( valign );
    }

    DrawColorField( "Color", inLabel.m_Color );
    // A pixel-height change needs the same re-resolve a path change does --
    // AssetManager::GetFont caches by (path, pixel height), so this is a
    // different baked Font asset, not just a bigger/smaller draw of the same
    // one (see Resolver<UILabel>'s own doc comment).
    if ( ImGui::DragInt( "Font Size", &inLabel.m_FontPixelHeight, 1.0f, 1, 256 ) ) changed = true;
    if ( ImGui::IsItemHovered() )
    {
        auto const atlasSize = asge::media::Font::GetAtlasSize();
        ImGui::SetTooltip(
            "Every font bakes into a fixed %dx%d atlas -- too large a size for a "
            "given font's own glyphs to all fit fails to resolve.", atlasSize.x(), atlasSize.y() );
    }
    ImGui::Checkbox( "Auto Size", &inLabel.m_AutoSize );
    ImGui::BeginDisabled( inLabel.m_AutoSize );
    ImGui::Checkbox( "Word Wrap", &inLabel.m_WordWrap );
    ImGui::EndDisabled();

    return changed;
}

// Phase 17: UICheckbox/UISlider/UIPanel, like the Phase 16 widgets, are view/
// edit-only (assembled by CreateCheckbox/CreateSlider/CreatePanel, never added
// piecemeal). m_OnToggled/m_OnValueChanged are runtime signals -- nothing to
// expose. m_Checked/m_Value are edited directly so the viewport shows them.
bool DrawInspector( UICheckbox& inCheckbox ) noexcept
{
    bool changed = ImGui::Checkbox( "Checked", &inCheckbox.m_Checked );
    if ( DrawColorField( "Color", inCheckbox.m_BoxColors.m_Color ) ) changed = true;
    if ( DrawColorField( "Hover Color", inCheckbox.m_BoxColors.m_HoverColor ) ) changed = true;
    if ( DrawColorField( "Pressed Color", inCheckbox.m_BoxColors.m_PressedColor ) ) changed = true;
    if ( DrawColorField( "Check Color", inCheckbox.m_CheckColor ) ) changed = true;
    return changed;
}

bool DrawInspector( UISlider& inSlider ) noexcept
{
    bool changed = ImGui::DragFloat( "Min", &inSlider.m_Min, 0.05f );
    if ( ImGui::DragFloat( "Max", &inSlider.m_Max, 0.05f ) ) changed = true;
    // A value outside [Min, Max] just draws pinned to the nearer end (see
    // GetThumbPosition), but clamping here keeps what's saved honest.
    if ( ImGui::SliderFloat( "Value", &inSlider.m_Value, inSlider.m_Min, inSlider.m_Max ) ) changed = true;
    if ( DrawColorField( "Track Color", inSlider.m_TrackColor ) ) changed = true;
    if ( DrawColorField( "Thumb Color", inSlider.m_ThumbColor.m_Color ) ) changed = true;
    if ( DrawColorField( "Thumb Hover Color", inSlider.m_ThumbColor.m_HoverColor ) ) changed = true;
    if ( DrawColorField( "Thumb Pressed Color", inSlider.m_ThumbColor.m_PressedColor ) ) changed = true;
    return changed;
}

// m_CurrValue is runtime-only (never saved), but is edited here too so the
// viewport shows the fill; m_Start is where it begins when the scene loads.
// m_OnValueChange/m_OnMaxReached are runtime signals -- nothing to expose.
bool DrawInspector( UIProgressBar& inBar ) noexcept
{
    static char const* const kDirectionNames[]{ "Left to Right", "Right to Left", "Top to Bottom", "Bottom to Top" };
    int direction = static_cast<int>( inBar.m_Direction );
    bool changed = ImGui::Combo( "Fill Direction", &direction, kDirectionNames, 4 );
    inBar.m_Direction = static_cast<asge::game::components::FillDirection>( direction );

    if ( ImGui::DragFloat( "Min", &inBar.m_Min, 0.05f ) ) changed = true;
    if ( ImGui::DragFloat( "Max", &inBar.m_Max, 0.05f ) ) changed = true;
    if ( ImGui::SliderFloat( "Start", &inBar.m_Start, inBar.m_Min, inBar.m_Max ) ) { inBar.m_CurrValue = inBar.m_Start; changed = true; }
    if ( ImGui::SliderFloat( "Preview", &inBar.m_CurrValue, inBar.m_Min, inBar.m_Max ) ) changed = true;
    if ( ImGui::DragFloat( "Default Step", &inBar.m_DefaultStep, 0.01f ) ) changed = true;
    if ( DrawColorField( "Background", inBar.m_BackgroundColor ) ) changed = true;
    if ( DrawColorField( "Fill", inBar.m_FillColor ) ) changed = true;
    if ( DrawColorField( "Border", inBar.m_BorderColor ) ) changed = true;
    return changed;
}

std::vector<std::string> const* g_StateKnownTextures = nullptr; // set by the UIStateAppearance inspector for DrawStateLook

// "Pick Crops..." modal: the sheet once, a list of the widget's states beside it. Dragging assigns the
// rect to the selected state (replacing a texture-path swap) and, if Auto-advance is on, moves to the
// next state. Returns true when a state lost its texture path (needs ResolveAssets); crop edits set ioFieldChanged.
bool DrawStateCropPicker( UIStateAppearance& ioAppearance, asge::video::ITexture* inTexture, bool inChecked, bool& ioFieldChanged ) noexcept
{
    static RectPickerState s;
    static int selected = 0;
    static bool autoAdvance = true;
    constexpr char const* kPopup = "Pick State Crops";
    static char const* const kStates[]{ "Normal", "Hover", "Pressed", "Disabled" };
    int const count = inChecked ? 8 : 4;
    auto const lookAt = [&]( int i ) noexcept -> std::optional<UIStateLook>&
    { return i < 4 ? ioAppearance.m_Looks[static_cast<std::size_t>( i )] : ioAppearance.m_CheckedLooks[static_cast<std::size_t>( i - 4 )]; };
    auto const select = [&]( int i ) noexcept
    {
        selected = i;
        auto const& look = lookAt( i );
        s.m_HasRect = look && look->m_SourceRect;
        if ( s.m_HasRect )
        {
            s.m_Rect = *look->m_SourceRect;
            s.m_CellW = std::max( 1, static_cast<int>( s.m_Rect.m_Width ) );
            s.m_CellH = std::max( 1, static_cast<int>( s.m_Rect.m_Height ) );
        }
    };

    ImGui::BeginDisabled( !inTexture );
    if ( ImGui::Button( "Pick Crops..." ) ) { select( 0 ); ImGui::OpenPopup( kPopup ); }
    ImGui::EndDisabled();
    if ( !inTexture ) { ImGui::SameLine(); ImGui::TextDisabled( "(needs a Sprite with a texture)" ); }

    if ( !ImGui::BeginPopupModal( kPopup, nullptr, ImGuiWindowFlags_AlwaysAutoResize ) ) return false;
    if ( !inTexture || selected >= count )
    {
        if ( ImGui::Button( "Close" ) ) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return false;
    }

    bool pathChanged = false;
    auto const stateName = [&]( int i ) noexcept
    {
        char buf[32];
        std::snprintf( buf, sizeof(buf), "%s%s", i < 4 ? "" : "Checked ", kStates[i % 4] );
        return std::string( buf );
    };

    ImGui::BeginGroup();
    for ( int i = 0; i < count; ++i )
    {
        auto const& look = lookAt( i );
        char row[96];
        if ( look && look->m_SourceRect )
            std::snprintf( row, sizeof(row), "%s  [%.0f,%.0f %.0fx%.0f]", stateName( i ).c_str(),
                look->m_SourceRect->m_X, look->m_SourceRect->m_Y, look->m_SourceRect->m_Width, look->m_SourceRect->m_Height );
        else std::snprintf( row, sizeof(row), "%s  (base)", stateName( i ).c_str() );
        ImGui::PushID( i );
        if ( ImGui::Selectable( row, selected == i, ImGuiSelectableFlags_NoAutoClosePopups, ImVec2( 220.0f, 0.0f ) ) ) select( i );
        ImGui::PopID();
    }
    ImGui::Checkbox( "Auto-advance", &autoAdvance );
    if ( ImGui::Button( "Clear crop" ) )
    {
        if ( auto& look = lookAt( selected ) ) look->m_SourceRect.reset();
        s.m_HasRect = false;
        ioFieldChanged = true;
    }
    if ( ImGui::Button( "Done" ) ) ImGui::CloseCurrentPopup();
    ImGui::EndGroup();
    ImGui::SameLine();

    bool released = false;
    bool const dragging = DrawRectCanvas( *inTexture, s, released,
        [&]( ImDrawList* inDraw, ImVec2 inPos, float inScale ) noexcept
        {
            for ( int i = 0; i < count; ++i )
            {
                auto const& look = lookAt( i );
                if ( i == selected || !look || !look->m_SourceRect ) continue;
                auto const& r = *look->m_SourceRect;
                ImVec2 const p0( inPos.x + r.m_X * inScale, inPos.y + r.m_Y * inScale );
                inDraw->AddRect( p0, ImVec2( p0.x + r.m_Width * inScale, p0.y + r.m_Height * inScale ), IM_COL32( 80, 200, 255, 255 ) );
                inDraw->AddText( ImVec2( p0.x + 2.0f, p0.y + 1.0f ), IM_COL32( 80, 200, 255, 255 ), stateName( i ).c_str() );
            }
        } );
    if ( dragging )
    {
        auto& look = lookAt( selected );
        if ( !look ) look.emplace();
        if ( !look->m_VirtualPath.empty() )
        {
            look->m_VirtualPath.clear();
            look->m_Texture = nullptr;
            look->m_ResolvedPath.clear();
            pathChanged = true;
        }
        look->m_SourceRect = s.m_Rect;
        ioFieldChanged = true;
    }
    if ( released && autoAdvance && selected + 1 < count ) select( selected + 1 );

    ImGui::EndPopup();
    return pathChanged;
}

// One state's override: none (falls back to the base look), or any mix of a texture
// path / crop (one or the other), tint, text color and text offset. Returns true when
// the texture path changed (needs ResolveAssets); other edits go to ioFieldChanged.
bool DrawStateLook( std::optional<UIStateLook>& ioLook, Sprite const* inSprite, bool& ioFieldChanged ) noexcept
{
    bool pathChanged = false;
    bool has = ioLook.has_value();
    if ( ImGui::Checkbox( "Override", &has ) )
    {
        ioLook = has ? std::optional<UIStateLook>{ UIStateLook{} } : std::nullopt;
        pathChanged = true; // dropping/adding a texture swap must re-resolve
        ioFieldChanged = true;
    }
    if ( !ioLook ) return pathChanged;
    auto& look = *ioLook;

    static char const* const kModes[]{ "Base", "Texture path", "Source rect (crop)" };
    int mode = !look.m_VirtualPath.empty() ? 1 : look.m_SourceRect ? 2 : 0;
    if ( ImGui::Combo( "Sprite", &mode, kModes, 3 ) )
    {
        look.m_VirtualPath.clear();
        look.m_Texture = nullptr;
        look.m_ResolvedPath.clear();
        look.m_SourceRect.reset();
        if ( mode == 2 )
        {
            auto const size = ( inSprite && inSprite->m_Texture ) ? inSprite->m_Texture->Size() : asge::math::Int2{ 0, 0 };
            look.m_SourceRect = asge::math::Rect{ 0.0f, 0.0f, static_cast<float>( size.x() ), static_cast<float>( size.y() ) };
        }
        pathChanged = true;
        ioFieldChanged = true;
    }
    if ( mode == 1 && DrawAssetPathCombo( "Texture", look.m_VirtualPath, *g_StateKnownTextures ) )
    {
        look.m_Texture = nullptr;
        look.m_ResolvedPath.clear();
        pathChanged = true;
        ioFieldChanged = true;
    }
    if ( mode == 2 && look.m_SourceRect )
    {
        ioFieldChanged |= ImGui::DragFloat2( "Source XY", &look.m_SourceRect->m_X, 1.0f, 0.0f, 0.0f, "%.0f" );
        ioFieldChanged |= ImGui::DragFloat2( "Source WH", &look.m_SourceRect->m_Width, 1.0f, 0.0f, 0.0f, "%.0f" );
    }

    bool tint = look.m_Tint.has_value();
    if ( ImGui::Checkbox( "Tint##on", &tint ) ) { look.m_Tint = tint ? std::optional<asge::graphics::RGBA_Color>{ asge::graphics::RGBA_Color{ 255, 255, 255, 255 } } : std::nullopt; ioFieldChanged = true; }
    if ( look.m_Tint ) { ImGui::SameLine(); ioFieldChanged |= DrawColorField( "##tint", *look.m_Tint ); }

    bool text = look.m_TextColor.has_value();
    if ( ImGui::Checkbox( "Text Color##on", &text ) ) { look.m_TextColor = text ? std::optional<asge::graphics::RGBA_Color>{ asge::graphics::RGBA_Color{ 255, 255, 255, 255 } } : std::nullopt; ioFieldChanged = true; }
    if ( look.m_TextColor ) { ImGui::SameLine(); ioFieldChanged |= DrawColorField( "##textcolor", *look.m_TextColor ); }

    float offset[2]{ look.m_TextOffset.x(), look.m_TextOffset.y() };
    if ( ImGui::DragFloat2( "Text Offset", offset, 0.5f ) ) { look.m_TextOffset = { offset[0], offset[1] }; ioFieldChanged = true; }
    return pathChanged;
}

// Per-state looks of a button/checkbox (see components::UIStateAppearance). "Preview" shows a
// state on the entity in the viewport without play mode; it is runtime-only, undone before every
// save (ClearUIStatePreviews) and reapplied each frame so look edits show live.
// Returns true when a texture path changed; other edits set outFieldChanged.
bool DrawInspector( UIStateAppearance& inAppearance, asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity,
                    std::vector<std::string> const& inKnownTextures, bool& outFieldChanged ) noexcept
{
    namespace sys = asge::game::systems;
    bool pathChanged = false;
    auto const sprite = inRegistry.GetComponent<Sprite>( inEntity );
    Sprite const* spritePtr = sprite ? &sprite.Value().get() : nullptr;
    auto const checkbox = inRegistry.GetComponent<UICheckbox>( inEntity );
    bool const supported = inRegistry.HasComponent<Interactable>( inEntity )
        && ( checkbox || inRegistry.HasComponent<UIButton>( inEntity ) );
    if ( !supported ) ImGui::TextDisabled( "Needs a button or checkbox with an Interactable." );
    if ( !spritePtr ) ImGui::TextDisabled( "No Sprite: only text color/offset apply." );

    static char const* const kPreview[]{ "Off", "Normal", "Hover", "Pressed", "Disabled" };
    int preview = inAppearance.m_Applied ? static_cast<int>( *inAppearance.m_Applied ) + 1 : 0;
    if ( ImGui::Combo( "Preview", &preview, kPreview, 5 ) )
    {
        sys::PreviewUIState( inRegistry, inEntity,
            preview == 0 ? std::nullopt : std::optional<UIState>( static_cast<UIState>( preview - 1 ) ) );
    }
    else if ( inAppearance.m_Applied ) sys::PreviewUIState( inRegistry, inEntity, inAppearance.m_Applied ); // live refresh
    if ( inAppearance.m_Applied ) ImGui::TextDisabled( "Previewing: Sprite/Label show this state, set Off to edit the base." );

    pathChanged |= DrawStateCropPicker( inAppearance,
        inAppearance.m_Applied ? inAppearance.m_BaseTexture : ( spritePtr ? spritePtr->m_Texture : nullptr ),
        static_cast<bool>( checkbox ), outFieldChanged );

    g_StateKnownTextures = &inKnownTextures;
    static char const* const kStates[]{ "Normal", "Hover", "Pressed", "Disabled" };
    auto drawLooks = [&]( std::array<std::optional<UIStateLook>, 4>& inLooks, char const* inPrefix ) noexcept
    {
        for ( std::size_t i = 0; i < 4; ++i )
        {
            char label[32];
            std::snprintf( label, sizeof(label), "%s%s", inPrefix, kStates[i] );
            ImGui::PushID( label );
            if ( ImGui::TreeNode( label ) )
            {
                pathChanged |= DrawStateLook( inLooks[i], spritePtr, outFieldChanged );
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    };
    drawLooks( inAppearance.m_Looks, "" );
    if ( checkbox ) drawLooks( inAppearance.m_CheckedLooks, "Checked " );

    if ( inRegistry.HasComponent<Animator>( inEntity ) )
    {
        bool crops = false;
        for ( auto const* looks : { &inAppearance.m_Looks, &inAppearance.m_CheckedLooks } )
            for ( auto const& l : *looks ) crops |= l && l->m_SourceRect;
        if ( crops ) ImGui::TextColored( ImVec4( 1.0f, 0.75f, 0.2f, 1.0f ), "Crop states are ignored while the Animator drives the crop." );
    }
    return pathChanged;
}

// Switching the layout type replaces m_Layout's whole variant alternative
// (rows/cols reset to that type's defaults); Grid/VStack/HStack then expose
// their own row/column counts. The panel lays out its Hierarchy children (see
// systems::UILayoutSystem), so any child of a non-Absolute panel has its
// position (and, unless its UILayoutItem says otherwise, size) re-derived
// every frame -- editing those on the child itself is overwritten right back.
bool DrawInspector( UIPanel& inPanel ) noexcept
{
    bool changed = DrawColorField( "Background", inPanel.m_Background );
    if ( ImGui::Checkbox( "Border", &inPanel.m_Border ) ) changed = true;
    if ( inPanel.m_Border && DrawColorField( "Border Color", inPanel.m_BorderColor ) ) changed = true;

    // "Per side" state lives in ImGui's storage; with no entry yet it starts ticked only if the values differ
    auto const perSideState = [&]( char const* inKey, bool inDiffer ) noexcept
    {
        auto* storage = ImGui::GetStateStorage();
        ImGuiID const id = ImGui::GetID( inKey );
        int const stored = storage->GetInt( id, -1 );
        bool perSide = stored < 0 ? inDiffer : stored != 0;
        bool const toggled = ImGui::Checkbox( inKey, &perSide );
        if ( toggled ) storage->SetInt( id, perSide ? 1 : 0 );
        return std::pair{ perSide, toggled };
    };
    auto const drawInsets = [&]( char const* inLabel, Insets& ioValue ) noexcept
    {
        ImGui::PushID( inLabel );
        bool const differ = ioValue.m_Left != ioValue.m_Right || ioValue.m_Top != ioValue.m_Bottom || ioValue.m_Left != ioValue.m_Top;
        auto const [perSide, toggled] = perSideState( "Per side", differ );
        if ( toggled && !perSide ) { ioValue = Insets{ ioValue.m_Left, ioValue.m_Left }; changed = true; } // collapse to Left
        if ( perSide )
        {
            float h[2]{ ioValue.m_Left, ioValue.m_Right }, v[2]{ ioValue.m_Top, ioValue.m_Bottom };
            bool const hc = ImGui::DragFloat2( "Left/Right", h, 0.5f, 0.0f, 4096.0f );
            bool const vc = ImGui::DragFloat2( "Top/Bottom", v, 0.5f, 0.0f, 4096.0f );
            if ( hc || vc ) { ioValue = Insets{ h[0], h[1], v[0], v[1] }; changed = true; }
        }
        else
        {
            float all = ioValue.m_Left;
            if ( ImGui::DragFloat( inLabel, &all, 0.5f, 0.0f, 4096.0f ) ) { ioValue = Insets{ all, all }; changed = true; }
        }
        ImGui::PopID();
    };
    ImGui::TextUnformatted( "Margin" );
    drawInsets( "Margin", inPanel.m_Margin );
    ImGui::TextUnformatted( "Padding" );
    drawInsets( "Padding", inPanel.m_Padding );

    {
        ImGui::PushID( "Spacing" );
        auto const [perAxis, toggled] = perSideState( "Per axis", inPanel.m_Spacing.x() != inPanel.m_Spacing.y() );
        if ( toggled && !perAxis ) { inPanel.m_Spacing = { inPanel.m_Spacing.x(), inPanel.m_Spacing.x() }; changed = true; }
        if ( perAxis )
        {
            float v[2]{ inPanel.m_Spacing.x(), inPanel.m_Spacing.y() };
            if ( ImGui::DragFloat2( "Spacing", v, 0.5f, 0.0f, 4096.0f ) ) { inPanel.m_Spacing = { v[0], v[1] }; changed = true; }
        }
        else
        {
            float s = inPanel.m_Spacing.x();
            if ( ImGui::DragFloat( "Spacing", &s, 0.5f, 0.0f, 4096.0f ) ) { inPanel.m_Spacing = { s, s }; changed = true; }
        }
        ImGui::PopID();
    }

    static char const* const kLayoutNames[]{ "Absolute", "Grid", "VStack", "HStack" };
    int layout = static_cast<int>( GetPanelLayout( inPanel ) );
    if ( ImGui::Combo( "Layout", &layout, kLayoutNames, 4 ) )
    {
        switch ( static_cast<PanelLayout>( layout ) )
        {
        case PanelLayout::Absolute: inPanel.m_Layout = LayoutAbsolute{}; break;
        case PanelLayout::Grid:     inPanel.m_Layout = LayoutGrid{}; break;
        case PanelLayout::VStack:   inPanel.m_Layout = LayoutVStack{}; break;
        case PanelLayout::HStack:   inPanel.m_Layout = LayoutHStack{}; break;
        }
        changed = true;
    }

    if ( auto* grid = std::get_if<LayoutGrid>( &inPanel.m_Layout ) )
    {
        if ( ImGui::DragInt( "Rows", &grid->m_Rows, 0.1f, 1, 64 ) ) changed = true;
        if ( ImGui::DragInt( "Columns", &grid->m_Cols, 0.1f, 1, 64 ) ) changed = true;
    }
    else if ( auto* vstack = std::get_if<LayoutVStack>( &inPanel.m_Layout ) )
    {
        if ( ImGui::DragInt( "Rows", &vstack->m_Rows, 0.1f, 1, 64 ) ) changed = true;
    }
    else if ( auto* hstack = std::get_if<LayoutHStack>( &inPanel.m_Layout ) )
    {
        if ( ImGui::DragInt( "Columns", &hstack->m_Cols, 0.1f, 1, 64 ) ) changed = true;
    }

    return changed;
}

// Only meaningful under a UIPanel parent with a non-Absolute layout, but
// addable to any entity (a child can be attached to a panel afterwards).
bool DrawInspector( UILayoutItem& inItem ) noexcept
{
    static char const* const kAlignNames[]{ "Start", "Center", "End" };

    bool changed = ImGui::Checkbox( "Fill X", &inItem.m_FillX );
    if ( ImGui::Checkbox( "Fill Y", &inItem.m_FillY ) ) changed = true;

    int alignX = static_cast<int>( inItem.m_AlignX ), alignY = static_cast<int>( inItem.m_AlignY );
    if ( ImGui::Combo( "Align X", &alignX, kAlignNames, 3 ) )
    {
        inItem.m_AlignX = static_cast<SlotAlign>( alignX );
        changed = true;
    }
    if ( ImGui::Combo( "Align Y", &alignY, kAlignNames, 3 ) )
    {
        inItem.m_AlignY = static_cast<SlotAlign>( alignY );
        changed = true;
    }
    return changed;
}

// One entry per DrawSection<T> call below -- reused to drive "Add
// Component"'s list, since the set of addable types is exactly the set of
// drawable types. Function pointers (not std::function) since every
// closure is capture-less; T is erased here so the array can hold every
// type uniformly.
struct ComponentEntry
{
    char const* m_Name;
    bool (*m_Has)( asge::ecs::Registry&, asge::ecs::Entity ) noexcept;
    void (*m_Add)( asge::ecs::Registry&, asge::ecs::Entity ) noexcept;
    void (*m_Remove)( asge::ecs::Registry&, asge::ecs::Entity ) noexcept;
};

template<typename T>
constexpr ComponentEntry MakeComponentEntry( char const* inName ) noexcept
{
    return ComponentEntry{
        inName,
        []( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
        { return inRegistry.HasComponent<T>( inEntity ); },
        []( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
        {
            T component{};
            inRegistry.AddComponent<T>( inEntity, component );
        },
        []( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
        {
            if ( auto const result = inRegistry.RemoveComponent<T>( inEntity ); !result ) result.LogError();
        }
    };
}

ComponentEntry const kComponentEntries[]{
    MakeComponentEntry<Name>( "Name" ),
    MakeComponentEntry<Transform>( "Transform" ),
    MakeComponentEntry<Velocity>( "Velocity" ),
    MakeComponentEntry<Rigidbody>( "Rigidbody" ),
    MakeComponentEntry<Sprite>( "Sprite" ),
    MakeComponentEntry<RenderInfo>( "RenderInfo" ),
    MakeComponentEntry<Collider>( "Collider" ),
    MakeComponentEntry<Camera>( "Camera" ),
    MakeComponentEntry<AudioSource>( "AudioSource" ),
    MakeComponentEntry<Animator>( "Animator" ),
    MakeComponentEntry<Path>( "Path" ),
    MakeComponentEntry<PathFollow>( "PathFollow" ),
    MakeComponentEntry<UILayoutItem>( "UILayoutItem" ),
    MakeComponentEntry<UIStateAppearance>( "UIStateAppearance" ),
    MakeComponentEntry<NavArea>( "NavArea" ),
    MakeComponentEntry<NavObstacle>( "NavObstacle" ),
};

// Linear scan over kComponentEntries by name -- only ever called once per
// DrawSection<T> per frame (10 entries, 10 sections), not worth a map.
ComponentEntry const* FindComponentEntry( char const* inName ) noexcept
{
    for ( auto const& entry : kComponentEntries )
    {
        if ( std::strcmp( entry.m_Name, inName ) == 0 ) return &entry;
    }
    return nullptr;
}

// Combo of component types inSelected doesn't already have; picking one and
// hitting "Add" default-constructs it onto the entity. Combo selection index
// is a function-local static -- fine here since only one Inspector panel is
// ever drawn at a time (same convention Registry's own internals use).
// Sprite is special-cased: it's the one type whose whole point is naming an
// asset, so it also requires picking one of inKnownTextures up front rather
// than defaulting to a blank, unresolved m_VirtualPath -- see
// editor/AssetBrowser.hpp's KnownTexturePaths for where that list comes from.
// @return True the one frame "Add Component" was actually clicked.
bool DrawAddComponentControl(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity, std::vector<std::string> const& inKnownTextures ) noexcept
{
    char const* missingNames[std::size( kComponentEntries )];
    ComponentEntry const* missingEntries[std::size( kComponentEntries )];
    int missingCount = 0;
    for ( auto const& entry : kComponentEntries )
    {
        if ( !entry.m_Has( inRegistry, inEntity ) )
        {
            missingNames[missingCount] = entry.m_Name;
            missingEntries[missingCount] = &entry;
            ++missingCount;
        }
    }

    if ( missingCount == 0 ) return false;

    static int selected = 0;
    if ( selected >= missingCount ) selected = 0;

    ImGui::Separator();
    ImGui::SetNextItemWidth( 150.0f );
    ImGui::Combo( "##AddComponentType", &selected, missingNames, missingCount );

    if ( std::strcmp( missingNames[selected], "Sprite" ) == 0 )
    {
        if ( inKnownTextures.empty() )
        {
            ImGui::TextDisabled( "No textures loaded yet -- use Load Asset in the Assets panel." );
            return false;
        }

        static int textureIndex = 0;
        if ( textureIndex >= static_cast<int>( inKnownTextures.size() ) ) textureIndex = 0;

        std::vector<char const*> textureNames;
        textureNames.reserve( inKnownTextures.size() );
        for ( auto const& path : inKnownTextures ) textureNames.push_back( path.c_str() );

        ImGui::SetNextItemWidth( 150.0f );
        ImGui::Combo( "##SpriteTexture", &textureIndex, textureNames.data(), static_cast<int>( textureNames.size() ) );
        ImGui::SameLine();
        if ( ImGui::Button( "Add Component" ) )
        {
            Sprite sprite{};
            sprite.m_VirtualPath = inKnownTextures[textureIndex];
            inRegistry.AddComponent<Sprite>( inEntity, sprite );
            (void)inRegistry.GetOrAddComponent<RenderInfo>( inEntity ); // Phase 14: every Sprite gets a RenderInfo, once
            return true;
        }
        return false;
    }

    ImGui::SameLine();
    if ( ImGui::Button( "Add Component" ) )
    {
        missingEntries[selected]->m_Add( inRegistry, inEntity );
        return true;
    }
    return false;
}

// Draws inName's section (if inEntity has a T) under its own ID scope, so
// two component types that happen to use the same field label (e.g. Sprite
// and Collider both have a "Layer") don't collide onto the same ImGui ID
// within the shared Inspector window -- SeparatorText is a label, not an ID
// scope, so without this every widget past the first "Layer" field would
// silently share state with it. The trailing "x" button removes T via
// kComponentEntries' erased m_Remove, looked up by inName rather than
// threading a second template through the call site.
//
// inExtra is forwarded straight to DrawInspector, so a type needing more
// context than just its own component (Sprite/Animation/AudioSource's known-
// paths list, Phase 10) can take it as an extra parameter without this
// template itself knowing anything about that -- overload resolution alone
// picks the right DrawInspector. Whether DrawInspector's return is bool
// (a path-selection change that should trigger ComponentsChanged) or void
// (nothing here needs re-resolving) is likewise detected via decltype
// rather than this template hardcoding which types report one.
// @return True the one frame the "x" button removed T, or DrawInspector
//         reported a change worth re-resolving assets for.
template<typename T, typename... Extra>
bool DrawSection( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity, char const* inName, Extra&&... inExtra ) noexcept
{
    if ( auto r = inRegistry.GetComponent<T>( inEntity ) )
    {
        ImGui::PushID( inName );
        ImGui::SeparatorText( inName );

        // No entry -- a Phase 16 UI component type, never addable/removable
        // through the generic control (see this template's own doc comment
        // above) -- means no "x" at all, rather than dereferencing a null
        // ComponentEntry*.
        if ( ComponentEntry const* entry = FindComponentEntry( inName ) )
        {
            ImGui::SameLine( ImGui::GetWindowWidth() - 30.0f );
            if ( ImGui::SmallButton( "x" ) )
            {
                entry->m_Remove( inRegistry, inEntity );
                ImGui::PopID();
                return true;
            }
        }

        bool changed = false;
        if constexpr ( std::is_same_v<decltype( DrawInspector( r.Value().get(), std::forward<Extra>( inExtra )... ) ), bool> )
        {
            changed = DrawInspector( r.Value().get(), std::forward<Extra>( inExtra )... );
        }
        else
        {
            DrawInspector( r.Value().get(), std::forward<Extra>( inExtra )... );
        }

        ImGui::PopID();
        return changed;
    }
    return false;
}

// Phase 15: true if inEntity itself carries the Disable marker, or any
// entity anywhere in its own subtree does -- independent of whether that
// subtree is currently expanded in the tree, so a collapsed ancestor's row
// still shows the closed-eye hint below without having to open every level
// down to the actually-disabled entity.
bool SubtreeHasDisabled( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
{
    if ( inRegistry.HasComponent<asge::ecs::markers::Disable>( inEntity ) ) return true;

    bool found = false;
    asge::ecs::components::ForEachChild( inRegistry, inEntity, [&]( asge::ecs::Entity inChild )
    {
        if ( !found && SubtreeHasDisabled( inRegistry, inChild ) ) found = true;
    } );
    return found;
}

// A small hand-drawn closed-eye glyph -- no icon font in this project (same
// reasoning as AssetInspector.cpp's transport-control icons): a shallow
// eyelid arc plus two short lashes, distinct enough from an open eye
// (which would have a pupil) at this size. Purely a paint call, not a
// widget -- callers place it themselves, same technique
// PlayPauseIconButton/RewindIconButton use for their own icon body.
void DrawClosedEyeIcon( ImDrawList* inDrawList, ImVec2 inCenter, float inRadius, ImU32 inColor ) noexcept
{
    ImVec2 const left{ inCenter.x - inRadius, inCenter.y };
    ImVec2 const right{ inCenter.x + inRadius, inCenter.y };
    ImVec2 const top{ inCenter.x, inCenter.y - inRadius * 0.6f };
    inDrawList->AddBezierQuadratic( left, top, right, inColor, 1.5f );

    inDrawList->AddLine( left,  ImVec2{ left.x - inRadius * 0.35f,  left.y + inRadius * 0.5f },  inColor, 1.5f );
    inDrawList->AddLine( right, ImVec2{ right.x + inRadius * 0.35f, right.y + inRadius * 0.5f }, inColor, 1.5f );
}

// What a click in the Entities panel asked of the groups this frame. Applied
// after the whole tree is drawn, never mid-walk, since drawing iterates the
// very lists an operation would change.
enum class GroupOpKind { None, NewEmpty, NewWith, MoveTo, RemoveFrom, Delete, Rename };

struct GroupOp
{
    GroupOpKind       m_Kind   = GroupOpKind::None;
    std::size_t       m_Group  = 0;
    asge::ecs::Entity m_Entity = asge::ecs::Entity::Null();
};

struct GroupContext
{
    EntityGroupList&       m_Groups;
    GroupOp                m_Op;
    bool                   m_PromptForName = false; // m_Op needs a name from the Group Name modal first
};

constexpr std::size_t kNoGroup = static_cast<std::size_t>( -1 );

std::size_t FindGroupOf( EntityGroupList const& inGroups, asge::ecs::Entity inEntity ) noexcept
{
    for ( std::size_t i = 0; i < inGroups.size(); ++i )
    {
        auto const& members = inGroups[i].m_Members;
        if ( std::find( members.begin(), members.end(), inEntity ) != members.end() ) return i;
    }
    return kNoGroup;
}

void RemoveFromAllGroups( EntityGroupList& ioGroups, asge::ecs::Entity inEntity ) noexcept
{
    for ( auto& group : ioGroups ) std::erase( group.m_Members, inEntity );
}

// inEntity's parent, or Null() for a top-level entity -- the scope a group it joins must have.
asge::ecs::Entity ParentOf( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
{
    auto const hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inEntity );
    return hierarchy ? hierarchy.Value().get().m_Parent : asge::ecs::Entity::Null();
}

// Draws the groups whose parent is inScope (Null() for the top level), then inChildren that no
// group holds. Defined after DrawGroupNode, which draws a group's members through DrawEntityTreeNode.
void DrawScope(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inScope, std::vector<asge::ecs::Entity> const& inChildren,
    asge::ecs::Entity& ioSelected, EntityListResult& ioResult, GroupContext& ioGroups ) noexcept;

// Phase 13: one row of DrawEntityListPanel's tree, recursing into
// inEntity's own children (if any) via ecs::components::ForEachChild.
// Reports at most one HierarchyAction into ioResult per frame -- New Child/
// Detach/Remove from this row's own context menu, or Reparent if another
// row's drag payload was dropped onto it -- the same "one user gesture per
// frame" assumption InspectorResult's EntityAction already makes. Actually
// executing any of these (CreateEntity, AttachChild/DetachChild,
// DestroyEntityGraph) is deferred to the caller in EditorPanels.cpp, which owns the
// SceneManager this Registry belongs to; mutating the Hierarchy mid-walk
// here would invalidate the child list this recursion is still iterating.
void DrawEntityTreeNode(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity,
    asge::ecs::Entity& ioSelected, EntityListResult& ioResult, GroupContext& ioGroups ) noexcept
{
    auto const hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inEntity );
    bool const isRoot = !hierarchy || hierarchy.Value().get().m_Parent == asge::ecs::Entity::Null();
    bool const hasChildren = hierarchy && hierarchy.Value().get().m_FirstChild != asge::ecs::Entity::Null();

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
    if ( inEntity == ioSelected ) flags |= ImGuiTreeNodeFlags_Selected;
    if ( !hasChildren ) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

    // "##<index>" suffix keeps each row's ImGui ID unique even when two
    // entities share the same (or default, unnamed) display label -- the
    // same class of collision DrawSection's PushID guards against.
    std::string const label = GetEntityLabel( inRegistry, inEntity ) + "##" + std::to_string( inEntity.m_Index );
    // Same pattern DrawGroupNode uses: the open state lives on our side, forced each frame, and the
    // click's result read back, so "Collapse All" can change it without the row being drawn.
    if ( hasChildren ) ImGui::SetNextItemOpen( g_ExpandedEntityNodes.contains( inEntity ), ImGuiCond_Always );
    bool const open = ImGui::TreeNodeEx( label.c_str(), flags );
    if ( hasChildren )
    {
        if ( open ) g_ExpandedEntityNodes.insert( inEntity );
        else g_ExpandedEntityNodes.erase( inEntity );
    }

    // Phase 15: shown for this row's own Disable marker, or any descendant's
    // -- so a disabled entity N levels deep still surfaces up through every
    // collapsed ancestor above it, not just its own row.
    if ( SubtreeHasDisabled( inRegistry, inEntity ) )
    {
        ImVec2 const rowMin = ImGui::GetItemRectMin();
        ImVec2 const rowMax = ImGui::GetItemRectMax();
        ImVec2 const eyeCenter{ ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 18.0f, ( rowMin.y + rowMax.y ) * 0.5f };
        DrawClosedEyeIcon( ImGui::GetWindowDrawList(), eyeCenter, 6.0f, ImGui::GetColorU32( ImGuiCol_TextDisabled ) );
    }

    // OpenOnArrow means a click on the label itself (not the arrow) reaches
    // here without also toggling open/closed -- exactly "select this row".
    if ( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) ioSelected = inEntity;

    if ( ImGui::BeginDragDropSource() )
    {
        ImGui::SetDragDropPayload( "ASGE_ENTITY", &inEntity, sizeof( inEntity ) );
        ImGui::TextUnformatted( label.c_str() );
        ImGui::EndDragDropSource();
    }
    if ( ImGui::BeginDragDropTarget() )
    {
        // Cycle/no-op guards (dropping onto itself, onto one of its own
        // descendants, or to where it already is) live in AttachChild
        // itself -- not duplicated here, the drop always just reports the
        // gesture and lets the caller's AttachChild call decide.
        if ( auto const* payload = ImGui::AcceptDragDropPayload( "ASGE_ENTITY" ) )
        {
            asge::ecs::Entity dragged;
            std::memcpy( &dragged, payload->Data, sizeof( dragged ) );
            ioResult.m_Action = HierarchyAction::Reparent;
            ioResult.m_Target = dragged;
            ioResult.m_NewParent = inEntity;
        }
        ImGui::EndDragDropTarget();
    }

    if ( ImGui::BeginPopupContextItem() )
    {
        {
            // An entity can only join a group of its own scope: a top-level entity a
            // top-level group, a child a group under that same parent.
            auto const parent = hierarchy ? hierarchy.Value().get().m_Parent : asge::ecs::Entity::Null();
            if ( ImGui::BeginMenu( "Move to Group" ) )
            {
                bool listed = false;
                for ( std::size_t i = 0; i < ioGroups.m_Groups.size(); ++i )
                {
                    if ( ioGroups.m_Groups[i].m_Parent != parent ) continue;
                    listed = true;
                    std::string const item = ioGroups.m_Groups[i].m_Name + "##move" + std::to_string( i );
                    if ( ImGui::MenuItem( item.c_str() ) ) ioGroups.m_Op = { GroupOpKind::MoveTo, i, inEntity };
                }
                if ( listed ) ImGui::Separator();
                if ( ImGui::MenuItem( "New Group..." ) )
                {
                    ioGroups.m_Op = { GroupOpKind::NewWith, 0, inEntity };
                    ioGroups.m_PromptForName = true;
                }
                ImGui::EndMenu();
            }
            bool const grouped = FindGroupOf( ioGroups.m_Groups, inEntity ) != kNoGroup;
            if ( ImGui::MenuItem( "Remove from Group", nullptr, false, grouped ) )
                ioGroups.m_Op = { GroupOpKind::RemoveFrom, 0, inEntity };
            if ( hasChildren && ImGui::MenuItem( "New Child Group..." ) )
            {
                ioGroups.m_Op = { GroupOpKind::NewEmpty, 0, inEntity }; // scoped to this entity's children
                ioGroups.m_PromptForName = true;
            }
            ImGui::Separator();
        }
        if ( ImGui::MenuItem( "New Child" ) )
        {
            ioResult.m_Action = HierarchyAction::NewChild;
            ioResult.m_Target = inEntity;
        }
        if ( ImGui::MenuItem( "Detach", nullptr, false, !isRoot ) )
        {
            ioResult.m_Action = HierarchyAction::Detach;
            ioResult.m_Target = inEntity;
        }
        if ( ImGui::MenuItem( "Remove" ) )
        {
            ioResult.m_Action = HierarchyAction::Remove;
            ioResult.m_Target = inEntity;
        }
        ImGui::EndPopup();
    }

    if ( open && hasChildren )
    {
        // Snapshotted up front, not walked live -- ioResult's action (if any
        // gets set this frame) is only applied by the caller after this
        // whole tree finishes drawing, so the Hierarchy itself never
        // changes mid-recursion; this is just ForEachChild's own contract
        // (safe to reparent/detach the entity currently being visited, not
        // safe to assume its sibling links survive an arbitrary mutation).
        std::vector<asge::ecs::Entity> children;
        asge::ecs::components::ForEachChild(
            inRegistry, inEntity, [&]( asge::ecs::Entity inChild ) { children.push_back( inChild ); } );
        DrawScope( inRegistry, inEntity, children, ioSelected, ioResult, ioGroups );
    }
    if ( open && hasChildren ) ImGui::TreePop();
}

// One group folder of DrawEntityListPanel: its members as ordinary tree rows
// underneath, a drop target for rows dragged onto it, and its own menu.
void DrawGroupNode(
    asge::ecs::Registry& inRegistry, EntityGroup& ioGroup, std::size_t inIndex,
    asge::ecs::Entity& ioSelected, EntityListResult& ioResult, GroupContext& ioGroups ) noexcept
{
    // The folder's open state lives in the group; forcing it each frame and
    // reading back what the click made of it keeps the two in step.
    ImGui::SetNextItemOpen( ioGroup.m_Open, ImGuiCond_Always );
    std::string const label =
        ioGroup.m_Name + " (" + std::to_string( ioGroup.m_Members.size() ) + ")##group" + std::to_string( inIndex );
    ioGroup.m_Open = ImGui::TreeNodeEx( label.c_str(), ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth );

    if ( ImGui::BeginDragDropTarget() )
    {
        if ( auto const* payload = ImGui::AcceptDragDropPayload( "ASGE_ENTITY" ) )
        {
            asge::ecs::Entity dragged;
            std::memcpy( &dragged, payload->Data, sizeof( dragged ) );
            ioGroups.m_Op = { GroupOpKind::MoveTo, inIndex, dragged };
        }
        ImGui::EndDragDropTarget();
    }

    if ( ImGui::BeginPopupContextItem() )
    {
        if ( ImGui::MenuItem( "Rename..." ) )
        {
            ioGroups.m_Op = { GroupOpKind::Rename, inIndex, asge::ecs::Entity::Null() };
            ioGroups.m_PromptForName = true;
        }
        if ( ImGui::MenuItem( "Delete Group" ) ) ioGroups.m_Op = { GroupOpKind::Delete, inIndex, asge::ecs::Entity::Null() };
        ImGui::EndPopup();
    }

    if ( !ioGroup.m_Open ) return;

    auto const members = ioGroup.m_Members; // copied: drawing a row may queue, never apply, a change
    for ( auto member : members ) DrawEntityTreeNode( inRegistry, member, ioSelected, ioResult, ioGroups );
    ImGui::TreePop();
}

void DrawScope(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inScope, std::vector<asge::ecs::Entity> const& inChildren,
    asge::ecs::Entity& ioSelected, EntityListResult& ioResult, GroupContext& ioGroups ) noexcept
{
    for ( std::size_t i = 0; i < ioGroups.m_Groups.size(); ++i )
    {
        if ( ioGroups.m_Groups[i].m_Parent == inScope )
            DrawGroupNode( inRegistry, ioGroups.m_Groups[i], i, ioSelected, ioResult, ioGroups );
    }
    for ( auto child : inChildren )
    {
        if ( FindGroupOf( ioGroups.m_Groups, child ) == kNoGroup )
            DrawEntityTreeNode( inRegistry, child, ioSelected, ioResult, ioGroups );
    }
}

}

// Declared in Inspector.hpp (Phase 16) so UIElementModals.cpp's Create UI Element modal
// can reuse the exact same widget for its Font Path field, not a second,
// hand-typed one -- see the header doc comment for the shape/behavior.
bool DrawAssetPathCombo( char const* inLabel, std::string& ioPath, std::vector<std::string> const& inKnownPaths ) noexcept
{
    std::vector<char const*> items;
    items.reserve( inKnownPaths.size() + 1 );
    items.push_back( "None" );
    for ( auto const& path : inKnownPaths ) items.push_back( path.c_str() );

    int current = 0;
    for ( std::size_t i = 0; i < inKnownPaths.size(); ++i )
    {
        if ( inKnownPaths[i] == ioPath ) { current = static_cast<int>( i ) + 1; break; }
    }

    if ( !ImGui::Combo( inLabel, &current, items.data(), static_cast<int>( items.size() ) ) ) return false;

    ioPath = current == 0 ? std::string{} : inKnownPaths[current - 1];
    return true;
}

std::string ClipNameFromPath( std::string const& inPath ) noexcept
{
    constexpr std::string_view kMarker = "_clip_";
    auto const stem = std::filesystem::path( inPath ).stem().string();
    auto const pos = stem.find( kMarker );
    return pos != std::string::npos && pos + kMarker.size() < stem.size() ? stem.substr( pos + kMarker.size() ) : stem;
}

bool DrawClipCombo( char const* inLabel, std::string& ioPath, std::vector<std::string> const& inKnownClips ) noexcept
{
    std::vector<std::string> labels;
    labels.reserve( inKnownClips.size() );
    for ( auto const& path : inKnownClips )
    {
        auto name = ClipNameFromPath( path );
        auto const taken = std::count_if( inKnownClips.begin(), inKnownClips.end(),
            [&]( std::string const& other ) { return ClipNameFromPath( other ) == name; } );
        labels.push_back( taken > 1 ? name + "  [" + path + "]" : name );
    }

    std::vector<char const*> items;
    items.reserve( labels.size() + 1 );
    items.push_back( "None" );
    for ( auto const& label : labels ) items.push_back( label.c_str() );

    int current = 0;
    for ( std::size_t i = 0; i < inKnownClips.size(); ++i )
    {
        if ( inKnownClips[i] == ioPath ) { current = static_cast<int>( i ) + 1; break; }
    }

    if ( !ImGui::Combo( inLabel, &current, items.data(), static_cast<int>( items.size() ) ) ) return false;

    ioPath = current == 0 ? std::string{} : inKnownClips[current - 1];
    return true;
}

// inEntity's Name::m_Name if it has one and it's non-empty, else "Entity #N"
// ("Button #N"/"Label #N" for a UIButton/UILabel entity, Phase 16 -- checked
// in that order since a Button's own caption text also carries a UILabel) --
// used for both the entity list and the inspector header, so the two panels
// never disagree about what to call an entity. Declared in Inspector.hpp
// (Phase 14) so AssetBrowser.cpp's "Attach To" submenu can label entities
// the same way.
std::string GetEntityLabel( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept
{
    auto const displayId = GetOrAssignDisplayId( inEntity ); // always assigned, even if Name ends up used instead
    if ( auto r = inRegistry.GetComponent<Name>( inEntity ); r && !r.Value().get().m_Name.empty() )
    {
        return r.Value().get().m_Name;
    }

    char const* prefix = "Entity";
    if ( inRegistry.HasComponent<UIButton>( inEntity ) ) prefix = "Button";
    else if ( inRegistry.HasComponent<UICheckbox>( inEntity ) ) prefix = "Checkbox";
    else if ( inRegistry.HasComponent<UISlider>( inEntity ) ) prefix = "Slider";
    else if ( inRegistry.HasComponent<UIProgressBar>( inEntity ) ) prefix = "ProgressBar";
    else if ( inRegistry.HasComponent<UIPanel>( inEntity ) ) prefix = "Panel";
    else if ( inRegistry.HasComponent<UILabel>( inEntity ) ) prefix = "Label";

    char buf[32];
    std::snprintf( buf, sizeof(buf), "%s #%u", prefix, displayId );
    return buf;
}

void ResetEntityDisplayIds() noexcept
{
    g_EntityDisplayIds.clear();
    g_NextEntityDisplayId = 0;
}

EntityListResult DrawEntityListPanel(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity& ioSelected, bool inHasProject,
    EntityGroupList& ioGroups, DockLayout& ioDock, bool inCreateGroup, bool inCollapseAll,
    std::vector<AdditiveSceneEntities> const& inAdditive ) noexcept
{
    // Which group operation the open Group Name modal will apply once it gets a name.
    static GroupOp s_NameOp;
    static char    s_NameBuffer[64] = "";

    EntityListResult result;

    // Wide enough for the widest toolbar row; long entity names scroll instead of clipping.
    float const minWidth = ButtonRowWidth( { "Create Entity", "Create UI Element" } );
    BeginDocked( "Entities", ioDock.m_LeftWidth, ioDock.m_RightWidth, minWidth, false,
                 ImGuiWindowFlags_HorizontalScrollbar );
    if ( !inHasProject ) ImGui::BeginDisabled();
    result.m_CreateClicked = ImGui::Button( "Create Entity" );
    ImGui::SameLine();
    // Phase 16: the actual Button/Label construction goes through UIElementModals.cpp's
    // Type Selection -> Creation modal flow (UI::CreateButton/CreateLabel),
    // not here -- this panel only reports the click, same division of labor
    // as "Create Entity" itself.
    result.m_CreateUIElementClicked = ImGui::Button( "Create UI Element" );
    result.m_CreatePathClicked = ImGui::Button( "Create Path" );
    ImGui::SameLine();
    bool const createGroupClicked = ImGui::Button( "Create Group" ) || ( inCreateGroup && inHasProject );
    if ( !inHasProject ) ImGui::EndDisabled();

    // Closes every group folder and every expanded entity row, including ones hidden inside a closed parent.
    if ( ImGui::Button( "Collapse All" ) || inCollapseAll )
    {
        g_ExpandedEntityNodes.clear();
        for ( auto& group : ioGroups ) group.m_Open = false;
    }
    ImGui::Separator();

    // Root entities only (no Hierarchy, or one with no parent) -- every
    // other entity is reached recursively, as some root's descendant,
    // through DrawEntityTreeNode's own ForEachChild walk. AllEntities() is a
    // raw storage-slot scan (ascending Entity::m_Index), not creation order
    // -- listing roots in that order let a newly created one land in a low,
    // just-freed slot and appear above older ones instead of after them.
    // Sorted by the same creation-order id GetEntityLabel's numbering is
    // built on instead.
    auto entities = inRegistry.AllEntities();
    std::unordered_set<asge::ecs::Entity> additiveEntities;
    for ( auto const& scene : inAdditive ) additiveEntities.insert( scene.m_Entities.begin(), scene.m_Entities.end() );
    std::erase_if( entities, [&]( asge::ecs::Entity inE ) { return additiveEntities.contains( inE ); } );

    std::vector<asge::ecs::Entity> roots;
    for ( auto entity : entities )
    {
        auto const hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( entity );
        if ( !hierarchy || hierarchy.Value().get().m_Parent == asge::ecs::Entity::Null() ) roots.push_back( entity );
    }
    std::sort( roots.begin(), roots.end(), []( asge::ecs::Entity inA, asge::ecs::Entity inB ) noexcept
    {
        return GetOrAssignDisplayId( inA ) < GetOrAssignDisplayId( inB );
    } );

    // A group whose parent is gone, or a member that was deleted or moved under another
    // parent, no longer belongs -- drop it rather than show a stale row.
    std::unordered_set<asge::ecs::Entity> const alive( entities.begin(), entities.end() );
    std::erase_if( ioGroups, [&]( EntityGroup const& inGroup )
    {
        return inGroup.m_Parent != asge::ecs::Entity::Null() && !alive.contains( inGroup.m_Parent );
    } );
    for ( auto& group : ioGroups )
    {
        std::erase_if( group.m_Members, [&]( asge::ecs::Entity inE )
        {
            return !alive.contains( inE ) || ParentOf( inRegistry, inE ) != group.m_Parent;
        } );
    }

    GroupContext groupCtx{ ioGroups, {}, false };
    if ( createGroupClicked )
    {
        groupCtx.m_Op = { GroupOpKind::NewEmpty, 0, asge::ecs::Entity::Null() };
        groupCtx.m_PromptForName = true;
    }

    DrawScope( inRegistry, asge::ecs::Entity::Null(), roots, ioSelected, result, groupCtx );

    // Additive scenes are context, not editable here: listed flat, never selectable.
    for ( auto const& scene : inAdditive )
    {
        std::string const header = scene.m_Name + " (additive, read-only)";
        ImGui::PushID( scene.m_Name.c_str() );
        if ( ImGui::CollapsingHeader( header.c_str() ) )
        {
            for ( auto entity : scene.m_Entities )
            {
                auto const name = inRegistry.GetComponent<asge::game::components::Name>( entity );
                std::string const label = name && !name.Value().get().m_Name.empty()
                    ? name.Value().get().m_Name : "Entity " + std::to_string( entity.m_Index );
                ImGui::TextDisabled( "%s", label.c_str() );
            }
        }
        ImGui::PopID();
    }

    // Applied only now that nothing is iterating the groups any more.
    auto const& op = groupCtx.m_Op;
    switch ( op.m_Kind )
    {
    case GroupOpKind::MoveTo:
        if ( op.m_Group < ioGroups.size() && alive.contains( op.m_Entity )
          && ParentOf( inRegistry, op.m_Entity ) == ioGroups[op.m_Group].m_Parent )
        {
            RemoveFromAllGroups( ioGroups, op.m_Entity );
            ioGroups[op.m_Group].m_Members.push_back( op.m_Entity );
            result.m_GroupsChanged = true;
        }
        break;
    case GroupOpKind::RemoveFrom:
        RemoveFromAllGroups( ioGroups, op.m_Entity );
        result.m_GroupsChanged = true;
        break;
    case GroupOpKind::Delete:
        if ( op.m_Group < ioGroups.size() )
        {
            ioGroups.erase( ioGroups.begin() + static_cast<std::ptrdiff_t>( op.m_Group ) );
            result.m_GroupsChanged = true;
        }
        break;
    default:
        break;
    }

    // The name prompt is opened here, at the window's own ID level -- opening it from
    // inside a row's popup would hash to a different ID than BeginPopupModal below.
    if ( groupCtx.m_PromptForName )
    {
        s_NameOp = groupCtx.m_Op;
        if ( s_NameOp.m_Kind == GroupOpKind::Rename && s_NameOp.m_Group < ioGroups.size() )
            std::snprintf( s_NameBuffer, sizeof( s_NameBuffer ), "%s", ioGroups[s_NameOp.m_Group].m_Name.c_str() );
        else
            std::snprintf( s_NameBuffer, sizeof( s_NameBuffer ), "%s", "New Group" );
        ImGui::OpenPopup( "Group Name" );
    }

    if ( ImGui::BeginPopupModal( "Group Name", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
    {
        if ( ImGui::IsWindowAppearing() ) ImGui::SetKeyboardFocusHere();
        bool const submitted = ImGui::InputText( "##GroupName", s_NameBuffer, sizeof( s_NameBuffer ), ImGuiInputTextFlags_EnterReturnsTrue );

        bool const canApply = s_NameBuffer[0] != '\0';
        if ( !canApply ) ImGui::BeginDisabled();
        bool const okClicked = ImGui::Button( "OK" );
        if ( !canApply ) ImGui::EndDisabled();
        ImGui::SameLine();
        bool const cancelled = ImGui::Button( "Cancel" );

        if ( canApply && ( submitted || okClicked ) )
        {
            switch ( s_NameOp.m_Kind )
            {
            case GroupOpKind::NewEmpty: // m_Entity is the parent whose children it holds, Null() for the top level
                if ( s_NameOp.m_Entity == asge::ecs::Entity::Null() || alive.contains( s_NameOp.m_Entity ) )
                    ioGroups.push_back( EntityGroup{ s_NameBuffer, {}, true, s_NameOp.m_Entity } );
                break;
            case GroupOpKind::NewWith:
                if ( alive.contains( s_NameOp.m_Entity ) )
                {
                    auto const parent = ParentOf( inRegistry, s_NameOp.m_Entity );
                    RemoveFromAllGroups( ioGroups, s_NameOp.m_Entity );
                    ioGroups.push_back( EntityGroup{ s_NameBuffer, { s_NameOp.m_Entity }, true, parent } );
                }
                break;
            case GroupOpKind::Rename:
                if ( s_NameOp.m_Group < ioGroups.size() ) ioGroups[s_NameOp.m_Group].m_Name = s_NameBuffer;
                break;
            default:
                break;
            }
            result.m_GroupsChanged = true;
            ImGui::CloseCurrentPopup();
        }
        else if ( cancelled )
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::End();

    return result;
}

InspectorResult DrawInspectorPanel(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSelected,
    std::vector<std::string> const& inKnownTextures,
    std::vector<std::string> const& inKnownAudio,
    std::vector<std::string> const& inKnownFonts,
    WaypointEditState& ioWaypointEdit,
    ColliderDrawState& ioColliderDraw, CollisionLayerNames* ioLayers, DockLayout* ioDock ) noexcept
{
    bool const inEmbedded = ioDock == nullptr;
    if ( inEmbedded && inSelected == asge::ecs::Entity::Null() ) return {};

    // Fixed label column sized to the longest widget label drawn here, so a
    // narrow panel shrinks the widgets instead of truncating labels.
    float const labelColumn = ImGui::CalcTextSize( "Thumb Pressed Color" ).x + ImGui::GetStyle().ItemInnerSpacing.x;
    if ( !inEmbedded )
    {
        float const minWidth = std::max(
            labelColumn + kMinWidgetWidth + ImGui::GetStyle().WindowPadding.x * 2.0f,
            ButtonRowWidth( { "Duplicate", "Save as Prefab", "Delete" } ) );
        BeginDocked( "Inspector", ioDock->m_RightWidth, ioDock->m_LeftWidth, minWidth, true );
        // Drawn even with nothing selected, so the viewport keeps its width across selection changes.
        if ( inSelected == asge::ecs::Entity::Null() )
        {
            ImGui::TextDisabled( "No entity selected" );
            ImGui::End();
            return {};
        }
        ImGui::PushItemWidth( -labelColumn );
    }

    EntityAction action = EntityAction::None;

    // Two independent accumulators (bitwise-OR, not ||, so every section
    // still draws even once one reports a change -- short-circuiting would
    // skip the rest of the entity's components for the remainder of this
    // frame). componentsChanged keeps its original, narrow meaning (Add/
    // Remove plus an asset-path selection change) and still drives
    // EntityAction::ComponentsChanged/ResolveAssets exactly as before;
    // fieldChanged (Phase 11) is fed by every section regardless of type,
    // for InspectorResult::m_FieldChanged -- see its own doc comment for
    // why the two can't just be the same signal.
    bool componentsChanged = false;
    bool fieldChanged = false;

    // Phase 15: this entity's own Disable marker only, not the inherited
    // Registry::IsDisabled() effective state -- a child of a disabled
    // ancestor has nothing of its own to toggle here (the (inherited) hint
    // below covers that case instead). Recursively disabling children isn't
    // this checkbox's job either: IsDisabled() already walks up through
    // Hierarchy::m_Parent on its own, so a subtree root's Disable alone is
    // enough for every descendant to already read as disabled.
    bool ownDisable = inRegistry.HasComponent<asge::ecs::markers::Disable>( inSelected );
    if ( ImGui::Checkbox( "Disabled", &ownDisable ) )
    {
        if ( ownDisable )
        {
            inRegistry.DisableEntity( inSelected );
        }
        else if ( auto const result = inRegistry.RemoveComponent<asge::ecs::markers::Disable>( inSelected ); !result )
        {
            result.LogError();
        }
        fieldChanged = true;
    }
    else if ( !ownDisable && inRegistry.IsDisabled( inSelected ) )
    {
        ImGui::SameLine();
        ImGui::TextDisabled( "(inherited from parent)" );
    }

    ImGui::Text( "%s", GetEntityLabel( inRegistry, inSelected ).c_str() );

    // Phase 13: read-only -- reparenting happens through the Entities tree's
    // drag-and-drop/context menu, not here.
    if ( auto const hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inSelected );
         hierarchy && hierarchy.Value().get().m_Parent != asge::ecs::Entity::Null() )
    {
        ImGui::TextDisabled( "Parent: %s", GetEntityLabel( inRegistry, hierarchy.Value().get().m_Parent ).c_str() );
    }

    if ( !inEmbedded )
    {
        if ( ImGui::Button( "Duplicate" ) ) action = EntityAction::Duplicate;
        ImGui::SameLine();
        if ( ImGui::Button( "Save as Prefab" ) ) action = EntityAction::SaveAsPrefab;
        ImGui::SameLine();
    }
    if ( ImGui::Button( "Delete" ) ) action = EntityAction::Delete;

    ImGui::Separator();

    bool const nameChanged = DrawSection<Name>( inRegistry, inSelected, "Name" );
    fieldChanged |= nameChanged;
    bool const transformChanged = DrawSection<Transform>( inRegistry, inSelected, "Transform" );
    fieldChanged |= transformChanged;
    bool const velocityChanged = DrawSection<Velocity>( inRegistry, inSelected, "Velocity" );
    fieldChanged |= velocityChanged;
    bool const rigidbodyChanged = DrawSection<Rigidbody>( inRegistry, inSelected, "Rigidbody" );
    fieldChanged |= rigidbodyChanged;
    bool spriteRectChanged = false;
    bool const spriteChanged = DrawSection<Sprite>( inRegistry, inSelected, "Sprite", inKnownTextures, SpriteCropOwnedByAnimator( inRegistry, inSelected ), spriteRectChanged );
    componentsChanged |= spriteChanged; fieldChanged |= spriteChanged || spriteRectChanged;
    bool const renderInfoChanged = DrawSection<RenderInfo>(
        inRegistry, inSelected, "RenderInfo", ParentOf( inRegistry, inSelected ) != asge::ecs::Entity::Null() );
    fieldChanged |= renderInfoChanged;
    bool layersChanged = false;
    bool const colliderChanged = DrawSection<Collider>(
        inRegistry, inSelected, "Collider", inSelected, ioColliderDraw, ioLayers, layersChanged );
    fieldChanged |= colliderChanged;
    bool const cameraChanged = DrawSection<Camera>( inRegistry, inSelected, "Camera" );
    fieldChanged |= cameraChanged;
    bool const audioChanged = DrawSection<AudioSource>( inRegistry, inSelected, "AudioSource", inKnownAudio );
    componentsChanged |= audioChanged; fieldChanged |= audioChanged;
    bool const animationChanged = DrawSection<Animator>( inRegistry, inSelected, "Animator" );
    componentsChanged |= animationChanged; fieldChanged |= animationChanged;
    bool const pathChanged = DrawSection<Path>( inRegistry, inSelected, "Path", inSelected, ioWaypointEdit );
    fieldChanged |= pathChanged;
    bool const pathFollowChanged = DrawSection<PathFollow>( inRegistry, inSelected, "PathFollow", inRegistry, inSelected );
    fieldChanged |= pathFollowChanged;

    // Phase 16: UIRect/Interactable/UIButton/UILabel -- view/edit-only, see
    // DrawSection's own "no entry -> no remove button" fallback above for why
    // these never get an "x" the way every section before this does.
    bool const uiRectChanged = DrawSection<UIRect>( inRegistry, inSelected, "UIRect", inRegistry, inSelected );
    fieldChanged |= uiRectChanged;
    bool const interactableChanged = DrawSection<Interactable>( inRegistry, inSelected, "Interactable" );
    fieldChanged |= interactableChanged;
    bool const uiButtonChanged = DrawSection<UIButton>( inRegistry, inSelected, "UIButton" );
    fieldChanged |= uiButtonChanged;
    bool const uiLabelChanged = DrawSection<UILabel>( inRegistry, inSelected, "UILabel", inKnownFonts );
    componentsChanged |= uiLabelChanged; fieldChanged |= uiLabelChanged;
    // Phase 17: UICheckbox/UISlider/UIPanel are view/edit-only like the above;
    // UILayoutItem is the exception -- optional per child, so it does get the
    // generic Add/Remove entry.
    bool const uiCheckboxChanged = DrawSection<UICheckbox>( inRegistry, inSelected, "UICheckbox" );
    fieldChanged |= uiCheckboxChanged;
    bool const uiSliderChanged = DrawSection<UISlider>( inRegistry, inSelected, "UISlider" );
    fieldChanged |= uiSliderChanged;
    bool const uiProgressBarChanged = DrawSection<UIProgressBar>( inRegistry, inSelected, "UIProgressBar" );
    fieldChanged |= uiProgressBarChanged;
    bool const uiPanelChanged = DrawSection<UIPanel>( inRegistry, inSelected, "UIPanel" );
    fieldChanged |= uiPanelChanged;
    bool uiStateFieldChanged = false;
    bool const uiStateChanged = DrawSection<UIStateAppearance>(
        inRegistry, inSelected, "UIStateAppearance", inRegistry, inSelected, inKnownTextures, uiStateFieldChanged );
    componentsChanged |= uiStateChanged; fieldChanged |= uiStateChanged || uiStateFieldChanged;
    bool const uiLayoutItemChanged = DrawSection<UILayoutItem>( inRegistry, inSelected, "UILayoutItem" );
    fieldChanged |= uiLayoutItemChanged;

    InspectorResult fit; // the prefab editor offers no fitting
    bool const navAreaChanged = DrawSection<NavArea>(
        inRegistry, inSelected, "NavArea", inEmbedded ? nullptr : &fit,
        inRegistry.HasComponent<Sprite>( inSelected ), inKnownTextures );
    fieldChanged |= navAreaChanged || fit.m_NavFit != InspectorResult::NavFit::None;
    bool const navObstacleChanged = DrawSection<NavObstacle>( inRegistry, inSelected, "NavObstacle" );
    fieldChanged |= navObstacleChanged;

    bool const addComponentClicked = DrawAddComponentControl( inRegistry, inSelected, inKnownTextures );
    componentsChanged |= addComponentClicked; fieldChanged |= addComponentClicked;

    if ( !inEmbedded )
    {
        ImGui::PopItemWidth();
        ImGui::End();
    }

    if ( action == EntityAction::None && componentsChanged ) action = EntityAction::ComponentsChanged;
    return { action, fieldChanged || action != EntityAction::None, layersChanged, fit.m_NavFit, fit.m_NavFitImage };
}
