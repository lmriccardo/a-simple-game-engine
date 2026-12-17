#pragma once

#include <cstdint>
#include <string_view>
#include <type_traits>

namespace asge::rtti
{

using TypeId = std::uint64_t;
using TypeIndex = std::uint32_t;

namespace detail
{

/** @brief s without prefix, or s unchanged if it does not start with it. */
constexpr std::string_view StripPrefix( std::string_view s, std::string_view prefix ) noexcept
{
    if ( s.starts_with( prefix ) ) s.remove_prefix( prefix.size() );
    return s;
}

/** @brief Everything after the last "::", or the whole string if there is none. */
constexpr std::string_view LastSegment( std::string_view s ) noexcept
{
    auto const pos = s.rfind( "::" );
    return pos == std::string_view::npos ? s : s.substr( pos + 2 );
}

#if defined(__clang__) || defined(__GNUC__)
/** @brief The template argument following marker in a __PRETTY_FUNCTION__ string. */
constexpr std::string_view AfterMarker( std::string_view sig, std::string_view marker ) noexcept
{
    auto const start = sig.find( marker ) + marker.size();
    auto const semi  = sig.find( ';', start );
    auto const stop  = semi != std::string_view::npos ? semi : sig.rfind( ']' );
    return sig.substr( start, stop - start );
}
#endif

} // namespace detail

/**
 * @brief Qualified name of T, e.g. "asge::game::Velocity". Static lifetime, no allocation.
 *
 * The exact text of templates and unnamed-namespace types differs between compilers.
 */
template<typename T>
constexpr std::string_view TypeName() noexcept
{
#if defined(__clang__) || defined(__GNUC__)
    return detail::AfterMarker( __PRETTY_FUNCTION__, "T = " );
#elif defined(_MSC_VER)
    constexpr std::string_view sig = __FUNCSIG__;
    constexpr std::string_view open = "TypeName<";
    constexpr auto start = sig.find( open ) + open.size();
    constexpr auto stop  = sig.rfind( ">(void)" );
    std::string_view name = sig.substr( start, stop - start );
    name = detail::StripPrefix( name, "struct " );
    name = detail::StripPrefix( name, "class " );
    name = detail::StripPrefix( name, "enum " );
    name = detail::StripPrefix( name, "union " );
    return name;
#else
    static_assert( sizeof(T) == 0, "TypeName: unsupported compiler" );
#endif
}

/** @brief Name of the member behind a member pointer, e.g. &Velocity::dx -> "dx". */
template<auto Ptr>
constexpr std::string_view MemberName() noexcept
{
#if defined(__clang__) || defined(__GNUC__)
    return detail::LastSegment( detail::AfterMarker( __PRETTY_FUNCTION__, "Ptr = " ) );
#elif defined(_MSC_VER)
    constexpr std::string_view sig = __FUNCSIG__;
    constexpr std::string_view open = "MemberName<";
    constexpr auto start = sig.find( open ) + open.size();
    constexpr auto stop  = sig.rfind( ">(void)" );
    auto name = detail::LastSegment( sig.substr( start, stop - start ) );
    return name.substr( 0, name.find( ')' ) ); // "pointer-to-member(&S::dx)" form
#else
    static_assert( sizeof(Ptr) == 0, "MemberName: unsupported compiler" );
#endif
}

/** @brief 64-bit FNV-1a hash of s. */
constexpr TypeId Fnv1a( std::string_view s ) noexcept
{
    TypeId h = 14695981039346656037ull;
    for ( char c : s ) { h ^= static_cast<unsigned char>( c ); h *= 1099511628211ull; }
    return h;
}

/**
 * @brief Id of T, the hash of its name; const/volatile are ignored.
 *
 * Same-named types in unnamed namespaces of different files share an id.
 */
template<typename T>
constexpr TypeId TypeIdOf() noexcept
{
    return Fnv1a( TypeName<std::remove_cv_t<T>>() );
}

/** @brief The process-wide counter TypeIndexOf draws new indices from. */
inline TypeIndex& NextIndexOf() noexcept
{
    static TypeIndex n = 0; return n;
}

/**
 * @brief Returns a small, dense unique index for type T.
 *
 * The order depends on first use, so never serialize it.
 */
template<typename T> inline TypeIndex TypeIndexOf() noexcept
{
    static TypeIndex const typeIndex = NextIndexOf()++;
    return typeIndex;
}

} // namespace asge::rtti
