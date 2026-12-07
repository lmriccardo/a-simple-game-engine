#pragma once

#include <string>
#include <typeinfo>

// Platform/Compiler specific includes for demangling
#if defined(__GNUG__) || defined(__clang__)
    #include <cxxabi.h>
    #include <memory>
    #include <cstdlib>
#elif defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX // Prevent windows.h from defining min()/max() macros
    #endif
    #include <windows.h>
    #include <dbghelp.h>
    #pragma comment(lib, "dbghelp.lib")
#endif

namespace asge::rtti
{

using TypeId = std::uintptr_t;
using TypeIndex = std::uint32_t;

/**
 * @brief Returns the human-readable, demangled name of type @c T.
 *
 * Wraps compiler-specific RTTI demangling (@c abi::__cxa_demangle on
 * GCC/Clang, @c UnDecorateSymbolName on MSVC) behind a single portable call.
 * Falls back to the raw @c typeid(T).name() on unsupported compilers or if
 * demangling fails. The result is for logging and diagnostics: its exact text
 * differs between compilers.
 */
template <typename T>
std::string GetDemangledName() noexcept
{
    const char* raw_name = typeid(T).name();

#if defined(__GNUG__) || defined(__clang__)
    // GCC / Clang demangling via abi::__cxa_demangle
    int status = -1;
    std::unique_ptr<char, void(*)(void*)> demangled{
        abi::__cxa_demangle(raw_name, nullptr, nullptr, &status),
        std::free
    };
    return (status == 0) ? std::string(demangled.get()) : raw_name;

#elif defined(_MSC_VER)
    // MSVC typeid(T).name() is already human-readable for types.
    // If raw_name starts with '?', it's a mangled symbol needing UnDecorateSymbolName.
    if (raw_name[0] == '?') {
        char buffer[256];
        if (UnDecorateSymbolName(raw_name, buffer, sizeof(buffer), UNDNAME_COMPLETE)) {
            return std::string(buffer);
        }
    }
    return std::string(raw_name);

#else
    // Fallback for other compilers
    return std::string(raw_name);
#endif
}

/**
 * @brief Returns a unique id for type T, the address of a per-type tag.
 *
 * Exact type: cv/ref qualified variants get different ids. Ids differ
 * between runs, so never serialize them.
 */
template<typename T> inline TypeId TypeIdOf() noexcept 
{ 
    static char tag; 
    return reinterpret_cast<TypeId>(&tag);
}

/**
 * @brief The process-wide counter TypeIndexOf draws new indices from.
 *
 * Returned by reference so TypeIndexOf can increment it.
 */
inline TypeIndex& NextIndexOf() noexcept
{
    static TypeIndex n = 0; return n;
}

/**
 * @brief Returns a small, dense unique index for type T.
 *
 * Assigned from NextIndexOf() on the first call for T, then fixed for the
 * rest of the process; the order depends on first use, so never serialize it.
 */
template<typename T> inline TypeIndex TypeIndexOf() noexcept
{
    static TypeIndex const typeIndex = NextIndexOf()++;
    return typeIndex;
}

}
