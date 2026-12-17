#pragma once

#include <vector>

#include <ASGE/Core/Filesystem/FileData.hpp>

#include "Module.hpp"

struct SDL_SharedObject;

namespace asge::reflection
{

/**
 * @brief Loads modules into a TypeRegistry and unloads them in reverse load order.
 *
 * Must not outlive the registry.
 */
class ModuleLoader
{
    /** @brief One loaded module. */
    struct LoadedModule
    {
        SDL_SharedObject*         m_Handle; // The open library
        filesystem::Path          m_Copy;   // Temporary file it was loaded from
        std::vector<rtti::TypeId> m_Types;  // What it added to the registry
    };

    TypeRegistry&             m_Registry; // Where modules register
    std::vector<LoadedModule> m_Modules;  // In load order

public:
    /** @brief A loader filling inRegistry. */
    explicit ModuleLoader( TypeRegistry& inRegistry ) : m_Registry( inRegistry ) {}

    ModuleLoader( ModuleLoader const& ) = delete;
    ModuleLoader& operator=( ModuleLoader const& ) = delete;

    /** @brief Unloads everything, as UnloadAll(). */
    ~ModuleLoader() { UnloadAll(); }

    /**
     * @brief Loads a copy of the module at inPath and returns the ids of the types it added.
     *
     * The original stays free to be rebuilt. A failed load leaves the registry unchanged.
     */
    Result<std::vector<rtti::TypeId>> Load( filesystem::Path const& inPath );

    /**
     * @brief Unregisters the last module's types and closes it; false if none is loaded.
     *
     * First destroy its objects and drop any TypeInfo, FieldInfo or FieldRef of its types.
     */
    bool UnloadLast();

    /** @brief UnloadLast() until no module is left. */
    void UnloadAll();

    /** @brief Number of loaded modules. */
    [[nodiscard]] std::size_t Count() const noexcept { return m_Modules.size(); }
};

} // namespace asge::reflection
