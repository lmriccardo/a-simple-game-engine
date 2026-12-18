#pragma once

#include <array>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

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

/** @brief A member pointer and the attributes attached to it; built by Field(). */
template<auto Ptr, typename... As>
struct AttributedField
{
    static constexpr auto k_Ptr = Ptr; // The member
    std::tuple<As...>     m_Attrs;     // Its attributes
};

/**
 * @brief Attaches attributes to a member in ASGE_REFLECT: Field<&T::m_X>( Hidden{} ).
 *
 * Attributes are any constexpr-constructible types; consumers define their own.
 */
template<auto Ptr, typename... As>
requires std::is_member_object_pointer_v<decltype( Ptr )>
[[nodiscard]] constexpr AttributedField<Ptr, As...> Field( As... inAttrs )
{
    using Member = std::remove_cvref_t<traits::MemberTypeT<decltype( Ptr )>>;
    static_assert( ( k_AttributeFits<As, Member> && ... ), "an attribute does not fit the type of this field" );
    return { { inAttrs... } };
}

/** @brief One AttrEntry per attribute of inAttrs, pointing into it. */
template<typename... As>
constexpr std::array<AttrEntry, sizeof...( As )> AttrEntriesOf( std::tuple<As...> const& inAttrs )
{
    return std::apply( []( As const&... inValues )
    {
        return std::array<AttrEntry, sizeof...( As )>{ AttrEntry{ rtti::TypeIdOf<As>(), &inValues }... };
    }, inAttrs );
}

/** @brief The FieldInfo of entry I of Tuple: a member pointer or a Field(). */
template<auto const& Tuple, std::size_t I>
FieldInfo FieldInfoAt()
{
    using Entry = std::remove_cvref_t<std::tuple_element_t<I, std::remove_cvref_t<decltype( Tuple )>>>;
    if constexpr ( std::is_member_object_pointer_v<Entry> )
        return FieldInfo::Make<std::get<I>( Tuple )>();
    else
    {
        static constexpr auto k_Attrs = AttrEntriesOf( std::get<I>( Tuple ).m_Attrs );
        return FieldInfo::Make<Entry::k_Ptr>( std::span<AttrEntry const>{ k_Attrs } );
    }
}

/** @brief Builds one FieldInfo per entry in Tuple. */
template<auto const& Tuple, std::size_t... Is>
auto FieldInfoArrayOf( std::index_sequence<Is...> )
{
    return std::array<FieldInfo, sizeof...( Is )>{ FieldInfoAt<Tuple, Is>()... };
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

/** @brief Every field accessible through a T: its own first, then inherited ones. */
template<typename T>
std::vector<FieldRef> FieldRefsOf()
{
    std::vector<FieldRef> refs;
    if constexpr ( HasReflectorFields<T> )
    {
        for ( FieldInfo const& info : FieldInfoOf<T>() )
            refs.push_back( { &info, rtti::TypeIdOf<T>(), nullptr } );
    }
    for ( InheritedField const& field : InheritedFieldsOf<T>() )
        refs.push_back( { field.m_Info, rtti::TypeIdOf<T>(), field.m_Upcast } );
    return refs;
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

#define ASGE_REFLECT_CONCAT_IMPL( a, b ) a##b
#define ASGE_REFLECT_CONCAT( a, b ) ASGE_REFLECT_CONCAT_IMPL( a, b )

// The global alias keeps Type's names from being looked up inside asge::reflection
#define ASGE_REFLECT_IMPL( Alias, Type, ... )                           \
    using Alias = Type;                                                 \
    template<> struct asge::reflection::Reflect<Alias>                  \
    {                                                                   \
        using has_reflect = void;                                       \
        using T = Alias;                                                \
        static constexpr auto k_Fields = std::make_tuple( __VA_ARGS__ );\
    }

#define ASGE_REFLECT_DERIVED_IMPL( Alias, BaseAlias, Type, Base, ... )  \
    using Alias = Type;                                                 \
    using BaseAlias = Base;                                             \
    template<> struct asge::reflection::Reflect<Alias>                  \
    {                                                                   \
        using has_reflect = void;                                       \
        using Parents = BaseAlias;                                      \
        using T = Alias;                                                \
        static constexpr auto k_Fields = std::make_tuple( __VA_ARGS__ );\
    }

/**
 * @brief Reflects Type with the given member pointers, where T names Type.
 *
 * Use at global scope: ASGE_REFLECT( game::EnemyKilled, &T::m_Target );
 */
#define ASGE_REFLECT( Type, ... ) \
    ASGE_REFLECT_IMPL( ASGE_REFLECT_CONCAT( AsgeReflected, __COUNTER__ ), Type, __VA_ARGS__ )

/** @brief ASGE_REFLECT for a type with one reflected public base. */
#define ASGE_REFLECT_DERIVED( Type, Base, ... )                          \
    ASGE_REFLECT_DERIVED_IMPL( ASGE_REFLECT_CONCAT( AsgeReflected, __COUNTER__ ), \
        ASGE_REFLECT_CONCAT( AsgeReflectedBase, __COUNTER__ ), Type, Base, __VA_ARGS__ )
