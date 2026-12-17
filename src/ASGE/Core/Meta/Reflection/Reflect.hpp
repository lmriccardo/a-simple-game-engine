#pragma once

#include <array>
#include <span>
#include <tuple>
#include <utility>

#include "FieldInfo.hpp"

namespace asge::reflection
{

/**
 * @brief Specialize to make a class reflectable.
 *
 * A specialization declares `using has_reflect = void;` and optionally
 * `k_Fields` (tuple of member pointers) and `Parents` (a base or a tuple of public bases).
 */
template<typename T> struct Reflect;

template<typename T> concept HasReflector = requires { typename Reflect<T>::has_reflect; };
template<typename T> concept HasReflectorFields = HasReflector<T> && requires { Reflect<T>::k_Fields; };
template<typename T> concept HasParentAlias = HasReflector<T> && requires { typename Reflect<T>::Parents; };

/** @brief The member pointers T itself reflects; empty tuple if none. */
template<typename T>
constexpr auto OwnFieldPtrs() noexcept
{
    if constexpr ( HasReflectorFields<T> ) return Reflect<T>::k_Fields;
    else return std::tuple<>{};
}

template<typename T>
inline constexpr std::size_t k_OwnFieldCount =
    std::tuple_size_v<std::remove_cvref_t<decltype(OwnFieldPtrs<T>())>>;

template<typename T>     struct AsTuple { using type = std::tuple<T>; };
template<typename... Ts> struct AsTuple<std::tuple<Ts...>> { using type = std::tuple<Ts...>; };

// Direct parents of T, as a tuple
template<typename T> struct ParentsOf { using type = std::tuple<>; };
template<HasParentAlias T>
struct ParentsOf<T> { using type = typename AsTuple<typename Reflect<T>::Parents>::type; };
template<typename T> using ParentsT = typename ParentsOf<T>::type;

// Parents and their ancestors, as a tuple
template<typename T> struct AncestorsOf;
template<typename Tuple> struct AncestorsOfList;
template<typename... Ts> struct AncestorsOfList<std::tuple<Ts...>>
{
    using type = decltype( std::tuple_cat( std::declval<std::tuple<Ts>>()...,
        std::declval<typename AncestorsOf<Ts>::type>()... ) );
};
template<typename T> struct AncestorsOf { using type = typename AncestorsOfList<ParentsT<T>>::type; };

/** @brief An ancestor's field plus the cast from the derived object to that ancestor. */
struct InheritedField
{
    FieldInfo const* m_Info { nullptr };    // The ancestor's field
    void* ( *m_Upcast )( void* ) = nullptr; // Derived* -> ancestor*
};

/** @brief Builds one FieldInfo per member pointer in Tuple. */
template<auto const& Tuple, std::size_t... Is>
auto FieldInfoArrayOf( std::index_sequence<Is...> )
{
    return std::array<FieldInfo, sizeof...( Is )>{ FieldInfo::Make<std::get<Is>( Tuple )>()... };
}

/** @brief T's own fields, in k_Fields order. Static lifetime. */
template<HasReflectorFields T>
std::span<FieldInfo const> FieldInfoOf()
{
    static auto const fields = FieldInfoArrayOf<Reflect<T>::k_Fields>(
        std::make_index_sequence<k_OwnFieldCount<T>>{} );
    return fields;
}

/** @brief Fills the inherited field table of T from its ancestors As. */
template<typename T, typename... As>
std::span<InheritedField const> InheritedFieldsOfImpl( std::type_identity<std::tuple<As...>> )
{
    static auto const table = []
    {
        std::array<InheritedField, ( std::size_t{0} + ... + k_OwnFieldCount<As> )> arr{};
        [[maybe_unused]] std::size_t k { 0 };
        ([&]<typename A>( std::type_identity<A> )
        {
            if constexpr ( HasReflectorFields<A> )
            {
                auto up = []( void* p ) -> void* { return static_cast<A*>( static_cast<T*>( p ) ); };
                for ( FieldInfo const& f : FieldInfoOf<A>() ) arr[k++] = InheritedField{ &f, up };
            }
        }( std::type_identity<As>{} ), ...);
        return arr;
    }();

    return table;
}

/** @brief The fields T inherits from its ancestors. Static lifetime. */
template<typename T>
std::span<InheritedField const> InheritedFieldsOf()
{
    return InheritedFieldsOfImpl<T>( std::type_identity<typename AncestorsOf<T>::type>{} );
}

/** @brief The ids of the ancestor types As. */
template<typename... As>
std::span<rtti::TypeId const> AncestorIdsImpl( std::type_identity<std::tuple<As...>> )
{
    static std::array<rtti::TypeId, sizeof...( As )> const ids{ rtti::TypeIdOf<As>()... };
    return ids;
}

/** @brief TypeIdOf every ancestor of T. Static lifetime. */
template<typename T>
std::span<rtti::TypeId const> AncestorIdsOf()
{
    return AncestorIdsImpl( std::type_identity<typename AncestorsOf<T>::type>{} );
}

} // namespace asge::reflection
