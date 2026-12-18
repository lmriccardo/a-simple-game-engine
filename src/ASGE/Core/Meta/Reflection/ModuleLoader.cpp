#include "ModuleLoader.hpp"

#include <chrono>
#include <ranges>

#include <SDL3/SDL_loadso.h>

namespace
{

/** @brief inPath as UTF-8, the encoding SDL expects. */
asge::str::String ToUtf8( asge::filesystem::Path const& inPath )
{
    auto const text = inPath.u8string();
    return { text.begin(), text.end() };
}

/** @brief A temporary file name for a copy of inPath that no other load uses. */
asge::filesystem::Path CopyPathFor( asge::filesystem::Path const& inPath )
{
    static unsigned count = 0;
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();

    asge::filesystem::Path name = "asge_module_" + std::to_string( stamp ) + "_" + std::to_string( count++ ) + "_";
    name += inPath.filename();
    return std::filesystem::temp_directory_path() / name;
}

/** @brief Closes a library and deletes the temporary file it came from. */
void Close( SDL_SharedObject* inHandle, asge::filesystem::Path const& inCopy )
{
    SDL_UnloadObject( inHandle );
    std::error_code ec;
    std::filesystem::remove( inCopy, ec );
}

}

asge::Result<std::vector<asge::rtti::TypeId>>
asge::reflection::ModuleLoader::Load( filesystem::Path const& inPath )
{
    using Ret = Result<std::vector<rtti::TypeId>>;
    using errors::ModuleError;

    auto const copy = CopyPathFor( inPath );
    std::error_code ec;
    if ( !std::filesystem::copy_file( inPath, copy, ec ) ) return Ret::Err(
        make_error_code( ModuleError::CopyFailed ), ToUtf8( inPath ) + ": " + ec.message() );

    SDL_SharedObject* handle = SDL_LoadObject( ToUtf8( copy ).c_str() );
    if ( !handle )
    {
        str::String detail = ToUtf8( inPath ) + ": " + SDL_GetError();
        std::filesystem::remove( copy, ec );
        return Ret::Err( make_error_code( ModuleError::OpenFailed ), std::move( detail ) );
    }

    auto fail = [&]( ModuleError inError ) {
        Close( handle, copy );
        return Ret::Err( make_error_code( inError ), ToUtf8( inPath ) );
    };

    auto const abi   = reinterpret_cast<ModuleAbiFn>( SDL_LoadFunction( handle, k_ModuleAbiSymbol ) );
    auto const entry = reinterpret_cast<ModuleEntryFn>( SDL_LoadFunction( handle, k_ModuleEntrySymbol ) );
    if ( !abi || !entry )    return fail( ModuleError::MissingEntryPoint );
    if ( abi() != k_ModuleAbi ) return fail( ModuleError::AbiMismatch );

    RecordingRegistry recorder( m_Registry );
    bool registered = false;
    try { registered = entry( recorder ); }
    catch ( ... ) {} // Reported below, after rolling back

    if ( !registered )
    {
        for ( rtti::TypeId id : recorder.Added() | std::views::reverse ) m_Registry.UnregisterType( id );
        return fail( ModuleError::RegistrationFailed );
    }

    m_Modules.push_back( { handle, copy, recorder.Added() } );
    return Ret::Ok( recorder.Added() );
}

bool asge::reflection::ModuleLoader::UnloadLast()
{
    if ( m_Modules.empty() ) return false;

    LoadedModule const& module = m_Modules.back();
    for ( rtti::TypeId id : module.m_Types | std::views::reverse ) m_Registry.UnregisterType( id );
    Close( module.m_Handle, module.m_Copy );

    m_Modules.pop_back();
    return true;
}

void asge::reflection::ModuleLoader::UnloadAll()
{
    while ( UnloadLast() ) {}
}
