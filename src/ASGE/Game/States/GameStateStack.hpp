#pragma once

#include <vector>
#include <memory>
#include "GameState.hpp"

namespace asge::game::state
{

/**
 * @brief A stack of non-owning IGameState pointers driving Update/Render/event dispatch.
 *
 * Ownership stays with the caller (typically Game<TStateId>'s state cache) —
 * PushRaw/PopRaw/ReplaceRaw only ever store/erase raw pointers and fire
 * OnEnter/OnExit at the right time. See IGameState's doc comment for how
 * Update, Render, and OnSystemEvent each traverse the stack differently.
 */
template<typename TStateId>
class GameStateStack
{
public:
    using StateType = IGameState<TStateId>;

private:
    std::vector<StateType*> m_States; // Non-owning, states are owned by the game itself

    /**
     * @brief Index of the lowest state Render() draws.
     *
     * The stack must be non-empty for it to be meaningful.
     */
    [[nodiscard]] std::size_t VisibleStart() const noexcept
    {
        if ( m_States.empty() ) return 0;

        std::size_t start = m_States.size() - 1;
        while ( start > 0 && m_States[start]->RendersBelow() ) --start;
        return start;
    }

public:
    /**
     * @brief Calls inState->OnEnter() and pushes it as the new topmost state.
     *
     * inState must not be null and stays owned by the caller.
     */
    void PushRaw( StateType* inState ) noexcept
    {
        inState->OnEnter();
        m_States.push_back( inState );
    }

    /**
     * @brief Calls the topmost state's OnExit() and pops it.
     *
     * No-op on an empty stack.
     */
    void PopRaw() noexcept
    {
        if ( m_States.empty() ) return;
        m_States.back()->OnExit();
        m_States.pop_back();
    }

    /**
     * @brief Pops the current top (if any) and pushes inState in its place.
     *
     * The old top gets OnExit() and the new one OnEnter(); the depth of the
     * stack is unchanged.
     */
    void ReplaceRaw( StateType* inState ) noexcept
    {
        PopRaw();
        PushRaw( inState );
    }

    /**
     * @brief Updates states top-down, stopping after the first whose BlocksUpdateBelow() is true.
     *
     * The topmost requested transition wins.
     */
    [[nodiscard]] std::optional<Transition<TStateId>> Update(
        float inDeltaTime, input::InputState const& inInput ) noexcept
    {
        std::optional<Transition<TStateId>> result;
        for ( auto it = m_States.rbegin(); it != m_States.rend(); ++it )
        {
            auto requested = (*it)->Update( inDeltaTime, inInput );
            if ( !result && requested ) result = requested; // topmost request wins if more than one fires
            if ( (*it)->BlocksUpdateBelow() ) break;
        }
        return result;
    }

    /**
     * @brief Renders bottom-up over the visible range.
     *
     * Walks down from the top while each state's RendersBelow() lets what's
     * under it show through, then draws that range back up so layering is
     * correct.
     */
    void Render( video::IRenderer& inRenderer ) noexcept
    {
        for ( std::size_t i = VisibleStart(); i < m_States.size(); ++i )
        {
            m_States[i]->Render( inRenderer );
        }
    }

    /**
     * @brief Same traversal as Render(), calling each visible state's RenderBackground() instead.
     *
     * Used to draw under the ECS scene.
     */
    void RenderBackground( video::IRenderer& inRenderer ) noexcept
    {
        for ( std::size_t i = VisibleStart(); i < m_States.size(); ++i )
        {
            m_States[i]->RenderBackground( inRenderer );
        }
    }

    /**
     * @brief Dispatches inSysEvent to the topmost state only.
     *
     * No-op on an empty stack.
     */
    void OnSystemEvent( sysevent::SystemEvent const& inSysEvent ) noexcept
    {
        if ( !m_States.empty() ) m_States.back()->OnSystemEvent( inSysEvent ); // top only
    }

    /**
     * @brief The bottom-most visible state's ClearColor().
     *
     * Black on an empty stack.
     */
    [[nodiscard]] graphics::RGBA_Color ClearColor() const noexcept
    {
        if ( m_States.empty() ) return { 0, 0, 0, 255 };
        return m_States[VisibleStart()]->ClearColor();
    }

    /**
     * @brief SceneId() of the topmost state whose PausesBelow() is true.
     *
     * Nullopt when no state on the stack pauses the ones below.
     */
    [[nodiscard]] std::optional<str::String> PausingScene() const
    {
        for ( auto it = m_States.rbegin(); it != m_States.rend(); ++it )
        {
            if ( (*it)->PausesBelow() ) return (*it)->SceneId();
        }
        return std::nullopt;
    }

    /**
     * @brief True if the stack has no states.
     *
     * Update and Render do nothing on an empty stack.
     */
    [[nodiscard]] bool Empty() const noexcept { return m_States.empty(); }
};

}
