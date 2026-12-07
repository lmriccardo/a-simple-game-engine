#include "EventBus.hpp"

namespace asge::events
{

template <typename T>
inline IndexType EventBus::TypeIndex() noexcept
{
    static IndexType const typeIndex = NextIndex()++;
    return typeIndex;
}

inline IndexType& EventBus::NextIndex() noexcept
{
    static IndexType n = 0; return n;
}

template <typename T>
inline EventBus::Holder<T> *EventBus::FindHolder() noexcept
{
    auto it = m_Holders.find( TypeIndex<T>() );
    if ( it == m_Holders.end() ) return nullptr;
    return static_cast<Holder<T>*>( it->second.get() ); 
}

template <typename T>
inline EventBus::Holder<T>& EventBus::GetOrCreateHolder() noexcept
{
    auto& slot = m_Holders[TypeIndex<T>()];
    if ( !slot ) slot = std::make_unique<Holder<T>>();
    return *static_cast<Holder<T>*>(slot.get());
}

template <typename T>
inline void EventBus::Emit(T const &inEvent) noexcept
{
    if ( auto result = FindHolder<T>() )
    {
        result->m_Signal.Emit( inEvent );
    }
}

template <typename T, typename Handler>
inline auto EventBus::Subscribe(Handler &&inHandler, LfToken inToken) noexcept
{
    return GetOrCreateHolder<T>()
        .m_Signal.Connect( std::forward<Handler>(inHandler), inToken );
}
    
}