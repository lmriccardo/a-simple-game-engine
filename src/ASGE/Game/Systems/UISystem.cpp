#include "UISystem.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <tuple>
#include <variant>

#include <ASGE/Core/ECS/Hierarchy.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/UI/UIButton.hpp>
#include <ASGE/Game/Components/UI/UICheckbox.hpp>
#include <ASGE/Game/Components/UI/UISlider.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Game/Components/UI/UILayoutItem.hpp>
#include <ASGE/Game/Components/UI/UIPanel.hpp>
#include <ASGE/Game/Components/UI/UIStateAppearance.hpp>
#include <ASGE/Game/Components/Animator.hpp>
#include <ASGE/Game/Components/UI/UIDebugOverlay.hpp>
#include <ASGE/Core/Time/Time.hpp>
#include <ASGE/Game/Components/UI/Common.hpp>
#include <ASGE/Game/Resources/HitEntry.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>

namespace
{

using namespace asge::game;
using namespace asge::ecs;
using InteractableComponents = std::tuple<
    asge::game::components::UIButton, asge::game::components::UICheckbox,
    asge::game::components::UISlider>;

/**
 * @brief Fallback for interactable components with no click behavior.
 *
 * Does nothing.
 */
template<typename T>
void ResolveInteractionsImpl( 
    [[maybe_unused]]    Registry& inReg, 
    [[maybe_unused]]    Entity inEntity, 
    [[maybe_unused]]    T& ) noexcept {}

/**
 * @brief Emits the button's click signal.
 */
void ResolveInteractionsImpl( 
    [[maybe_unused]] Registry& inReg, [[maybe_unused]] Entity inEntity, 
    [[maybe_unused]] asge::game::components::UIButton& inButton ) noexcept
{
    inButton.m_OnClick.Emit();
}

/**
 * @brief Flips the checkbox and emits its toggle signal with the new state.
 */
void ResolveInteractionsImpl( 
    [[maybe_unused]] Registry& inReg, [[maybe_unused]] Entity inEntity, 
    asge::game::components::UICheckbox& inCheckbox ) noexcept
{
    inCheckbox.m_Checked = !inCheckbox.m_Checked;
    inCheckbox.m_OnToggled.Emit(inCheckbox.m_Checked);
}

/**
 * @brief Applies ResolveInteractionsImpl to each interactable component the entity has.
 *
 * Walks InteractableComponents by index.
 */
template<std::size_t... Is>
void ResolveInteractionsImpl( 
    Registry& inReg, Entity inEntity, std::index_sequence<Is...> ) noexcept
{
    (
        [&]()
        {
            using ComponentType = std::tuple_element_t<Is, InteractableComponents>;
            if ( auto c = inReg.GetComponent<ComponentType>(inEntity) )
            {
                ResolveInteractionsImpl( inReg, inEntity, c.Value().get() );
            }
        }(), ...
    );
}

/**
 * @brief Runs a clicked entity's component click behavior.
 *
 * Covers every type in InteractableComponents (button, checkbox, slider).
 */
void ResolveInteractions( Registry& inReg, Entity inEntity ) noexcept
{
    static constexpr std::size_t N = std::tuple_size_v<InteractableComponents>;
    ResolveInteractionsImpl( inReg, inEntity, std::make_index_sequence<N>{} );
};

/**
 * @brief Size of each of inCount equal slots across inExtent.
 *
 * inGap separates neighbours; the result is never negative.
 */
float SlotExtent( float inExtent, int inCount, float inGap ) noexcept
{
    return std::max( 0.0f, ( inExtent - inGap * static_cast<float>( inCount - 1 ) ) / static_cast<float>( inCount ) );
}

/**
 * @brief The inIndex-th cell of a Grid layout, row by row.
 *
 * Nullopt if either dimension is non-positive or inIndex is past the last cell.
 */
std::optional<asge::math::Rect> SlotRect(
    asge::game::components::LayoutGrid const& inGrid, std::size_t inIndex,
    asge::math::Float2 inSize, asge::math::Float2 inGap ) noexcept
{
    if ( inGrid.m_Rows <= 0 || inGrid.m_Cols <= 0 ) return std::nullopt;
    if ( inIndex >= static_cast<std::size_t>( inGrid.m_Rows ) * static_cast<std::size_t>( inGrid.m_Cols ) )
        return std::nullopt;

    float const w = SlotExtent( inSize.x(), inGrid.m_Cols, inGap.x() );
    float const h = SlotExtent( inSize.y(), inGrid.m_Rows, inGap.y() );
    auto const cols = static_cast<std::size_t>( inGrid.m_Cols );
    return asge::math::Rect{
        static_cast<float>( inIndex % cols ) * ( w + inGap.x() ),
        static_cast<float>( inIndex / cols ) * ( h + inGap.y() ), w, h };
}

/**
 * @brief The inIndex-th row of a VStack layout, spanning the full width.
 *
 * Nullopt if inIndex is past the last row.
 */
std::optional<asge::math::Rect> SlotRect(
    asge::game::components::LayoutVStack const& inVstack, std::size_t inIndex,
    asge::math::Float2 inSize, asge::math::Float2 inGap ) noexcept
{
    if ( inVstack.m_Rows <= 0 || inIndex >= static_cast<std::size_t>( inVstack.m_Rows ) ) return std::nullopt;

    float const h = SlotExtent( inSize.y(), inVstack.m_Rows, inGap.y() );
    return asge::math::Rect{ 0.0f, static_cast<float>( inIndex ) * ( h + inGap.y() ), inSize.x(), h };
}

/**
 * @brief The inIndex-th column of an HStack layout, spanning the full height.
 *
 * Nullopt if inIndex is past the last column.
 */
std::optional<asge::math::Rect> SlotRect(
    asge::game::components::LayoutHStack const& inHstack, std::size_t inIndex,
    asge::math::Float2 inSize, asge::math::Float2 inGap ) noexcept
{
    if ( inHstack.m_Cols <= 0 || inIndex >= static_cast<std::size_t>( inHstack.m_Cols ) ) return std::nullopt;

    float const w = SlotExtent( inSize.x(), inHstack.m_Cols, inGap.x() );
    return asge::math::Rect{ static_cast<float>( inIndex ) * ( w + inGap.x() ), 0.0f, w, inSize.y() };
}

/**
 * @brief An Absolute layout has no slots.
 *
 * Always nullopt.
 */
std::optional<asge::math::Rect> SlotRect(
    [[maybe_unused]] asge::game::components::LayoutAbsolute const& inAbsolute, [[maybe_unused]] std::size_t inIndex,
    [[maybe_unused]] asge::math::Float2 inSize, [[maybe_unused]] asge::math::Float2 inGap ) noexcept
{
    return std::nullopt;
}

/**
 * @brief The inIndex-th slot of inLayout, relative to the content area's top-left.
 *
 * The area is inSize with inGap between slots. Returns nullopt if there is no
 * such slot: Absolute layout, a non-positive row/column count, or more
 * children than slots.
 */
std::optional<asge::math::Rect> SlotRect(
    asge::game::components::LayoutSpec const& inLayout, std::size_t inIndex,
    asge::math::Float2 inSize, asge::math::Float2 inGap ) noexcept
{
    return std::visit(
        [&]( auto const& spec ){ return SlotRect( spec, inIndex, inSize, inGap ); },
        inLayout );
}

/**
 * @brief Offset of a child inFree units smaller than its slot along one axis.
 *
 * inAlign picks start, center or end; never negative.
 */
float AlignOffset( asge::game::components::SlotAlign inAlign, float inFree ) noexcept
{
    using asge::game::components::SlotAlign;
    if ( inFree <= 0.0f ) return 0.0f;
    switch ( inAlign )
    {
    case SlotAlign::Start:  return 0.0f;
    case SlotAlign::Center: return inFree / 2.0f;
    case SlotAlign::End:    return inFree;
    }

    return 0.0f;
}

/**
 * @brief Moves inChild into inSlot, stretching its UIRect on the axes its UILayoutItem fills.
 *
 * inSlot is offset by inOrigin, in the parent's local space. Without a
 * UILayoutItem the child fills both axes. Auto-sized UILabels are never
 * stretched, and an unstretched axis keeps its size and is aligned by the
 * item. A Sprite is stretched like any other widget: it is drawn into its UIRect. The rect is divided by the local scale since UIRect::m_Size is
 * pre-scale; a child without a UIRect is placed at the slot's start.
 */
void ApplySlot(
    asge::ecs::Registry& inReg, asge::ecs::Entity inChild, asge::game::components::Transform& inTransform,
    asge::math::Float2 inOrigin, asge::math::Rect const& inSlot ) noexcept
{
    namespace gc = asge::game::components;

    auto const itemR = inReg.GetComponent<gc::UILayoutItem>( inChild );
    gc::UILayoutItem const item = itemR.IsOk() ? itemR.Value().get() : gc::UILayoutItem{};

    auto rectR = inReg.GetComponent<gc::UIRect>( inChild );
    auto label = inReg.GetComponent<gc::UILabel>( inChild );
    bool const selfSized = label.IsOk() && label.Value().get().m_AutoSize;

    float const sx = inTransform.m_LocalScale.x(), sy = inTransform.m_LocalScale.y();
    float drawnW = 0.0f, drawnH = 0.0f; // on-screen extent within the slot's space; 0 if it has no UIRect

    if ( rectR )
    {
        auto& size = rectR.Value().get().m_Size;
        if ( item.m_FillX && !selfSized && sx != 0.0f ) size = asge::math::Float2{ inSlot.m_Width / sx, size.y() };
        if ( item.m_FillY && !selfSized && sy != 0.0f ) size = asge::math::Float2{ size.x(), inSlot.m_Height / sy };
        drawnW = size.x() * sx;
        drawnH = size.y() * sy;
    }

    asge::math::Float2 const pos{
        inOrigin.x() + inSlot.m_X + ( rectR ? AlignOffset( item.m_AlignX, inSlot.m_Width - drawnW ) : 0.0f ),
        inOrigin.y() + inSlot.m_Y + ( rectR ? AlignOffset( item.m_AlignY, inSlot.m_Height - drawnH ) : 0.0f ) };

    // Only re-dirty on an actual move, so a settled layout stays free
    if ( inTransform.m_LocalCoordinates.x() != pos.x() || inTransform.m_LocalCoordinates.y() != pos.y() )
    {
        inTransform.m_LocalCoordinates = pos;
        inTransform.m_Dirty = true;
    }
}

/**
 * @brief Lays out inPanel's children into its slots.
 *
 * Recurses afterwards so a nested panel is laid out after the rect its parent
 * just gave it.
 */
void LayoutChildren( asge::ecs::Registry& inReg, asge::ecs::Entity inPanel ) noexcept
{
    namespace gc = asge::game::components;
    auto panelR = inReg.GetComponent<gc::UIPanel>( inPanel );
    auto rectR  = inReg.GetComponent<gc::UIRect>( inPanel );
    auto hierR  = inReg.GetComponent<asge::ecs::components::Hierarchy>( inPanel );
    if ( !panelR || !rectR || !hierR ) return;

    auto const& panel = panelR.Value().get();
    auto const size = rectR.Value().get().m_Size;

    // Slots live in the panel's local space: inset by margin + padding on every side
    gc::Insets const inset = panel.m_Margin + panel.m_Padding;
    asge::math::Float2 const origin{ inset.m_Left, inset.m_Top };
    asge::math::Float2 const content{
        std::max( 0.0f, size.x() - inset.Horizontal() ), std::max( 0.0f, size.y() - inset.Vertical() ) };

    // Only children carrying a Transform take up a slot, in sibling order
    std::size_t index = 0;
    for ( auto child = hierR.Value().get().m_FirstChild; child != asge::ecs::Entity::Null(); )
    {
        auto childH = inReg.GetComponent<asge::ecs::components::Hierarchy>( child );
        if ( !childH ) break;
        auto const next = childH.Value().get().m_NextSibling;

        if ( auto t = inReg.GetComponent<gc::Transform>( child ) )
        {
            if ( auto slot = SlotRect( panel.m_Layout, index, content, panel.m_Spacing ) )
                ApplySlot( inReg, child, t.Value().get(), origin, *slot );
            ++index;
        }

        LayoutChildren( inReg, child ); // a no-op unless child is itself a panel
        child = next;
    }
}

}

namespace
{

namespace gc = asge::game::components;

/** @brief Puts inEntity's sprite and label back to the base look captured in inA, then clears inA's applied state. */
void ResetToBase( asge::ecs::Registry& inReg, asge::ecs::Entity inEntity, gc::UIStateAppearance& inA ) noexcept
{
    if ( auto sprite = inReg.GetComponent<gc::Sprite>( inEntity ) )
    {
        auto& s = sprite.Value().get();
        auto const animator = inReg.GetComponent<gc::Animator>( inEntity );
        s.m_VirtualPath = inA.m_BasePath;
        s.m_ResolvedVirtualPath = inA.m_BaseResolvedPath;
        s.m_Texture = inA.m_BaseTexture;
        s.m_Tint = inA.m_BaseTint;
        if ( !( animator && animator.Value().get().m_OwnsRect ) ) s.m_SourceRect = inA.m_BaseRect;
    }
    if ( auto label = inReg.GetComponent<gc::UILabel>( inEntity ) ) label.Value().get().m_Color = inA.m_BaseTextColor;
    inA.m_TextOffset = {};
}

/** @brief Resets inEntity to its base look (capturing it first when nothing was applied yet), then applies inState's look. */
void ApplyState( asge::ecs::Registry& inReg, asge::ecs::Entity inEntity, gc::UIStateAppearance& inA,
                 gc::UIState inState, bool inChecked ) noexcept
{
    auto sprite = inReg.GetComponent<gc::Sprite>( inEntity );
    auto label = inReg.GetComponent<gc::UILabel>( inEntity );

    // First time: remember what the widget looks like before any override
    if ( !inA.m_Applied )
    {
        if ( sprite )
        {
            auto const& s = sprite.Value().get();
            inA.m_BasePath = s.m_VirtualPath;
            inA.m_BaseResolvedPath = s.m_ResolvedVirtualPath;
            inA.m_BaseTexture = s.m_Texture;
            inA.m_BaseRect = s.m_SourceRect;
            inA.m_BaseTint = s.m_Tint;
        }
        if ( label ) inA.m_BaseTextColor = label.Value().get().m_Color;
    }

    inA.m_Applied = inState;
    inA.m_AppliedChecked = inChecked;
    ResetToBase( inReg, inEntity, inA );

    auto const* look = gc::GetLook( inA, inState, inChecked );
    if ( !look ) return;

    if ( sprite )
    {
        auto& s = sprite.Value().get();
        auto const animator = inReg.GetComponent<gc::Animator>( inEntity );
        // The path, resolved path and texture move together so Resolver<Sprite> sees nothing to redo
        if ( look->m_Texture )
        {
            s.m_VirtualPath = s.m_ResolvedVirtualPath = look->m_VirtualPath;
            s.m_Texture = look->m_Texture;
        }
        if ( look->m_SourceRect && !( animator && animator.Value().get().m_OwnsRect ) ) s.m_SourceRect = look->m_SourceRect;
        if ( look->m_Tint ) s.m_Tint = *look->m_Tint;
    }
    inA.m_TextOffset = look->m_TextOffset;
    if ( label && look->m_TextColor ) label.Value().get().m_Color = *look->m_TextColor;
}

}

void asge::game::systems::UIStateSystem( ecs::Registry& inReg ) noexcept
{
    for ( auto [ entity, interactable, appearance ] : inReg.View<gc::Interactable, gc::UIStateAppearance>() )
    {
        auto const checkbox = inReg.GetComponent<gc::UICheckbox>( entity );
        if ( !checkbox && !inReg.GetComponent<gc::UIButton>( entity ) ) continue;

        auto const& i = interactable.get();
        auto& a = appearance.get();
        bool const checked = checkbox && checkbox.Value().get().m_Checked;

        gc::UIState const state = !i.m_Enabled ? gc::UIState::Disabled
            : ( i.m_Held && i.m_Hovered ) ? gc::UIState::Pressed
            : i.m_Hovered ? gc::UIState::Hover : gc::UIState::Normal;

        if ( a.m_Applied && *a.m_Applied == state && a.m_AppliedChecked == checked ) continue;
        ApplyState( inReg, entity, a, state, checked );
    }
}

void asge::game::systems::PreviewUIState( ecs::Registry& inReg, ecs::Entity inEntity,
                                          std::optional<components::UIState> inState ) noexcept
{
    auto appearance = inReg.GetComponent<gc::UIStateAppearance>( inEntity );
    if ( !appearance ) return;
    auto& a = appearance.Value().get();

    if ( !inState )
    {
        if ( a.m_Applied ) ResetToBase( inReg, inEntity, a );
        a.m_Applied.reset();
        return;
    }

    auto const checkbox = inReg.GetComponent<gc::UICheckbox>( inEntity );
    ApplyState( inReg, inEntity, a, *inState, checkbox && checkbox.Value().get().m_Checked );
}

void asge::game::systems::ClearUIStatePreviews( ecs::Registry& inReg ) noexcept
{
    for ( auto [ entity, appearance ] : inReg.View<gc::UIStateAppearance>() )
    {
        PreviewUIState( inReg, entity, std::nullopt );
    }
}

void asge::game::systems::UIInteractionSystem(
    ecs::Registry &inReg, input::InputState const &inInput, video::Camera const &inCamera)
{
    auto hitList = inReg.GetResource<resources::UIHitList>();
    if ( !hitList ) return;

    math::Float2 const screenMouse = inInput.GetMousePosition();
    math::Float2 const worldMouse {
        inCamera.m_X + screenMouse.x() / inCamera.m_Zoom,
        inCamera.m_Y + screenMouse.y() / inCamera.m_Zoom
    };

    ecs::Entity hovered = ecs::Entity::Null();
    auto const& entries = hitList.Value().get().m_Entries;
    for ( auto it = entries.rbegin(); it != entries.rend(); ++it )
    {
        math::Float2 const& mouse = it->m_ScreenSpace ? screenMouse : worldMouse;
        if ( math::Contains( it->m_Rect, mouse ) )
        {
            hovered = it->m_Entity;
            break;
        }
    }

    bool const justPressed  = inInput.IsMouseButtonPressed( input::MouseButton::LEFT );
    bool const justReleased = inInput.IsMouseButtonReleased( input::MouseButton::LEFT );

    ecs::Entity clicked = ecs::Entity::Null();
    ecs::Entity held    = ecs::Entity::Null(); // at most one -- a press only lands on the frontmost hovered entity
    for ( auto [ entity, interactable ] : inReg.View<components::Interactable>() )
    {
        auto& i = interactable.get();
        i.m_Clicked = false; // edge-triggered -- true only the frame a click actually completes, below

        if ( !i.m_Enabled )
        {
            i.m_Hovered = false;
            i.m_Held    = false;
            continue;
        }

        i.m_Hovered = ( entity == hovered );

        if ( justPressed && i.m_Hovered ) i.m_Held = true;
        if ( justReleased )
        {
            if ( i.m_Held && i.m_Hovered )
            {
                i.m_Clicked = true;
                clicked = entity;
            }
            i.m_Held = false;
        }

        if ( i.m_Held ) held = entity;
    }

    // Sliders emit continuously while held (press + drag), not on click
    // completion: map the pointer's x across the hit rect onto [m_Min, m_Max].
    // Held doesn't require hovered, so a drag survives the cursor leaving the rect.
    if ( held != ecs::Entity::Null() )
    {
        auto slider = inReg.GetComponent<components::UISlider>( held );
        auto const entry = std::ranges::find( entries, held, &resources::HitEntry::m_Entity );
        if ( slider && entry != entries.end() )
        {
            auto& s = slider.Value().get();
            float const mouseX = entry->m_ScreenSpace ? screenMouse.x() : worldMouse.x();
            float const t = entry->m_Rect.m_Width > 0.0f
                ? std::clamp( ( mouseX - entry->m_Rect.m_X ) / entry->m_Rect.m_Width, 0.0f, 1.0f ) : 0.0f;
            float const value = s.m_Min + t * ( s.m_Max - s.m_Min );

            if ( value != s.m_Value )
            {
                s.m_Value = value;
                s.m_OnValueChanged.Emit( value );
            }
        }
    }

    // Resolved interactions for those entities that needs a complete click
    // to emit the actual signal back to the caller.
    if ( clicked != ecs::Entity::Null() )
    {
        ResolveInteractions( inReg, clicked );
    }
}

void asge::game::systems::UILayoutSystem(ecs::Registry &inReg) noexcept
{
    // Start from panels that aren't inside another panel; nested ones are
    // reached (and sized) through their parent so they never lag a frame behind it.
    for ( [[maybe_unused]] auto [ e, p ] : inReg.View<components::UIPanel>() )
    {
        if ( auto h = inReg.GetComponent<ecs::components::Hierarchy>( e ) )
        {
            auto const parent = h.Value().get().m_Parent;
            if ( parent != ecs::Entity::Null() && inReg.GetComponent<components::UIPanel>( parent ).IsOk() )
                continue;
        }

        LayoutChildren( inReg, e );
    }
}

void asge::game::systems::UIDebugOverlaySystem( ecs::Registry& inReg ) noexcept
{
    float const dt = time::UnscaledDeltaTime();

    for ( auto [ e, overlay ] : inReg.View<components::UIDebugOverlay>() )
    {
        auto& o = overlay.get();
        o.m_Accumulated += dt;
        ++o.m_Frames;
        if ( dt > 0.0f )
        {
            o.m_MinDelta = o.m_MinDelta > 0.0f ? std::min( o.m_MinDelta, dt ) : dt;
            o.m_MaxDelta = std::max( o.m_MaxDelta, dt );
        }
        if ( o.m_Accumulated < o.m_RefreshInterval ) continue;

        auto label = inReg.GetComponent<components::UILabel>( e );
        if ( !label ) continue;

        auto const toFps = []( float inDelta ) { return inDelta > 0.0f ? 1.0f / inDelta : 0.0f; };
        float const avg = o.m_Accumulated > 0.0f ? static_cast<float>( o.m_Frames ) / o.m_Accumulated : 0.0f;
        label.Value().get().m_Text = std::format( "FPS min {:.0f} / avg {:.0f} / max {:.0f} | Entities: {}",
            toFps( o.m_MaxDelta ), avg, toFps( o.m_MinDelta ), inReg.AllEntities().size() );
        o.m_Accumulated = 0.0f;
        o.m_MinDelta = 0.0f;
        o.m_MaxDelta = 0.0f;
        o.m_Frames = 0;
    }
}
