#pragma once

#include <type_traits>
#include <vector>
#include <variant>
#include <tuple>
#include <functional>
#include <cstddef>

namespace asge::traits
{

// True for any std::vector<T, Alloc> specialization (see is_vector_v).
template<typename T>
struct is_vector : std::false_type {};

template<typename T, typename Alloc>
struct is_vector<std::vector<T, Alloc>> : std::true_type {};

template<typename T>
constexpr bool is_vector_v = is_vector<T>::value;

// True if T is one of the alternatives of the std::variant `Variant` (see variant_contains_v).
template<typename T, typename Variant>
struct variant_contains;

template<typename T, typename ...Ts>
struct variant_contains<T, std::variant<Ts...>>
    : std::disjunction<std::is_same<T, Ts>...> 
{};

template<typename T, typename Variant>
constexpr bool variant_contains_v = variant_contains<T, Variant>::value;

// Always false but dependent on the type, for static_assert in an unreachable if-constexpr branch.
template<typename>
inline constexpr bool always_false_v = false;

// Turns std::tuple<Ts...> into std::variant<Ts...>; any other type is left as it is.
template<typename T>
struct tuple_to_variant { using type = T; };

template<typename ... Ts>
struct tuple_to_variant<std::tuple<Ts...>> { using type = std::variant<Ts...>; };

template<typename T>
using tuple_to_variant_t = tuple_to_variant<T>::type;

// True if every element type of the std::tuple is the same (see tuple_is_homogeneous_v).
template<typename Tuple>
struct tuple_is_homogeneous;

template<typename T, typename... Rest>
struct tuple_is_homogeneous<std::tuple<T, Rest...>>
    : std::bool_constant<(std::is_same_v<T, Rest> && ...)>
{};

template<typename Tuple>
inline constexpr bool tuple_is_homogeneous_v = tuple_is_homogeneous<Tuple>::value;

// ---- trait: T if homogeneous, variant<Ts...> otherwise ----
template<typename Tuple, bool = tuple_is_homogeneous_v<Tuple>>
struct tuple_fold_type;

// homogeneous specialization: collapse to the single shared T
template<typename T, typename... Rest>
struct tuple_fold_type<std::tuple<T, Rest...>, true>
{
    using type = T;
};

// heterogeneous specialization: fall back to variant<Ts...>
template<typename... Ts>
struct tuple_fold_type<std::tuple<Ts...>, false>
{
    using type = std::variant<Ts...>;
};

template<typename Tuple>
using tuple_fold_type_t = typename tuple_fold_type<Tuple>::type;

template<typename T>
concept ParsableNumber = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

template<typename T, typename ...U>
struct is_any_same : std::disjunction<std::is_same<std::remove_cvref_t<T>,U>...>
{};

template<typename T, typename ...U>
inline constexpr bool is_any_same_v = is_any_same<T, U...>::value;


// Trait to extract various type of informations based on the callable
template<typename T>
struct function_trait;

// ─── Free function ───────────────────────────────────────────
template<typename RetType, typename... Args>
struct function_trait<RetType (*)(Args...)> 
{
    using return_type = RetType;
    using class_type  = void;
    using args_type   = std::tuple<Args...>;
};

// ─── Member function (all cv/ref qualifiers) ─────────────────
#define MEMBER_FUNCTION_TRAIT(CV, REF)                              \
template<typename RetType, typename ClassType, typename... Args>    \
struct function_trait<RetType(ClassType::*)(Args...) CV REF> {      \
    using return_type = RetType;                                    \
    using class_type  = ClassType;                                  \
    using args_type   = std::tuple<Args...>;                        \
};

MEMBER_FUNCTION_TRAIT(,)
MEMBER_FUNCTION_TRAIT(const,)
MEMBER_FUNCTION_TRAIT(volatile,)
MEMBER_FUNCTION_TRAIT(const volatile,)
MEMBER_FUNCTION_TRAIT(, &)
MEMBER_FUNCTION_TRAIT(const, &)
MEMBER_FUNCTION_TRAIT(, &&)
MEMBER_FUNCTION_TRAIT(const, &&)
MEMBER_FUNCTION_TRAIT(, noexcept)
MEMBER_FUNCTION_TRAIT(const, noexcept)

#undef MEMBER_FUNCTION_TRAIT

// ─── Functor / Lambda (delegates to operator()) ──────────────
//
// &T::operator() only names one addressable function when T's call
// operator isn't itself a template -- a generic lambda (e.g.
// `[](auto x){...}`) has no fixed signature to inspect until it's
// actually instantiated at a call site, so this specialization is gated
// on HasConcreteCallOperator. For a generic T, function_trait<T> is left
// incomplete instead of hard-erroring on decltype(&T::operator()); use
// HasFunctionTrait below to detect that, and prefer std::invocable over
// arity_v/arg_t when you just need to know if a generic callable accepts
// specific argument types.
template<typename T>
concept HasConcreteCallOperator = requires { &T::operator(); };

template<typename T>
requires HasConcreteCallOperator<T>
struct function_trait<T> : function_trait<decltype(&T::operator())>
{
    using class_type = void;
};

// ─── std::function ───────────────────────────────────────────
template<typename Ret, typename... Args>
struct function_trait<std::function<Ret(Args...)>> 
{
    using return_type = Ret;
    using class_type  = void;
    using args_type   = std::tuple<Args...>;
};

// ─── Convenience helpers ─────────────────────────────────────
template<typename T>
using return_type_t = typename function_trait<T>::return_type;

template<typename T>
using class_type_t  = typename function_trait<T>::class_type;

template<typename T>
using args_type_t   = typename function_trait<T>::args_type;

template<typename T, std::size_t N>
using arg_t = std::tuple_element_t<N, args_type_t<T>>;

template<typename T>
inline constexpr std::size_t arity_v = std::tuple_size_v<args_type_t<T>>;

/**
 * @brief True if function_trait<T> can actually describe T's call signature.
 *
 * False for a generic (templated) call operator, where there is no fixed
 * args_type/return_type to report. Guard arity_v/arg_t/args_type_t with this
 * in a requires-clause so they fail cleanly (SFINAE) rather than
 * hard-erroring on such a T.
 */
template<typename T>
concept HasFunctionTrait = requires { typename function_trait<T>::args_type; };

template<typename Callable, typename T>
concept MemberFunctionOf =
    std::is_member_function_pointer_v<std::remove_reference_t<Callable>> &&
    std::is_base_of_v<
        class_type_t<std::remove_reference_t<Callable>>,
        std::remove_reference_t<T>
    >;

template <typename F, typename T>
concept TypeInvocable = requires( F& inFn ) { inFn.template operator()<T>(); };

template <typename Tuple, typename F>
struct InvocableForAllTypes : std::false_type {};

template <typename... Ts, typename F>
struct InvocableForAllTypes<std::tuple<Ts...>, F>
    : std::bool_constant<( TypeInvocable<F, Ts> && ... )> {};

// Splits a pointer-to-member type M C::* into its class (ClassType) and member type (MemberType).
template<typename T> struct MemberPointerTrait;

template<typename M, typename C>
struct MemberPointerTrait<M C::*>
{
    using ClassType  = C;
    using MemberType = M;
};

template<typename T>
using MemberClassT = typename MemberPointerTrait<T>::ClassType;

template<typename T>
using MemberTypeT  = typename MemberPointerTrait<T>::MemberType;

/**
 * @brief Constrains to numeric types (integral or floating point, but not bool).
 */
template<typename T>
concept Numeric = 
    (    std::is_integral_v<std::remove_cvref_t<T>> 
      || std::is_floating_point_v<std::remove_cvref_t<T>> 
    ) && !std::is_same_v<std::remove_cvref_t<T>, bool>;

}
