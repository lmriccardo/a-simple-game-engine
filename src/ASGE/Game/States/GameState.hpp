#pragma once

#include <optional>
#include <ASGE/Core/Strings.hpp>
#include <ASGE/Core/Graphics/Color.hpp>
#include <ASGE/Input/InputState.hpp>
#include <ASGE/Video/Graphics/Renderer.hpp>
#include <ASGE/SystemEvents/SystemEvents.hpp>

namespace asge::game::state
{

/**
 * @brief What a state Update() is asking for -- a stack change, or a clean application shutdown.
 *
 * Quit isn't a stack operation: GameStateStack forwards it through
 * unmodified, and Game<TStateId>::ApplyTransition is what actually acts on
 * it, by flagging the request for Application to observe via QuitRequested().
 */
enum class TransitionKind { None, Push, Pop, Replace, Quit };

/**
 * @brief One requested stack change (or quit).
 *
 * Push/replace a new state, or pop/quit the current one.
 */
template<typename TStateId>
struct Transition
{
    TStateId        m_TargetId; // Ignored when m_Kind == Pop or Quit
    TransitionKind  m_Kind;     // What to do to the stack
};

/**
 * @brief One node of a game's state stack (menu, gameplay, pause overlay, ...).
 *
 * GameStateStack owns the traversal: it calls Update() top-down (stopping at
 * the first state whose BlocksUpdateBelow() is true) and Render() bottom-up
 * over however many states RendersBelow() lets show through, dispatching
 * OnSystemEvent() to the topmost state only. OnEnter()/OnExit() bracket a
 * state's time at the top of a Push/Pop/Replace.
 */
template<typename TStateId>
class IGameState
{
public:
    /**
     * @brief Virtual so a state can be destroyed through the interface.
     */
    virtual ~IGameState() = default;

    /**
     * @brief Advances this state by one frame.
     *
     * An engaged result requests a stack transition.
     */
    [[nodiscard]] virtual std::optional<Transition<TStateId>>
    Update( float inDeltaTime, input::InputState const& inInput ) = 0;

    /**
     * @brief Draws this state's frame.
     *
     * Called bottom-up over the visible range of the stack.
     */
    virtual void Render( video::IRenderer& inRenderer ) = 0;

    /**
     * @brief Draws under the scene: called after the clear, before Game draws the ECS scene.
     *
     * No-op by default.
     */
    virtual void RenderBackground( video::IRenderer& ) {}

    /**
     * @brief Background color Game clears the frame with before drawing the scene.
     *
     * Opaque black by default.
     */
    [[nodiscard]] virtual graphics::RGBA_Color ClearColor() const noexcept { return { 0, 0, 0, 255 }; }

    /**
     * @brief Called for every system event while this state is topmost.
     *
     * States below the top never see events.
     */
    virtual void OnSystemEvent( sysevent::SystemEvent const& inSysEvent ) = 0;

    /**
     * @brief Called once when this state becomes topmost via Push/Replace.
     *
     * Does nothing by default.
     */
    virtual void OnEnter() {}

    /**
     * @brief Called once when this state stops being topmost via Pop/Replace.
     *
     * Does nothing by default.
     */
    virtual void OnExit() {}

    /**
     * @brief True if states below this one should not receive Update().
     *
     * True by default; override with false for a pause overlay.
     */
    [[nodiscard]] virtual bool BlocksUpdateBelow() const noexcept { return true; }

    /**
     * @brief True if this state is drawn over whatever is below it rather than covering it.
     *
     * False by default.
     */
    [[nodiscard]] virtual bool RendersBelow()      const noexcept { return false; }

    /**
     * @brief True if the scenes below this state should be frozen while it is on the stack.
     *
     * While true, Game skips every entity of the scenes other than SceneId()
     * in the gameplay systems (movement, gravity, path following, collision,
     * audio, animation); UI and rendering keep running. False by default.
     */
    [[nodiscard]] virtual bool PausesBelow()       const noexcept { return false; }

    /**
     * @brief Id of the scene this state owns, left running when it pauses the ones below.
     *
     * Must equal the id its entities are stamped with when loaded. Empty by
     * default: the state owns no scene, so every live scene is frozen.
     */
    [[nodiscard]] virtual str::String SceneId()    const { return {}; }
};

}
