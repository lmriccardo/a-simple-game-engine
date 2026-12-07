#pragma once

#include <variant>
#include <ASGE/Core/Math/Geometry/Rect.hpp>
#include <ASGE/Core/Math/Geometry/Circle.hpp>
#include <ASGE/Core/Strings.hpp>
#include <ASGE/Game/Scene/Serialize.hpp>
#include <ASGE/Core/Events/Signal.hpp>

namespace asge::game::components
{

/**
 * @brief The set of shapes a Collider can be.
 *
 * See AabbOverlap/PenetrationVector (Collision.hpp).
 */
using ColliderShape = std::variant<math::Rect, math::Circle>;

/**
 * @brief A bitmask identifying/filtering which Colliders can collide with which.
 *
 * See Collider::m_Layer/m_Mask and LayersCanCollide.
 */
using CollisionLayer = std::uint32_t;

/**
 * @brief How CollisionSystem reacts to an overlap involving this Collider.
 *
 * Unknown ignores the pair, Trigger only raises events and Solid pushes the
 * bodies apart.
 */
enum class ResolutionType
{
    Unknown, // Unrecognized/not-yet-configured — CollisionSystem ignores the pair entirely (no push-out, no trigger event)
    Trigger, // Non-blocking sensor — never pushed out or pushes anything out; overlap fires signals::OnCollisionTriggerEnter/Stay/Exit instead
    Solid    // The default — participates in normal push-out collision response
};

/**
 * @brief A hitbox used for collision detection — a Rect or a Circle.
 *
 * Independent of Sprite — an entity's hitbox doesn't have to match its
 * drawn size. Its world position is Transform.m_WorldCoordinates (top-left,
 * same convention as RenderSystem) offset by the shape's own local origin
 * (Rect's x/y, or Circle's m_Center).
 */
struct Collider
{
    ColliderShape  m_LocalBounds{};                        // shape + local offset from the owning entity's Transform
    ResolutionType m_Resolution{ ResolutionType::Solid };  // Solid (push-out) vs Trigger (sensor) vs Unknown (ignored)
    CollisionLayer m_Layer{1u};                            // which layer(s) this Collider itself occupies
    CollisionLayer m_Mask{ ~CollisionLayer{0} };           // which layer(s) this Collider is willing to collide with

    asge::events::LazySignal<ecs::Entity> m_OnEnter{}; // Per-entity enter listeners, created on first OnEnter()
    asge::events::LazySignal<ecs::Entity> m_OnExit{};  // Per-entity exit listeners, created on first OnExit()
    asge::events::LazySignal<ecs::Entity> m_OnStay{};  // Per-entity stay listeners, created on first OnStay()

    /**
     * @brief Signal fired with the *other* entity when something starts overlapping this Trigger.
     *
     * Created on first call, so only colliders someone listens to pay for it. Only emitted
     * while this Collider is a Trigger; the global signals::OnCollisionTriggerEnter still fires too.
     */
    asge::events::Signal<ecs::Entity>& OnEnter() noexcept;

    /**
     * @brief Same as OnEnter(), fired when an overlap with this Trigger ends.
     *
     * Also fires when the other entity was destroyed.
     */
    asge::events::Signal<ecs::Entity>& OnExit () noexcept;

    /**
     * @brief Same as OnEnter(), fired every call the overlap with this Trigger continues.
     *
     * Created only when requested.
     */
    asge::events::Signal<ecs::Entity>& OnStay () noexcept;
};

/**
 * @brief Whether two Colliders are even willing to collide with each other.
 *
 * Decided before shape or overlap is looked at; systems::CollisionSystem skips
 * the pair on false. Mutual: each layer must be in the other's mask.
 */
bool LayersCanCollide( Collider const& inA, Collider const& inB ) noexcept;

/**
 * @brief Returns true if the collider's resolution type is Unknown.
 *
 * CollisionSystem ignores such colliders entirely.
 */
bool HasUnknownResolution( Collider const& inCollider ) noexcept;

}

namespace asge::game::scene
{

template<>
struct Serializer<components::Collider>
{
    using T = components::Collider;
    static constexpr str::StringView kTableName = "Collider"; // Name of the TOML subtable (de)serialization uses

    static void ToToml(
                            components::Collider inCollider,
                            asge::formats::toml::TOMLTableView inTview,
        [[maybe_unused]]    SaveContext const& inCtx ) noexcept;

    static T FromToml(
                            asge::formats::toml::TOMLTableView inEnttView,
        [[maybe_unused]]    LoadContext const& inCtx ) noexcept;
};

}