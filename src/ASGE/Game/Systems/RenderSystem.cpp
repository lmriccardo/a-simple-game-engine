#include "RenderSystem.hpp"

#include <vector>
#include <algorithm>
#include <cmath>
#include <variant>
#include <utility>
#include <tuple>

#include <ASGE/Core/Math/Scalar.hpp>
#include <ASGE/Game/Systems/AnimatorSystem.hpp>
#include <ASGE/Game/Signals.hpp>
#include <ASGE/Game/Components/Camera.hpp>
#include <ASGE/Game/Components/RenderInfo.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Components/Sprite.hpp>
#include <ASGE/Game/Utils/SpriteGeometry.hpp>
#include <ASGE/Game/Components/UI/UIButton.hpp>
#include <ASGE/Game/Components/UI/UILabel.hpp>
#include <ASGE/Game/Components/UI/Common.hpp>
#include <ASGE/Game/Components/UI/UICheckbox.hpp>
#include <ASGE/Game/Components/UI/UISlider.hpp>
#include <ASGE/Game/Components/UI/UIPanel.hpp>
#include <ASGE/Game/Components/UI/UIStateAppearance.hpp>
#include <ASGE/Game/Components/UI/UIProgressBar.hpp>
#include <ASGE/Game/Resources/ActiveCamera.hpp>
#include <ASGE/Game/Resources/HitEntry.hpp>
#include <ASGE/Game/Resources/ScreenSpaceCamera.hpp>
#include <ASGE/Game/Resources/ScreenFade.hpp>
#include <ASGE/Video/Graphics/Camera.hpp>
#include <ASGE/Core/Math/Geometry/Collision.hpp>
#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Core/Functools.hpp>

namespace
{

using namespace asge;
using namespace asge::game::components;

/**
 * @brief RenderInfo resolved up an entity's Hierarchy chain.
 *
 * Holds layer, y-sort and screen-space, plus which entity "owns" the group
 * for tie-breaking.
 */
struct RenderInfoResolved
{
    int           m_Layer;      // Resolved draw-order bucket
    bool          m_YSort;      // Resolved y-sort opt-in
    bool          m_ScreenSpace;// Resolved screen-space flag
    ecs::Entity   m_Owner;      // Entity whose sort key this item shares (self, unless inheriting)
    std::uint32_t m_Depth;      // Hops up the inheritance chain to m_Owner; 0 if this entity owns its own sort key
    int           m_LocalOrder; // This entity's own RenderInfo::m_LocalOrder, tie-break among entities sharing m_Owner
    float         m_SortOffsetY;// This entity's own RenderInfo::m_SortOffsetY, added to its bottom edge when it owns its sort key
};

using Visual = std::variant<Sprite const*, UIRect const*>;

/**
 * @brief One drawable entity's precomputed sort keys and destination rect.
 *
 * Built once per entity per frame.
 */
struct DrawItem
{
    ecs::Entity                        m_Entity;    // Source entity; index is the tie-break of last resort
    game::components::Transform const* m_Transform;
    Visual                             m_Visual;
    RenderInfoResolved                 m_RenderInfo;
    float                              m_SortY;     // Bottom edge (position.y + drawn height + RenderInfo::m_SortOffsetY), for y-sort
    math::Rect                         m_DstRect;
};

static constexpr RenderInfo kDefaultRenderInfo = RenderInfo{}; // Fallback for entities with no RenderInfo component of their own

/**
 * @brief Resolves inTarget's effective RenderInfoResolved.
 *
 * Walks up the Hierarchy chain when RenderInfo::m_InheritSortFromParent is
 * set. m_ScreenSpace always propagates from an inheriting ancestor, even when
 * that flag is false; layer, y-sort and the sort owner only when it is true.
 */
RenderInfoResolved ResolveRenderInfo( ecs::Registry const& inReg, ecs::Entity inTarget )
{
    auto riResult = inReg.GetComponent<RenderInfo>( inTarget );
    RenderInfo const& targetRi = riResult ? riResult.Value().get() : kDefaultRenderInfo;

    RenderInfoResolved resolved{
        targetRi.m_Layer, targetRi.m_YSort, targetRi.m_ScreenSpace,
        inTarget, 0, targetRi.m_LocalOrder, targetRi.m_SortOffsetY
    };

    auto hResult = inReg.GetComponent<asge::ecs::components::Hierarchy>( inTarget );
    if ( !hResult || hResult.Value().get().m_Parent == ecs::Entity::Null() ) return resolved;

    auto const parent = ResolveRenderInfo( inReg, hResult.Value().get().m_Parent );

    // Screen space always propagates, independent of sort inheritance
    resolved.m_ScreenSpace = resolved.m_ScreenSpace || parent.m_ScreenSpace;

    if ( !targetRi.m_InheritSortFromParent ) return resolved;

    resolved.m_Layer = parent.m_Layer;
    resolved.m_YSort = parent.m_YSort;
    resolved.m_Owner = parent.m_Owner;
    resolved.m_Depth = parent.m_Depth + 1;
    return resolved;
}

/**
 * @brief Orders DrawItems for RenderSystem.
 *
 * World-space before screen-space, then by resolved layer, then bottom-edge Y
 * when either side opted into y-sort, then by sort owner,
 * RenderInfo::m_LocalOrder, inheritance depth, and finally entity index.
 */
bool operator<(DrawItem const& a, DrawItem const& b) noexcept
{
    auto const& ra = a.m_RenderInfo;
    auto const& rb = b.m_RenderInfo;

    // For different screenspaces the one with True value must be rendered at the end
    // ScreenSpace always renders on top of everything
    if ( ra.m_ScreenSpace != rb.m_ScreenSpace ) return !ra.m_ScreenSpace;
    if ( ra.m_Layer != rb.m_Layer ) return ra.m_Layer < rb.m_Layer;
    if ( ( ra.m_YSort || rb.m_YSort ) && a.m_SortY != b.m_SortY ) return a.m_SortY < b.m_SortY;
    if ( ra.m_Owner.m_Index != rb.m_Owner.m_Index ) return ra.m_Owner.m_Index < rb.m_Owner.m_Index;
    if ( ra.m_LocalOrder != rb.m_LocalOrder ) return ra.m_LocalOrder < rb.m_LocalOrder;
    if ( ra.m_Depth != rb.m_Depth ) return ra.m_Depth < rb.m_Depth;
    if ( a.m_Entity.m_Index != b.m_Entity.m_Index ) return a.m_Entity.m_Index < b.m_Entity.m_Index;
    return a.m_Visual.index() < b.m_Visual.index();
}

// ---- Size : The only per-type part of collection ----------------------------------------------

/**
 * @brief Builds a world-space rect from inT's position and scale.
 *
 * inSize is authored in Transform-local units (e.g. UIRect::m_Size).
 */
math::Rect RectFromSize( Transform const& inT, math::Float2 const& inSize ) noexcept
{
    return math::Rect{
        inT.m_WorldCoordinates.x(), inT.m_WorldCoordinates.y(),
        inSize.x() * inT.m_WorldScale.x(), inSize.y() * inT.m_WorldScale.y() };
}

/**
 * @brief inRect shrunk by inInsets on each side.
 */
math::Rect InsetRect( math::Rect const& inRect, game::components::Insets const& inInsets ) noexcept
{
    return math::Rect{
        inRect.m_X + inInsets.m_Left, inRect.m_Y + inInsets.m_Top,
        inRect.m_Width - inInsets.Horizontal(), inRect.m_Height - inInsets.Vertical() };
}

/**
 * @brief Sprite's destination rect.
 *
 * Nullopt if it has no texture (see utils::SpriteGetDstRect).
 */
std::optional<math::Rect> ComputeDstRect( Sprite const& inS, Transform const& inT ) noexcept
{
    auto const r = game::utils::SpriteGetDstRect( inS, inT );
    return r.has_value() ? std::optional<math::Rect>{ *r } : std::nullopt;
}

/**
 * @brief UIRect's destination rect.
 *
 * Always present, unlike Sprite's: a widget has no missing-texture case.
 */
std::optional<math::Rect> ComputeDstRect( UIRect const& inR, Transform const& inT ) noexcept
{
    return RectFromSize( inT, inR.m_Size );
}

/**
 * @brief Destination rect of whatever visual the entity has.
 *
 * A UIRect wins over a Sprite on the same entity: it is the widget's real
 * footprint, and the Sprite is only drawn into it. Used to compute an
 * owner's bottom edge.
 */
std::optional<math::Rect> GetAnyDstRect( ecs::Registry const& inReg, ecs::Entity inE, Transform const& inT ) noexcept
{
    if ( auto r = inReg.GetComponent<UIRect>( inE ) ) return ComputeDstRect( r.Value().get(), inT );
    if ( auto s = inReg.GetComponent<Sprite>( inE ) ) return ComputeDstRect( s.Value().get(), inT );
    return std::nullopt;
}

/**
 * @brief inOwner's own sort Y, for an item inheriting inOwner's sort key.
 *
 * That is its bottom edge (Transform + Sprite, if any) plus
 * RenderInfo::m_SortOffsetY, or inFallback if inOwner has no Transform.
 */
float ComputeOwnerSortY( ecs::Registry const& inReg, ecs::Entity inOwner, float inFallback ) noexcept
{
    auto tResult = inReg.GetComponent<Transform>( inOwner );
    if ( !tResult ) return inFallback;

    auto const& transform = tResult.Value().get();
    auto const  dst = GetAnyDstRect( inReg, inOwner, transform );
    auto const offset = inReg.GetComponent<RenderInfo>( inOwner );
    return transform.m_WorldCoordinates.y() + ( dst ? dst->m_Height : 0.0f )
        + ( offset ? offset.Value().get().m_SortOffsetY : 0.0f );
}

// ---- Collection: identical for every visual type ------------------------------

/**
 * @brief Builds a DrawItem from an entity's Transform and Sprite.
 *
 * Nullopt if the sprite has no texture.
 */
template<typename T>
void Collect( ecs::Registry& inReg, math::Rect const& inVisible, std::vector<DrawItem>& outItems ) noexcept
{
    for ( auto [ entity, transform, visual ] : inReg.View<Transform, T>() )
    {
        auto const& t = transform.get();
        auto dst = ComputeDstRect( visual.get(), t );
        if ( !dst ) continue;

        // A Sprite on a UI widget is drawn into the widget's UIRect, not at its own size
        if constexpr ( std::is_same_v<T, Sprite> )
        {
            if ( auto r = inReg.GetComponent<UIRect>( entity ) ) dst = ComputeDstRect( r.Value().get(), t );
        }

        RenderInfoResolved const render = ResolveRenderInfo( inReg, entity );
        if ( !render.m_ScreenSpace && !math::AabbOverlap( *dst, inVisible ) ) continue;

        float const ownSortY = t.m_WorldCoordinates.y() + dst->m_Height + render.m_SortOffsetY;
        float const sortY = ( render.m_Owner == entity )
            ? ownSortY
            : ComputeOwnerSortY( inReg, render.m_Owner, ownSortY );

        outItems.push_back( DrawItem{ 
            entity, 
            &t, 
            &visual.get(),
            render, 
            sortY, 
            *dst } );
    }
}

// ---- Drawing: one overload per visual type ------------------------------------

/**
 * @brief True when inE has a Sprite, which then replaces the widget's own background fill.
 *
 * Only the fill is replaced: text, check mark, slider thumb and fill, progress
 * fill and borders still draw over the sprite.
 */
bool HasSpriteBackground( ecs::Registry const& inReg, ecs::Entity inE ) noexcept
{
    return static_cast<bool>( inReg.GetComponent<Sprite>( inE ) );
}

/**
 * @brief True when inE's UIStateAppearance has any checked look.
 *
 * Such a checkbox shows "checked" through its sprite, so the built-in check mark is not drawn.
 */
bool HasCheckedLook( ecs::Registry const& inReg, ecs::Entity inE ) noexcept
{
    auto a = inReg.GetComponent<UIStateAppearance>( inE );
    if ( !a ) return false;
    for ( auto const& look : a.Value().get().m_CheckedLooks ) if ( look ) return true;
    return false;
}

/**
 * @brief Picks inColors' pressed, hover or normal color by inE's sibling Interactable.
 *
 * Shared by UIButton and UICheckbox's box fill.
 */
graphics::RGBA_Color PickStateColor(
    ecs::Registry const& inReg, ecs::Entity inE, details::StateColors const& inColors)
{
    if ( auto interactable = inReg.GetComponent<Interactable>( inE ) )
    {
        auto const& i = interactable.Value().get();
        if ( i.m_Held && i.m_Hovered ) return inColors.m_PressedColor;
        if ( i.m_Hovered ) return inColors.m_HoverColor;
    }

    return inColors.m_Color;
}

/**
 * @brief Draws a Sprite's texture into inItem.m_DstRect.
 *
 * Routes through the affine overloads when the entity's Transform is rotated.
 * On a UIPanel entity the rect is inset by UIPanel::m_Margin. On a widget
 * the Sprite is its background: the UIRect draw that follows skips the widget's
 * fill (see HasSpriteBackground) and paints the rest over it.
 */
void Draw(
    ecs::Registry const& inReg,
    video::IRenderer& inRenderer, DrawItem const& inItem, Sprite const& inSprite )
{
    video::ITexture* texture = inSprite.m_Texture;

    // On a UIPanel the sprite stands in for the background fill, so it honors the panel's margin too
    math::Rect dstRect = inItem.m_DstRect;
    if ( auto panel = inReg.GetComponent<UIPanel>( inItem.m_Entity ) )
    {
        dstRect = InsetRect( dstRect, panel.Value().get().m_Margin );
    }
    auto const& src = inSprite.m_SourceRect;

    // Textures are shared through the AssetManager cache, so the tint is only
    // applied around this one draw and reset right after.
    auto const& tint = inSprite.m_Tint;
    bool const tinted = tint.r != 255 || tint.g != 255 || tint.b != 255 || tint.a != 255;
    if ( tinted ) texture->SetColorMod( tint );

    // Same sharing applies to the blend mode: set it around this draw, then put back what was there
    video::BlendMode previousBlend = video::BlendMode::Alpha;
    bool const blended = inSprite.m_BlendMode != video::BlendMode::Alpha;
    if ( blended )
    {
        if ( auto current = texture->GetBlendMode() ) previousBlend = current.Value();
        texture->SetBlendMode( inSprite.m_BlendMode );
    }

    if ( inItem.m_Transform->m_WorldRotation == 0.0f )
    {
        if ( inSprite.m_Slice )
        {
            auto const& b = *inSprite.m_Slice;
            auto const size = texture->Size();
            math::Rect const region = src.value_or( math::Rect{ 0.0f, 0.0f, static_cast<float>( size.x() ), static_cast<float>( size.y() ) } );
            // Margins that don't fit would overlap: shrink both proportionally, keeping 1px of center
            auto fit = []( float& inA, float& inB, float inSpan ) noexcept
            {
                float const room = std::max( inSpan - 1.0f, 0.0f );
                if ( inA + inB > room && inA + inB > 0.0f ) { float const k = room / ( inA + inB ); inA *= k; inB *= k; }
            };
            float l = b.m_Left, r = b.m_Right, t = b.m_Top, bt = b.m_Bottom;
            fit( l, r, region.m_Width );
            fit( t, bt, region.m_Height );
            inRenderer.DrawTexture9Grid( *texture, region, l, r, t, bt, dstRect );
        }
        else if ( src.has_value() ) inRenderer.DrawTexture( *texture, *src, dstRect );
        else inRenderer.DrawTexture( *texture, dstRect );
    }
    else
    {
        auto const corners = SpriteGetDrawCorners( dstRect, inItem.m_Transform->m_WorldRotation );
        if ( src.has_value() )
            inRenderer.DrawTextureAffine( *texture, *src, corners.m_Origin, corners.m_Right, corners.m_Down );
        else
            inRenderer.DrawTextureAffine( *texture, corners.m_Origin, corners.m_Right, corners.m_Down );
    }

    if ( blended ) texture->SetBlendMode( previousBlend );
    if ( tinted ) texture->SetColorMod( graphics::colors::s_White );
}

/**
 * @brief Draws a UIButton's fill rect.
 *
 * The color is picked by PickStateColor from m_Colors. Skipped when a Sprite is the background.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer, 
    DrawItem const& inItem, UIButton const& inButton)
{
    if ( HasSpriteBackground( inReg, inItem.m_Entity ) ) return;

    auto const color = PickStateColor( inReg, inItem.m_Entity, inButton.m_Colors );
    inRenderer.DrawRect( inItem.m_DstRect, color, true );
}

/**
 * @brief Draws a UILabel's text with its baked Font atlas.
 *
 * Positioned within inItem.m_DstRect by the label's alignment, using
 * Font::Measure's real pixel size, then offset down by GetAscent() since
 * DrawString's position is the baseline. str::Justify is not used: it pads by
 * character count, not by the pixel width a proportional font draws at.
 * A sibling UIStateAppearance shifts the text by its current m_TextOffset.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer,
    DrawItem const& inItem, UILabel const& inLabel)
{
    if ( inLabel.m_Text.empty() || inLabel.m_Font == nullptr || inLabel.m_Texture == nullptr ) return;

    // A button's current state can shift its text (e.g. pressed = 1px lower)
    math::Float2 textOffset{};
    if ( auto state = inReg.GetComponent<UIStateAppearance>( inItem.m_Entity ) ) textOffset = state.Value().get().m_TextOffset;

    // Wrapping only inserts '\n', so each line below is aligned on its own.
    str::String const text = inLabel.m_WordWrap
        ? inLabel.m_Font->WrapText( inLabel.m_Text, inItem.m_DstRect.m_Width )
        : inLabel.m_Text;

    math::Float2 const textSize = inLabel.m_Font->Measure( text );

    float penY = inItem.m_DstRect.m_Y + textOffset.y();
    if ( inLabel.m_VerticalAlign == VerticalAlign::Center || inLabel.m_VerticalAlign == VerticalAlign::Bottom )
    {
        float const slack = inItem.m_DstRect.m_Height - textSize.y();
        penY += ( inLabel.m_VerticalAlign == VerticalAlign::Center ) ? slack * 0.5f : slack;
    }
    penY += static_cast<float>( inLabel.m_Font->GetAscent() );

    for ( std::size_t start = 0; start <= text.size(); )
    {
        std::size_t end = text.find( '\n', start );
        if ( end == str::String::npos ) end = text.size();
        auto const line = std::string_view( text ).substr( start, end - start );

        float penX = inItem.m_DstRect.m_X + textOffset.x();
        if ( inLabel.m_Align == str::TextAlign::Center || inLabel.m_Align == str::TextAlign::Right )
        {
            float const slack = inItem.m_DstRect.m_Width - inLabel.m_Font->Measure( line ).x();
            penX += ( inLabel.m_Align == str::TextAlign::Center ) ? slack * 0.5f : slack;
        }

        inRenderer.DrawString( line, *inLabel.m_Font, *inLabel.m_Texture, { penX, penY }, inLabel.m_Color );
        penY += static_cast<float>( inLabel.m_Font->GetLineHeight() );
        start = end + 1;
    }
}

/**
 * @brief Draws a UICheckbox's box and, if checked, its check mark.
 *
 * The box color is picked from m_BoxColors like UIButton's. The check is a
 * filled square in m_CheckColor, inset 15% of the box on each side. A Sprite
 * replaces the box, and a checked look on its UIStateAppearance replaces the check.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer,
    DrawItem const& inItem, UICheckbox const& inCheckbox)
{
    math::Rect const& box = inItem.m_DstRect;
    bool const sprite = HasSpriteBackground( inReg, inItem.m_Entity );
    if ( !sprite )
    {
        auto const color = PickStateColor( inReg, inItem.m_Entity, inCheckbox.m_BoxColors );
        inRenderer.DrawRect( box, color, true );
    }

    if ( !inCheckbox.m_Checked || ( sprite && HasCheckedLook( inReg, inItem.m_Entity ) ) ) return;

    // Check mark: inner square, inset 15% of the box on each side
    float const insetX = box.m_Width  * 0.15f;
    float const insetY = box.m_Height * 0.15f;
    math::Rect const checkBox{
        box.m_X + insetX, box.m_Y + insetY,
        box.m_Width  - 2.0f * insetX,
        box.m_Height - 2.0f * insetY
    };

    inRenderer.DrawRect( checkBox, inCheckbox.m_CheckColor, true );
}

/**
 * @brief Draws a UISlider's track, its filled part and its thumb.
 *
 * The thumb position comes from GetThumbPosition(). A Sprite replaces the empty
 * track outline.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer,
    DrawItem const& inItem, UISlider const& inSlider)
{
    math::Rect const& box = inItem.m_DstRect;
    float const insetY = box.m_Height * kTrackBarSize;
    math::Float2 const valueAt = GetThumbPosition( inSlider, box );

    float const filled_end = valueAt.x(),
                filled_w   = valueAt.x() - box.m_X,
                empty_w    = box.m_Width - ( valueAt.x() - box.m_X ),
                tracked_h  = box.m_Height - 2.0f * insetY;

    // First we need to draw the two rects one filled and the other do not filled
    math::Rect const filled{ box.m_X, box.m_Y + insetY, filled_w, tracked_h };
    math::Rect const empty{ filled_end, box.m_Y + insetY, empty_w, tracked_h };

    inRenderer.DrawRect( filled, inSlider.m_TrackColor, true );
    if ( !HasSpriteBackground( inReg, inItem.m_Entity ) ) inRenderer.DrawRect( empty, inSlider.m_TrackColor, false );

    // Then we need to draw the circle with origin at thumb pos and r = h / 2
    float const radius = box.m_Height / 2.0f;
    auto const color = PickStateColor( inReg, inItem.m_Entity, inSlider.m_ThumbColor );
    math::Int2 center = math::Int2{ static_cast<int>(valueAt.x()), static_cast<int>(valueAt.y()) };
    inRenderer.DrawCircle( center, radius, color, true );
}

/**
 * @brief Draws a UIPanel's background, inset by its margin, and its border if set.
 *
 * A Sprite replaces the background.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer,
    DrawItem const& inItem, UIPanel const& inPanel)
{
    math::Rect const dstBox = InsetRect( inItem.m_DstRect, inPanel.m_Margin );

    if ( !HasSpriteBackground( inReg, inItem.m_Entity ) ) inRenderer.DrawRect( dstBox, inPanel.m_Background, true );

    if ( inPanel.m_Border )
    {
        inRenderer.DrawRect( inItem.m_DstRect, inPanel.m_BorderColor, false );
    }
}

/**
 * @brief Draws a UIProgressBar's background, its fill and its border.
 *
 * The fill is sized by the normalized value along m_Direction.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer,
    DrawItem const& inItem, UIProgressBar const& inBar )
{
    math::Rect const& box = inItem.m_DstRect;
    float const progress = math::Normalize01( inBar.m_CurrValue, inBar.m_Min, inBar.m_Max );

    // 1. Background: the full box, unless a Sprite stands in for it
    if ( !HasSpriteBackground( inReg, inItem.m_Entity ) ) inRenderer.DrawRect( box, inBar.m_BackgroundColor, true );

    // 2. Fill: a sub-rect of the box, sized by progress along the fill direction
    math::Rect fill = box;
    float const w = box.m_Width  * progress;
    float const h = box.m_Height * progress;

    switch ( inBar.m_Direction )
    {
    case FillDirection::LeftToRight: fill.m_Width = w; break;
    case FillDirection::RightToLeft: fill.m_X = box.m_X + box.m_Width - w; fill.m_Width = w; break;
    case FillDirection::TopToBottom: fill.m_Height = h; break;
    case FillDirection::BottomToTop: fill.m_Y = box.m_Y + box.m_Height - h; fill.m_Height = h; break;
    }

    inRenderer.DrawRect( fill, inBar.m_FillColor, true );

    // 3. Border: unfilled outline on top, like UIPanel
    inRenderer.DrawRect( box, inBar.m_BorderColor, false );
}

/**
 * @brief Draws a UIRect by dispatching to whichever UIWidgets it also carries.
 *
 * Also runs for an entity with a Sprite, which only replaces each widget's background.
 *
 * UIButton and UICheckbox pick their fill from a sibling Interactable (a
 * missing one just means never hovered or held). Does nothing if it carries
 * none of them.
 */
void Draw(
    ecs::Registry const& inReg, video::IRenderer& inRenderer,
    DrawItem const& inItem, [[maybe_unused]] UIRect const& inRect )
{
    using UIWidgets = std::tuple<UIButton, UILabel, UICheckbox, UISlider, UIPanel, UIProgressBar>;
    functools::ForEachTupleType<UIWidgets>( [&]<typename T> 
        {
            if ( auto r = inReg.GetComponent<T>( inItem.m_Entity ) )
                Draw( inReg, inRenderer, inItem, r.Value().get() );
        } 
    );
}

/**
 * @brief Keeps an auto-sized UILabel's sibling UIRect in sync with its text.
 *
 * "fit the text" (LabelDesc::m_Size's own doc comment) means the rect tracks
 * whatever the text currently measures at, not just whatever it happened to be
 * sized at creation. Skipped until m_Font actually resolves (see
 * Resolver<UILabel>); until then the rect stays whatever CreateLabel gave it,
 * same as any other unresolved asset-owning component.
 */
void ResolveLabelAutoSize( ecs::Registry& inRegistry ) noexcept
{
    for ( auto [ entity, label ] : inRegistry.View<UILabel>() )
    {
        auto const& l = label.get();
        if ( !l.m_AutoSize || l.m_Font == nullptr ) continue;

        if ( auto rect = inRegistry.GetComponent<UIRect>( entity ) )
        {
            rect.Value().get().m_Size = l.m_Font->Measure( l.m_Text );
        }
    }
}

// ----------- Hit List collection ------------------------------------

/**
 * @brief Rebuilds resources::UIHitList from this frame's sorted drawItems.
 *
 * A no-op if the resource isn't set. One HitEntry per entity with a UIRect and
 * an enabled Interactable, even if it was drawn as a Sprite. A second adjacent
 * DrawItem from the same entity (e.g. Sprite + UILabel) is skipped.
 */
void CollectHitList( ecs::Registry& inReg, std::vector<DrawItem> const& inDrawItems )
{
    if ( auto hitList = inReg.GetResource<asge::game::resources::UIHitList>() )
    {
        auto& entries = hitList.Value().get().m_Entries;
        entries.clear();

        for ( auto const& item : inDrawItems )
        {
            auto rect = inReg.GetComponent<UIRect>( item.m_Entity );
            if ( !rect ) continue;

            auto interactable = inReg.GetComponent<Interactable>( item.m_Entity );
            if ( !interactable || !interactable.Value().get().m_Enabled ) continue;

            if ( !entries.empty() && entries.back().m_Entity == item.m_Entity ) continue;

            entries.push_back( {
                item.m_Entity,
                RectFromSize(*item.m_Transform, rect.Value().get().m_Size),
                item.m_RenderInfo.m_ScreenSpace } );
        }
    }
}

/**
 * @brief The subset of DrawItem's sort key that operator< needs.
 *
 * Computed for one entity outside a Collect<T> pass; backs IsDrawnAbove.
 */
struct SortKey
{
    RenderInfoResolved m_RenderInfo;
    float              m_SortY;
    ecs::Entity        m_Entity;
};

/**
 * @brief Computes the SortKey of one entity.
 *
 * Resolves its RenderInfo and sort Y, taking the owner's bottom edge for an
 * entity that inherits its owner's sort key.
 */
SortKey ComputeSortKey( ecs::Registry const& inReg, ecs::Entity inEntity ) noexcept
{
    RenderInfoResolved const render = ResolveRenderInfo( inReg, inEntity );

    float sortY = 0.0f;
    if ( auto tResult = inReg.GetComponent<Transform>( inEntity ) )
    {
        auto const& t = tResult.Value().get();
        auto const dst = GetAnyDstRect( inReg, inEntity, t );
        float const ownSortY = t.m_WorldCoordinates.y() + ( dst ? dst->m_Height : 0.0f ) + render.m_SortOffsetY;
        sortY = ( render.m_Owner == inEntity ) ? ownSortY : ComputeOwnerSortY( inReg, render.m_Owner, ownSortY );
    }

    return SortKey{ render, sortY, inEntity };
}

// Same ordering DrawItem's own operator< uses, minus its final tiebreak
// (m_Visual.index()) -- unreachable there too for two distinct entities,
// since m_Entity.m_Index alone already disambiguates any two of them.
bool operator<( SortKey const& a, SortKey const& b ) noexcept
{
    auto const& ra = a.m_RenderInfo;
    auto const& rb = b.m_RenderInfo;
    if ( ra.m_ScreenSpace != rb.m_ScreenSpace ) return !ra.m_ScreenSpace;
    if ( ra.m_Layer != rb.m_Layer ) return ra.m_Layer < rb.m_Layer;
    if ( ( ra.m_YSort || rb.m_YSort ) && a.m_SortY != b.m_SortY ) return a.m_SortY < b.m_SortY;
    if ( ra.m_Owner.m_Index != rb.m_Owner.m_Index ) return ra.m_Owner.m_Index < rb.m_Owner.m_Index;
    if ( ra.m_LocalOrder != rb.m_LocalOrder ) return ra.m_LocalOrder < rb.m_LocalOrder;
    if ( ra.m_Depth != rb.m_Depth ) return ra.m_Depth < rb.m_Depth;
    return a.m_Entity.m_Index < b.m_Entity.m_Index;
}

}

bool asge::game::systems::IsDrawnAbove(
    ecs::Registry const& inRegistry, ecs::Entity inA, ecs::Entity inB ) noexcept
{
    return ComputeSortKey( inRegistry, inB ) < ComputeSortKey( inRegistry, inA );
}

void asge::game::systems::CameraSystem(
    ecs::Registry &inRegistry, video::IRenderer &inRenderer, float inDeltaTime) noexcept
{
    auto active = inRegistry.GetResource<resources::ActiveCamera>();
    if ( !active || active.Value().get().m_Entity == ecs::Entity::Null() ) return;

    auto const& entity = active.Value().get().m_Entity;
    auto cameraResult = inRegistry.GetComponent<components::Camera>( entity );
    auto transformResult = inRegistry.GetComponent<components::Transform>( entity );
    if ( !cameraResult || !transformResult ) return;

    auto& cameraComp = cameraResult.Value().get();
    auto& transform  = transformResult.Value().get();

    // The point the camera actually follows -- a Sprite's own visual
    // center (its dest rect's midpoint) if this entity has one resolved,
    // since Transform::m_X/m_Y is that rect's top-left corner (see
    // SpriteGetDstRect), not its middle; centering the viewport on the
    // corner would render the sprite offset down-right from screen-center
    // instead of actually centered. Falls back to the raw Transform point
    // for an entity with no Sprite (or an unresolved one) to follow instead.
    float followX = transform.m_WorldCoordinates.x();
    float followY = transform.m_WorldCoordinates.y();
    if ( auto spriteResult = inRegistry.GetComponent<components::Sprite>( entity ) )
    {
        if ( auto dst = game::utils::SpriteGetDstRect( spriteResult.Value().get(), transform ) )
        {
            followX = dst->m_X + dst->m_Width  * 0.5f;
            followY = dst->m_Y + dst->m_Height * 0.5f;
        }
    }

    video::Camera camera = inRenderer.GetCamera();
    camera.m_Zoom = cameraComp.m_Zoom;

    float const targetX = followX - inRenderer.GetViewport().m_Width  / ( 2.0f * camera.m_Zoom );
    float const targetY = followY - inRenderer.GetViewport().m_Height / ( 2.0f * camera.m_Zoom );

    if ( cameraComp.m_Smoothing <= 0.0f )
    {
        camera.m_X = targetX;
        camera.m_Y = targetY;
    }
    else
    {
        float const k = 1.0f - std::exp( -cameraComp.m_Smoothing * inDeltaTime );
        camera.m_X += ( targetX - camera.m_X ) * k;
        camera.m_Y += ( targetY - camera.m_Y ) * k;
    }

    inRenderer.SetCamera( camera );
}

void asge::game::systems::RenderSystem(
    ecs::Registry &inRegistry, video::IRenderer &inRenderer) noexcept
{
    ResolveLabelAutoSize( inRegistry ); // before collection, so this frame's Collect<UIRect> sees the up-to-date size

    std::vector<DrawItem> drawItems;
    math::Rect const visible = video::VisibleWorldRect( inRenderer.GetCamera(), inRenderer.GetViewport() );

    Collect<components::Sprite>( inRegistry, visible, drawItems );
    Collect<components::UIRect>( inRegistry, visible, drawItems );

    std::sort( drawItems.begin(), drawItems.end());

    CollectHitList( inRegistry, drawItems );

    video::Camera const worldCamera = inRenderer.GetCamera();
    bool inScreenSpace = false;

    for ( auto const& drawItem : drawItems )
    {
        // Screen-space items sort last, so this switch happens at most once per frame
        if ( drawItem.m_RenderInfo.m_ScreenSpace && !inScreenSpace )
        {
            video::Camera screenCamera{}; // origin/zoom-1 -- the correct default for a real shipped game
            if ( auto override = inRegistry.GetResource<resources::ScreenSpaceCamera>() )
            {
                screenCamera = override.Value().get().m_Camera;
            }
            inRenderer.SetCamera( screenCamera );
            inScreenSpace = true;
        }

        std::visit(
            [&]( auto const *visual ) { Draw( inRegistry, inRenderer, drawItem, *visual ); },
            drawItem.m_Visual
        );
    }

    // Required: CameraSystem smooths from inRenderer.GetCamera() next frame,
    // so leaving the screen camera set would make it restart from (0, 0).
    if ( inScreenSpace ) inRenderer.SetCamera( worldCamera );
}

void asge::game::systems::ScreenFadeSystem(
    ecs::Registry &inRegistry, video::IRenderer &inRenderer, float inDeltaTime) noexcept
{
    auto resource = inRegistry.GetResource<resources::ScreenFade>();
    if ( !resource ) return;

    auto& fade = resource.Value().get();
    if ( fade.m_Tween )
    {
        fade.m_Tween->Update( inDeltaTime );
        fade.m_Amount = fade.m_Tween->Value();
        if ( fade.m_Tween->IsFinished() ) fade.m_Tween.reset();
    }

    if ( fade.m_Amount > 0.0f ) inRenderer.DrawFade( fade.m_Color, fade.m_Amount );
}

void asge::game::systems::RenderPipeline(
    ecs::Registry &inRegistry, video::IRenderer &inRenderer, float inDeltaTime) noexcept
{
    AnimatorSystem( inRegistry, inDeltaTime );
    CameraSystem( inRegistry, inRenderer, inDeltaTime );
    RenderSystem( inRegistry, inRenderer );
    ScreenFadeSystem( inRegistry, inRenderer, inDeltaTime );
}
