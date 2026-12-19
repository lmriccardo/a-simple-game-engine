#pragma once

#include <array>
#include <optional>
#include <string>
#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Core/Math/Geometry/Rect.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Video/Graphics/Texture.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>

namespace asge::game::components
{

/**
 * @brief The interaction state a widget is drawn in.
 *
 * Derived each frame from the widget's Interactable by systems::UIStateSystem.
 */
enum class UIState
{
    Normal,
    Hover,
    Pressed,
    Disabled
};

/**
 * @brief One state's overrides, applied on top of the widget's base look.
 *
 * Every field left unset keeps the base value. m_VirtualPath swaps the
 * sprite's texture (separate files per state); m_SourceRect crops it (states
 * packed in one sheet). Use one or the other per widget.
 */
struct UIStateLook
{
    std::string                         m_VirtualPath{};  // Serialized. Texture for this state; empty = base
    std::optional<math::Rect>           m_SourceRect{};   // Serialized. Crop for this state; nullopt = base
    std::optional<graphics::RGBA_Color> m_Tint{};         // Serialized. Sprite tint; nullopt = base
    std::optional<graphics::RGBA_Color> m_TextColor{};    // Serialized. Label color; nullopt = base
    math::Float2                        m_TextOffset{};   // Serialized. Label shift in pixels (pressed = 1px lower)
    video::ITexture*                    m_Texture{nullptr};   // Runtime: m_VirtualPath resolved by the asset resolver
    std::string                         m_ResolvedPath{};     // Runtime: the path m_Texture was resolved from
};

/**
 * @brief Per-state appearance of an interactive widget, a button for now.
 *
 * Needs a sibling Sprite (and optionally a UILabel), Interactable and a UIButton
 * or UICheckbox. A checkbox also has m_CheckedLooks, used while it is checked.
 * systems::UIStateSystem picks the state, then on every change resets the
 * sprite and label to the base look it captured and applies that state's
 * UIStateLook, if it has one; a state without an entry shows the base.
 * m_SourceRect overrides are ignored while an Animator owns the sprite's crop.
 */
struct UIStateAppearance
{
    std::array<std::optional<UIStateLook>, 4> m_Looks{};        // Serialized. Indexed by UIState
    std::array<std::optional<UIStateLook>, 4> m_CheckedLooks{}; // Serialized. Same, for a checked UICheckbox

    // Runtime
    std::optional<UIState>      m_Applied{};            // State last applied; nullopt until the first frame
    bool                        m_AppliedChecked{false};// Whether that state was a checked one
    std::string                 m_BasePath{};           // Sprite path before any override
    std::string                 m_BaseResolvedPath{};   // Sprite resolved path before any override
    video::ITexture*            m_BaseTexture{nullptr}; // Sprite texture before any override
    std::optional<math::Rect>   m_BaseRect{};           // Sprite crop before any override
    graphics::RGBA_Color        m_BaseTint{};           // Sprite tint before any override
    graphics::RGBA_Color        m_BaseTextColor{};      // Label color before any override
    math::Float2                m_TextOffset{};         // Current label shift, read by RenderSystem
};

/**
 * @brief The look for inState, or nullptr when it has none.
 *
 * For a checked checkbox, falls back to the checked Normal look, never to an
 * unchecked one.
 */
inline UIStateLook* GetLook( UIStateAppearance& inA, UIState inState, bool inChecked = false ) noexcept
{
    auto& looks = inChecked ? inA.m_CheckedLooks : inA.m_Looks;
    auto& look = looks[static_cast<std::size_t>( inState )];
    if ( look ) return &*look;
    auto& normal = looks[static_cast<std::size_t>( UIState::Normal )];
    return ( inChecked && normal ) ? &*normal : nullptr;
}

}

namespace asge::game::scene
{

template<>
struct Serializer<components::UIStateAppearance>
{
    using T = components::UIStateAppearance;

    static constexpr str::StringView kTableName = "UIStateAppearance"; // Name of the TOML subtable (de)serialization uses

    /**
     * @brief Writes each state's look into its own subtable.
     *
     * Only states that have a look get a subtable, and only the overrides that
     * are set are written.
     */
    static void ToToml(
                            components::UIStateAppearance inValue,
                            asge::formats::toml::TOMLTableView inTview,
        [[maybe_unused]]    SaveContext const& inCtx ) noexcept;

    /**
     * @brief Rebuilds the component from its TOML subtable.
     *
     * A state with no subtable stays without a look. Runtime fields keep their defaults.
     */
    static T FromToml(
                            asge::formats::toml::TOMLTableView inTview,
        [[maybe_unused]]    LoadContext const& inCtx ) noexcept;
};

}
