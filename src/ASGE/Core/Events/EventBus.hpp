#pragma once

#include <cstdint>
#include <unordered_map>
#include <memory>

#include "Signal.hpp"

namespace asge::events
{

using IndexType = std::uint32_t;

/**
 * @brief A type-keyed event bus: one Signal per event type, created on demand.
 *
 * Any type can be an event. Subscribe<T> connects a handler to the bus's
 * Signal<T const&>, which is allocated on the first subscription to T; Emit<T>
 * calls every handler of T and does nothing if T has none. Event types
 * are told apart by a process-wide index, so different buses never share
 * handlers but do share type ids.
 */
class EventBus
{
    /** @brief Type-erased base so holders of different event types share one map. */
    struct HolderBase { virtual ~HolderBase() = default; };

    /** @brief Owns the Signal for event type T. */
    template<typename T>
    struct Holder : public HolderBase
    {
        Signal<T const&> m_Signal; // Handlers subscribed to T
    };

    using LfToken = std::shared_ptr<void>;

    /**
     * @brief Returns the unique index of event type T.
     *
     * Assigned from NextIndex() on the first call for T, then fixed for the
     * rest of the process.
     */
    template<typename T> static IndexType TypeIndex() noexcept;

    /**
     * @brief The process-wide counter TypeIndex draws new indices from.
     *
     * Returned by reference so TypeIndex can increment it.
     */
    static IndexType& NextIndex() noexcept;

    /**
     * @brief Returns T's holder, or nullptr if nobody ever subscribed to T.
     *
     * Never allocates, so Emit on an unsubscribed type stays cheap.
     */
    template<typename T> Holder<T>* FindHolder() noexcept;

    /**
     * @brief Returns T's holder, creating it if this is T's first subscription.
     */
    template<typename T> Holder<T>& GetOrCreateHolder() noexcept;

    std::unordered_map<IndexType, std::unique_ptr<HolderBase>> m_Holders; // TypeIndex -> holder

public:
    /**
     * @brief Creates an empty bus.
     *
     * Defaulted; no signals exist until the first Subscribe.
     */
    EventBus() = default;

    /**
     * @brief Sends inEvent to every handler subscribed to T.
     *
     * Handlers run synchronously on the calling thread, in subscription
     * order. Handlers whose lifetime token has expired are dropped first.
     * A handler subscribed during the emit runs from the next Emit on.
     */
    template<typename T> void Emit( T const& inEvent ) noexcept;

    /**
     * @brief Connects inHandler to events of type T.
     *
     * inHandler must be callable as void(T const&). With inToken the handler
     * is dropped automatically once the object behind it is destroyed;
     * otherwise call Disconnect() on the returned Connection<T const&>.
     */
    template<typename T, typename Handler>
    auto Subscribe( Handler&& inHandler, LfToken inToken = nullptr ) noexcept;
};

}

#include "EventBus.ipp"
