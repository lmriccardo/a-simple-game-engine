#include "Signals.hpp"

asge::events::Signal<asge::ecs::Entity, asge::ecs::Entity> &
asge::game::signals::OnCollisionTriggerEnter() noexcept
{
    static asge::events::Signal<ecs::Entity, ecs::Entity> instance;
    return instance;
}

asge::events::Signal<asge::ecs::Entity, asge::ecs::Entity> &
asge::game::signals::OnCollisionTriggerExit() noexcept
{
    static asge::events::Signal<ecs::Entity, ecs::Entity> instance;
    return instance;
}

asge::events::Signal<asge::ecs::Entity, asge::ecs::Entity> &
asge::game::signals::OnCollisionTriggerStay() noexcept
{
    static asge::events::Signal<ecs::Entity, ecs::Entity> instance;
    return instance;
}

asge::events::Signal<asge::ecs::Entity> &
asge::game::signals::OnAnimationFinished() noexcept
{
    static asge::events::Signal<ecs::Entity> instance;
    return instance;
}

asge::events::Signal<asge::ecs::Entity> &
asge::game::signals::OnPathFinished() noexcept
{
    static asge::events::Signal<ecs::Entity> instance;
    return instance;
}
