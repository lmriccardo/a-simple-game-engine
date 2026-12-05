#pragma once

#include <optional>
#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Game/Components/UI/UIStateAppearance.hpp>
#include <ASGE/Video/Graphics/Camera.hpp>
#include <ASGE/Input/InputState.hpp>

namespace asge::game::systems
{

/**
 * @brief Resolves this frame's hover/click against resources::UIHitList.
 *
 * Updates every Interactable's m_Hovered/m_Held/m_Clicked, walking the hit list
 * back to front so the topmost entity wins. A no-op without the resource, and
 * a disabled Interactable never hovers or wins a click. Also fires the sibling
 * UIButton's m_OnClick on the click edge.
 */
void UIInteractionSystem(
    ecs::Registry& inReg, input::InputState const& inInput,
    video::Camera const& inCamera);

/**
 * @brief Applies each button's and checkbox's per-state appearance.
 *
 * For every entity with a UIButton or UICheckbox, an Interactable and a
 * UIStateAppearance it derives the state (disabled, pressed, hover, else normal;
 * a checked checkbox uses the checked looks) and, when that changed,
 * resets the sibling Sprite and UILabel to the base look it captured and applies
 * the state's UIStateLook. A crop override is skipped while an Animator owns the
 * sprite's source rect. Run after UIInteractionSystem and before drawing.
 */
void UIStateSystem( ecs::Registry& inReg ) noexcept;

/**
 * @brief Shows inEntity in a fixed interaction state, or back to its base look.
 *
 * For tools: applies inState's look (a checkbox uses its current checked state)
 * the way UIStateSystem would, or restores the base look when inState is empty.
 * Calling it again with the same state refreshes it, e.g. after the look was edited.
 * Does nothing for an entity without a UIStateAppearance.
 */
void PreviewUIState( ecs::Registry& inReg, ecs::Entity inEntity, std::optional<components::UIState> inState ) noexcept;

/**
 * @brief Restores every UIStateAppearance entity to its base look.
 *
 * Undoes PreviewUIState across the registry, e.g. before saving a scene so no
 * preview override is written out as the widget's own look.
 */
void ClearUIStatePreviews( ecs::Registry& inReg ) noexcept;

/**
 * @brief Places and resizes each UIPanel's children into the slots of its layout.
 *
 * Children (via Hierarchy, in sibling order) fill the Grid/VStack/HStack slots,
 * inset by margin + padding with m_Spacing between. They are moved and their
 * UIRect stretched per UILayoutItem; auto-sized labels never stretch. Nested panels follow their parent. Run before
 * TransformPropagationSystem.
 */
void UILayoutSystem( ecs::Registry& inReg ) noexcept;

/**
 * @brief Refreshes every UIDebugOverlay label with the FPS and entity count.
 *
 * The text reads "FPS min / avg / max | Entities: M", taking the frame time
 * from TimeSystem (unscaled, so pausing or slow motion doesn't skew the FPS).
 * FPS min/avg/max are taken over each overlay's m_RefreshInterval; the text
 * only changes once per interval. Call it once per frame from Update().
 */
void UIDebugOverlaySystem( ecs::Registry& inReg ) noexcept;

}