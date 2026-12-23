#pragma once

/**
 * @brief How a scene is used by a game, chosen when it is created.
 *
 * Screen: a level or menu that takes over the game. Overlay: drawn over a
 * screen and pausing it (pause menu, dialog, minigame). Layer: always shown
 * inside a screen (HUD, minimap). Decides what the C++ project generates.
 */
enum class SceneKind { Screen, Overlay, Layer };

/** @brief The name shown for inKind in the editor. */
[[nodiscard]] constexpr char const* SceneKindName( SceneKind inKind ) noexcept
{
    switch ( inKind )
    {
    case SceneKind::Screen:  return "Screen";
    case SceneKind::Overlay: return "Overlay";
    case SceneKind::Layer:   return "Layer";
    }
    return "Screen";
}

/** @brief One line telling what inKind is for, shown beside its name. */
[[nodiscard]] constexpr char const* SceneKindHint( SceneKind inKind ) noexcept
{
    switch ( inKind )
    {
    case SceneKind::Screen:  return "A level, a main menu, a game-over page";
    case SceneKind::Overlay: return "Drawn on top of a screen and pauses it: pause menu, dialog, minigame";
    case SceneKind::Layer:   return "Always shown inside a screen: HUD, minimap";
    }
    return "";
}
