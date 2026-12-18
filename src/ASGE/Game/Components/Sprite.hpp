#pragma once

#include <optional>
#include <string>
#include <ASGE/Core/Strings.hpp>
#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Video/Graphics/Texture.hpp>
#include <ASGE/Core/Math/Geometry/Rect.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include "Transform.hpp"
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief Nine-slice margins of a Sprite, in texture pixels.
 *
 * Measured inward from each edge of the drawn region (m_SourceRect, or the
 * whole texture).
 */
struct SliceBorders
{
    float m_Left{0.0f};   // Margin widths in texture pixels
    float m_Right{0.0f};
    float m_Top{0.0f};
    float m_Bottom{0.0f};
};

/**
 * @brief A drawable texture reference, drawn each frame via RenderSystem.
 *
 * Non-owning: m_Texture must outlive every entity holding a Sprite that
 * points to it — in practice asset::AssetManager, since a renderer (and so
 * a texture) can't be created before one exists, so nothing can own the
 * texture at component-construction time. asset::AssetManager::
 * ResolveAssets is what actually creates it and keeps it alive.
 *
 * m_VirtualPath and m_SourceRect are what actually round-trip through TOML
 * — m_Texture is a runtime-only pointer that can't be serialized, so
 * ToToml/FromToml carry the path it was loaded from instead. FromToml
 * leaves m_Texture null; asset::AssetManager::ResolveAssets is what
 * resolves m_VirtualPath back into a live texture for every Sprite that
 * still needs one. Draw order isn't a Sprite concern -- see
 * components::RenderInfo for layer/y-sort/screen-space.
 *
 * m_SourceRect is owned by components::Animator only while it is playing:
 * AnimatorSystem overwrites it every frame then, and restores the crop it
 * found (a hand-set rect, or whole-texture nullopt) once the Animator stops
 * or finishes a restoring state. While nothing plays, the Sprite's own m_SourceRect
 * is what is drawn.
 *
 * m_Slice turns the sprite into a nine-slice: corners keep their native
 * size, edges and center stretch to the destination rect, so scaling the
 * entity resizes a panel without distorting its border. A rotated sprite
 * falls back to a plain stretched draw.
 */
struct Sprite
{
    video::ITexture*            m_Texture{nullptr}; // Not serialized -- non-owning; nullptr means "not drawn"
    std::optional<math::Rect>   m_SourceRect{};     // Serialized. Sub-region to draw; nullopt = whole texture
    std::string                 m_VirtualPath{};    // Serialized. VFS path m_Texture was (or will be) loaded from
    graphics::RGBA_Color        m_Tint{};           // Serialized. Color modulation; the alpha channel fades the sprite (white = untouched)
    video::BlendMode            m_BlendMode{ video::BlendMode::Alpha }; // Serialized. How it combines with what is behind it; Additive makes a glow
    std::optional<SliceBorders> m_Slice{};          // Serialized. Nine-slice margins; nullopt = plain sprite. Ignored while rotated
    std::string                 m_ResolvedVirtualPath{}; // Runtime-only: the path m_Texture was actually last resolved from
};

/**
 * @brief The three corners IRenderer::DrawTextureAffine maps a texture onto.
 *
 * They are the images of the texture's (0,0), (w,0) and (0,h) points, which
 * is enough to describe any rotation or scale.
 */
struct SpriteDrawCorners
{
    math::Float2 m_Origin; // texture's top-left (0,0) maps here
    math::Float2 m_Right;  // texture's top-right (w,0) maps here
    math::Float2 m_Down;   // texture's bottom-left (0,h) maps here
};

/**
 * @brief Returns inDstRect's corners, rotated around its center.
 *
 * inDstRect is the rect utils::SpriteGetDstRect returns. Positive
 * inRotationRadians is clockwise on screen, and 0 reproduces the unrotated
 * corners. Feeds IRenderer::DrawTextureAffine, which RenderSystem uses when
 * Transform::m_WorldRotation is non-zero.
 */
SpriteDrawCorners SpriteGetDrawCorners( math::Rect const& inDstRect, float inRotationRadians ) noexcept;

}

ASGE_REFLECT_ENUM( asge::video::BlendMode,
    asge::reflection::Named( "none", T::None ),
    asge::reflection::Named( "alpha", T::Alpha ),
    asge::reflection::Named( "additive", T::Additive ),
    asge::reflection::Named( "modulate", T::Modulate ) );

ASGE_REFLECT( asge::game::components::SliceBorders,
    asge::reflection::Field<&T::m_Left>( asge::game::scene::Key{ "l" } ),
    asge::reflection::Field<&T::m_Right>( asge::game::scene::Key{ "r" } ),
    asge::reflection::Field<&T::m_Top>( asge::game::scene::Key{ "t" } ),
    asge::reflection::Field<&T::m_Bottom>( asge::game::scene::Key{ "b" } ) );

// The texture and the resolved path are runtime state.
ASGE_REFLECT( asge::game::components::Sprite,
    asge::reflection::Field<&T::m_SourceRect>( asge::game::scene::Key{ "SourceRect" } ),
    &T::m_VirtualPath, &T::m_Tint,
    asge::reflection::Field<&T::m_BlendMode>( asge::game::scene::AsNumber{} ),
    asge::reflection::Field<&T::m_Slice>( asge::game::scene::Key{ "Slice" } ) );
