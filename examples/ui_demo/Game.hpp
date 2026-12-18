#pragma once

#include <ASGE/Game/Game.hpp>

/**
 * @brief Showcases a "Button" -- UIRect (footprint) + UIButton (fill
 *        colors + click signal) + Interactable (hover/held/click state) --
 *        the only UI widget RenderSystem draws so far.
 *
 * Two buttons sit side by side up top. The left one carries no Sprite, so
 * RenderSystem draws its UIRect as a flat rect, switching between
 * UIButton::m_Colors' m_Color/m_HoverColor/m_PressedColor by the sibling
 * Interactable's m_Hovered/m_Held. The right one also carries a Sprite, so
 * RenderSystem draws *that* instead of the button rect (see
 * RenderSystem.cpp's ShouldExclude) -- this demo draws its own hover/press
 * outline around it to show the click is still tracked even though the
 * sprite itself never changes color.
 *
 * Below them, a second pair overlaps: m_OverlapFront sits on a higher
 * RenderInfo::m_Layer directly on top of m_OverlapBack, which is offset
 * just far enough that part of it still pokes out from underneath.
 * UIInteractionSystem walks resources::UIHitList back to front (see its own doc
 * comment), so clicking the overlap resolves to the front button, while
 * clicking the exposed sliver still resolves to the back one.
 *
 * A third row, built through asge::game::ui::CreateLabel/CreateButton
 * instead of hand-wiring components like the four buttons above, adds
 * UILabel to the mix: a standalone label with no explicit size (UILabel::
 * m_AutoSize -- LabelDesc::m_Size left as nullopt), a button sized to
 * comfortably fit its own caption, and a button too small for its caption
 * -- button labels never auto-size, and DrawString doesn't clip yet, so
 * that one's text just overflows past the button's edges.
 *
 * A band along the top shows multi-line text: a fixed-size label with
 * TextDesc::m_WordWrap, and an auto-sized one whose content has explicit
 * newlines, each line centered on its own.
 *
 * A fourth row adds a "Checkbox" -- UIRect (footprint) + UICheckbox (box/
 * check-mark fill colors + m_OnToggled signal) + Interactable, hand-wired
 * like the first four buttons since asge::game::ui has no CreateCheckbox
 * factory yet. RenderSystem's Draw(UIRect) picks it up the same way it does
 * UIButton, drawing an inset m_CheckColor square on top of the box once
 * m_Checked is toggled true.
 *
 * A progress bar built with asge::game::ui::CreateProgressBar sits beside
 * the panel: Update() calls Step() on it every frame so it fills over five
 * seconds, logging once when it reaches its maximum, and a "Restart" button
 * resets it.
 *
 * Hover/held/m_OnClick are entirely engine-driven: SpawnEntities() sets the
 * resources::UIHitList resource once, RenderSystem rebuilds it every frame,
 * and Update() just calls systems::UIInteractionSystem -- this state never
 * touches InputState's mouse queries or a button's rect itself. Clicks are
 * logged to the console.
 */
class UIDemoState final : public asge::game::state::IGameState<int>
{
    asge::ecs::Registry&             m_Registry;
    asge::game::asset::AssetManager& m_Assets;

    asge::ecs::Entity m_PlainButton { asge::ecs::Entity::Null() }; // no Sprite -- drawn as a colored rect
    asge::ecs::Entity m_SpriteButton{ asge::ecs::Entity::Null() }; // has a Sprite -- drawn as the texture instead
    asge::ecs::Entity m_OverlapFront{ asge::ecs::Entity::Null() }; // higher layer -- sits on top of m_OverlapBack
    asge::ecs::Entity m_OverlapBack { asge::ecs::Entity::Null() }; // lower layer, shifted -- partly exposed and still clickable
    asge::ecs::Entity m_Checkbox    { asge::ecs::Entity::Null() }; // toggled by click -- see UICheckbox::m_OnToggled
    asge::ecs::Entity m_Slider      { asge::ecs::Entity::Null() }; // dragged -- see UISlider::m_OnValueChanged
    asge::ecs::Entity m_ProgressBar { asge::ecs::Entity::Null() }; // stepped every frame in Update() -- see UIProgressBar

    void SpawnEntities();
    void RenderSpriteButtonOutline( asge::video::IRenderer& inRenderer ) const;

public:
    UIDemoState(asge::ecs::Registry& inRegistry, asge::game::asset::AssetManager& inAssets);

    [[nodiscard]] std::optional<asge::game::state::Transition<int>>
    Update(float inDeltaTime, asge::input::InputState const& inInput) override;
    void Render(asge::video::IRenderer& inRenderer) override;
    [[nodiscard]] asge::graphics::RGBA_Color ClearColor() const noexcept override { return { 24, 26, 30, 255 }; }
    void OnSystemEvent(asge::sysevent::SystemEvent const& inSysEvent) override;
};

class UIDemoGame final : public asge::game::Game<int>
{
public:
    explicit UIDemoGame(asge::video::IRenderer& inRenderer, asge::audio::AudioDevice& inAudioDev);

protected:
    [[nodiscard]] std::unique_ptr<StateType> CreateState(int inId) override;
};
