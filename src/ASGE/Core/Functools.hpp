#pragma once

#include <type_traits>
#include <tuple>
#include <functional>
#include <memory>
#include "Traits.hpp"
#include "TraitFunctions.hpp"

namespace asge::functools
{

/**
 * @brief Wraps a member function and a weakly-held object into a callable.
 *
 * Takes a member function pointer and a shared_ptr to the object and returns
 * a lambda that, when invoked, locks the weak_ptr to the object. If the
 * object is still alive it calls the member function with the lambda's
 * arguments, otherwise it silently does nothing. The lambda never keeps the
 * object alive, so it is safe to store in a signal slot.
 */
template<typename T, typename Callable>
requires traits::MemberFunctionOf<Callable, T>
auto MakeCallback( Callable&& inFunc, std::shared_ptr<T> inPtr )
{
    std::weak_ptr<T> wptr = inPtr;
    return [ wptr, func = std::forward<Callable>(inFunc)](auto&&... args)
    {
        if ( std::shared_ptr<T> sptr = wptr.lock() )
        {
            ( sptr.get()->*func )( std::forward<decltype(args)>(args)... );
        }
    };
}

/**
 * @brief Raw-pointer overload of MakeCallback.
 *
 * Same wrapper, but inPtr is not tracked: the object must outlive every
 * invocation of the returned callable, otherwise calling it is undefined
 * behavior (typically a crash).
 */
template<typename T, typename Callable>
requires traits::MemberFunctionOf<Callable, T>
auto MakeCallback( Callable&& inFunc, T* inPtr )
{
    return [inPtr, func = std::forward<Callable>(inFunc)](auto&&... args)
    {
        ( inPtr->*func )( std::forward<decltype(args)>(args)... );
    };
}

/**
 * @brief A callable bundled with its arguments, invoked later with no arguments.
 *
 * Stores decayed copies of the function and its arguments (a deferred call,
 * like std::bind without placeholders). Call() applies them; it is virtual so
 * subclasses can wrap the invocation.
 */
template<typename _Callable, typename... _Args>
class Callable
{
protected:
    std::decay_t<_Callable>            m_Func; // The stored function
    std::tuple<std::decay_t<_Args>...> m_Args; // The stored arguments

    // Take the return type from function signature
    using return_type = typename traits::return_type_t<std::decay_t<_Callable>>;
public:
    /**
     * @brief Stores inFn and inArgs for a later Call().
     *
     * Both are forwarded into decayed storage (moved when passed as rvalues).
     */
    Callable( _Callable&& inFn, _Args&&... inArgs )
    : m_Func( std::forward<_Callable>( inFn ) )
    , m_Args( std::forward<_Args>(inArgs)... )
    {}

    /**
     * @brief Virtual destructor so derived types are destroyed through the interface.
     */
    virtual ~Callable() = default;

    /**
     * @brief Move constructor.
     *
     * Defaulted; moves each member.
     */
    Callable( Callable&& )            = default;

    /**
     * @brief Move assignment.
     *
     * Defaulted; assigns each member.
     */
    Callable& operator=( Callable&& ) = default;

    /**
     * @brief Invokes the stored function with the stored arguments.
     *
     * Uses std::apply and returns whatever the function returns. It can be
     * called more than once, so arguments are not consumed.
     */
    virtual return_type Call()
    {
        return std::apply( m_Func, m_Args );
    }

    /**
     * @brief Same as Call(), so the object can be used like a nullary function.
     */
    return_type operator()()
    {
        return Call();
    }
};

namespace _internal
{

/**
 * @brief Recursive right-to-left walk backing ReduceTuple().
 *
 * See its docs for the actual fold order and the reasoning behind the fold-
 * type return.
 */
template<std::size_t Icurr, std::size_t Iend, typename Tuple, typename BinOp>
auto ReduceTupleImpl( Tuple const& t, BinOp&& b )
    -> asge::traits::tuple_fold_type_t<Tuple>
{
    auto c = asge::traits::get_element_as_fold_type<Icurr>(t);
    if constexpr ( Icurr + 1 == Iend ) return c;
    else {
        return b( ReduceTupleImpl<Icurr+1,Iend>(t, std::forward<BinOp>(b)), c );
    }
}

}

/**
 * @brief Right-associative fold over a tuple's elements, no separate seed.
 *
 * The last element seeds the accumulator, then @c b(accumulator, element) is
 * applied leftward; (c0, c1, c2) gives @c b(b(c2, c1), c0). Everything passed
 * to @c b has Tuple's fold type (the shared element type, else a
 * @c std::variant of them), which @c b must also return. Needs 2+ elements.
 */
template<typename Tuple, typename BinOp>
requires (std::tuple_size_v<Tuple> >= 2)
auto ReduceTuple( Tuple const& t, BinOp&& b )
{
    constexpr std::size_t Size = std::tuple_size_v<Tuple>;
    return _internal::ReduceTupleImpl<0, Size>(t, std::forward<BinOp>(b));
}

namespace _internal
{

/**
 * @brief Invokes c on each already-unpacked element and collects the results.
 *
 * C is taken by lvalue here (not forwarded) since it is reused once per
 * element rather than consumed by a single call.
 */
template<typename Callable, typename ... Args>
auto MapTupleImplV2( Callable&& c, Args&&... args )
{
    return std::make_tuple( std::invoke(c, std::forward<Args>(args))... );
}

/**
 * @brief Unpacks t's elements via the index pack and hands them to MapTupleImplV2.
 */
template<typename Tuple, typename Callable, std::size_t ... Is>
auto MapTupleImpl( Tuple&& t, Callable&& c, std::index_sequence<Is...> )
{
    return MapTupleImplV2( std::forward<Callable>(c),std::get<Is>(std::forward<Tuple>(t))... );
}

}

/**
 * @brief Applies a callable to every element of a tuple, collecting the results.
 *
 * Each element is passed to @c c independently via std::invoke, so @c c may
 * be generic or overloaded when Tuple is heterogeneous. The result tuple's
 * element types are whatever @c c returns for each input, decayed the same
 * way std::make_tuple decays its arguments. Returns a new tuple holding
 * std::invoke(c, element) for every element of t.
 */
template<typename Tuple, typename Callable>
auto MapTuple( Tuple&& t, Callable&& c )
{
    constexpr std::size_t N = std::tuple_size_v<std::remove_reference_t<Tuple>>;
    return _internal::MapTupleImpl(
        std::forward<Tuple>(t), std::forward<Callable>(c),
        std::make_index_sequence<N>{}
    );
}

/**
 * @brief Concatenates two tuples into one, preserving element order.
 *
 * Returns a new tuple holding t1's elements followed by t2's. A thin wrapper
 * over std::tuple_cat that forwards both arguments.
 */
template<typename Tuple1, typename Tuple2>
auto ConcatTuples( Tuple1&& t1, Tuple2&& t2 )
{
    return std::tuple_cat( std::forward<Tuple1>(t1), std::forward<Tuple2>(t2) );
}

/**
 * @brief Returns a new tuple with value inserted at the front of t.
 *
 * The result is (value, t...). value is decayed the way std::make_tuple
 * decays it, and t's elements follow unchanged.
 */
template<typename T, typename Tuple>
auto PrependToTuple( T&& value, Tuple&& t )
{
    return std::tuple_cat( std::make_tuple(std::forward<T>(value)), std::forward<Tuple>(t) );
}

/**
 * @brief Calls `inFn.template operator()<T>()` for each element type T of Tuple, in order.
 *
 * Tuple is only a type list; no tuple object is created.
 */
template<typename Tuple, typename Callable>
requires (traits::InvocableForAllTypes<Tuple, std::remove_cvref_t<Callable>>::value)
void ForEachTupleType(Callable&& inFn)
{
    [&]<typename ...Ts>(std::type_identity<std::tuple<Ts...>>)
    {
        ( inFn.template operator()<Ts>(), ... );
    }(std::type_identity<Tuple>{});
}
}