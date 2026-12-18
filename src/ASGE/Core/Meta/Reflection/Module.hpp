#pragma once

#include <cstdint>

#include "TypeRegistry.hpp"

/** @brief Exports a module function with C linkage. */
#if defined( _WIN32 )
    #define ASGE_MODULE_EXPORT extern "C" __declspec( dllexport )
#else
    #define ASGE_MODULE_EXPORT extern "C" __attribute__(( visibility( "default" ) ))
#endif

namespace asge::reflection
{

#if defined( _DEBUG )
inline constexpr std::uint64_t k_DebugBuild = 1;
#else
inline constexpr std::uint64_t k_DebugBuild = 0;
#endif

// Bump on any change to TypeInfo, FieldInfo or ITypeRegistry that keeps their sizes
inline constexpr std::uint64_t k_ModuleVersion = 1;

// What a module and its loader must agree on
inline constexpr std::uint64_t k_ModuleAbi = ( k_ModuleVersion << 32 )
    | ( std::uint64_t{ sizeof( TypeInfo ) } << 16 ) | ( std::uint64_t{ sizeof( FieldInfo ) } << 1 )
    | k_DebugBuild;

inline constexpr char const* k_ModuleAbiSymbol   = "asge_module_abi";      // Exported ABI getter
inline constexpr char const* k_ModuleEntrySymbol = "asge_register_types"; // Exported entry point

using ModuleAbiFn   = std::uint64_t (*)();
using ModuleEntryFn = bool (*)( ITypeRegistry& );

}

/**
 * @brief Defines a module's exports; follow it with the registration body.
 *
 * The body returns false to reject the load. It may only register types: the
 * module has its own copy of the engine's globals.
 */
#define ASGE_MODULE( registry )                                                             \
    ASGE_MODULE_EXPORT std::uint64_t asge_module_abi() { return asge::reflection::k_ModuleAbi; } \
    ASGE_MODULE_EXPORT bool asge_register_types( asge::reflection::ITypeRegistry& registry )
