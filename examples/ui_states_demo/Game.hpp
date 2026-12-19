#pragma once

#include <ASGE/Game/Game.hpp>

/**
 * @brief Showcases UIStateAppearance on two sprite buttons.
 *
 * The top button swaps between four separate texture files (button_normal,
 * _hover, _pressed, _disabled) through each state's m_VirtualPath. The bottom
 * one uses a single sheet (button_sheet.png, one frame per row) and picks the
 * frame by changing the sprite's m_SourceRect. Both are nine-sliced, so they
 * stretch to their UIRect with crisp borders, and the pressed look also moves
 * the caption down by a pixel. A checkbox beside them uses UIStateAppearance's
 * checked looks: unchecked/checked and their hover variants are separate
 * sprites. A slider and a progress bar use a sprite as their track/background,
 * with the filled part, thumb and border still drawn over it; the bar fills over
 * time and restarts. SPACE toggles Interactable::m_Enabled on the buttons, the
 * checkbox and the slider; those without a disabled look just show their base sprite.
 */
class UIStatesDemoState final : public asge::game::state::IGameState<int>
{
    asge::ecs::Registry& m_Registry;
    asge::ecs::Entity    m_TextureButton{ asge::ecs::Entity::Null() }; // one file per state
    asge::ecs::Entity    m_SheetButton  { asge::ecs::Entity::Null() }; // one sheet, a crop per state
    asge::ecs::Entity    m_Checkbox     { asge::ecs::Entity::Null() }; // sprite box, checked is another sprite
    asge::ecs::Entity    m_Slider       { asge::ecs::Entity::Null() }; // sprite track under the filled part and thumb
    asge::ecs::Entity    m_ProgressBar  { asge::ecs::Entity::Null() }; // sprite background under the fill, stepped in Update()
    bool                 m_Enabled{ true };

    void SpawnEntities();

public:
    explicit UIStatesDemoState(asge::ecs::Registry& inRegistry);

    [[nodiscard]] std::optional<asge::game::state::Transition<int>>
    Update(float inDeltaTime, asge::input::InputState const& inInput) override;
    void Render(asge::video::IRenderer& inRenderer) override;
    [[nodiscard]] asge::graphics::RGBA_Color ClearColor() const noexcept override { return { 24, 26, 30, 255 }; }
    void OnSystemEvent(asge::sysevent::SystemEvent const& inSysEvent) override;
};

class UIStatesDemoGame final : public asge::game::Game<int>
{
public:
    explicit UIStatesDemoGame(asge::video::IRenderer& inRenderer, asge::audio::AudioDevice& inAudioDev);

protected:
    [[nodiscard]] std::unique_ptr<StateType> CreateState(int inId) override;
};
