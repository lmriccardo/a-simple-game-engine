# Dynamic loading of game modules (DLL plugins)

Dec 17, 2026 · @Riccardo

Game data such as quests lives in a separate DLL that the editor loads at runtime, and the DLL registers its reflected types the moment it is loaded. Unloading removes exactly those types again, so the editor can reload a module without restarting.

## Overview

Three pieces cooperate, and none of them knows more than it needs to:

| Piece | Lives in | Job |
| --- | --- | --- |
| Module (the DLL) | Game code | Defines its types and exports one function that registers them |
| Loader (`LoadModule` / `UnloadModule`) | Editor | Opens the library, calls the entry point, remembers which types the module added |
| `TypeRegistry` | Engine/editor | Stores `TypeInfo` by name and by id; knows nothing about modules |

The split is deliberate: the registry only offers `RegisterType` and `UnregisterType`. Everything about modules (which types came from which DLL) is tracked by the loader through a decorator, so the registry stays reusable and simple.

Type identity is the qualified name (for example `game::BossQuest`), hashed to a `TypeId` with FNV-1a. The same name gives the same id in the editor and in every DLL, which is what makes cross-module lookups work. Ids are runtime values only and are never written to disk; saved data uses names.

## The module side

A module exports one C function with a fixed name. The editor looks it up by that name after opening the library.

```cpp
extern "C" bool asge_register_types( ITypeRegistry& registry )
{
    registry.Register<game::Quest>();
    registry.Register<game::BossQuest>();
    return true;
}
```

`Register<T>()` is a non-virtual template on `ITypeRegistry`. It builds a plain `TypeInfo` inside the DLL and hands it to the virtual `RegisterType( TypeInfo const& )`, so the registry copies it and does its own allocation and map growth in its own module. Nothing with a non-trivial allocation crosses the boundary.

The return value matters: `false` means the module failed half way, and the loader rolls back everything it registered.

Rules for the DLL author:

- Every reflected type needs a `Reflect<T>` specialization and must be default constructible.
- The function must be exported with C linkage. With `-fvisibility=hidden` it also needs the export attribute from the platform notes below.
- Register a base class in the same module or in one loaded earlier, so name-based lookups such as \`IsA( "game::BossQuest", "game::Quest" )\` can find both types.
- Do not keep registry pointers after the function returns.

## The editor side

The editor never hands the real registry to the DLL. It wraps it in a `RecordingRegistry`, a decorator that implements `ITypeRegistry`, forwards every call to the real registry, and records the ids of the types that were newly added. That list is the module’s footprint.

```cpp
struct LoadedModule
{
    void*                  m_Handle = nullptr;
    std::vector<TypeId>    m_Types;      // everything this module added
};

std::optional<LoadedModule> LoadModule( TypeRegistry& real, char const* path )
{
    void* lib = dlopen( path, RTLD_NOW );              // LoadLibrary on Windows
    if ( !lib ) return std::nullopt;

    auto entry = reinterpret_cast<bool(*)( ITypeRegistry& )>( dlsym( lib, "asge_register_types" ) );
    RecordingRegistry recorder{ real };

    if ( !entry || !entry( recorder ) )
    {
        for ( TypeId id : recorder.Added() ) real.UnregisterType( id );   // rollback
        dlclose( lib );
        return std::nullopt;
    }
    return LoadedModule{ lib, recorder.Added() };
}

void UnloadModule( TypeRegistry& real, LoadedModule& module )
{
    for ( TypeId id : module.m_Types ) real.UnregisterType( id );        // BEFORE dlclose
    dlclose( module.m_Handle );
    module = {};
}
```

Three behaviours follow from this design:

- `RegisterType` returns `nullptr` on a name or hash collision, and the recorder does not record that type, so a rollback never removes a type that belongs to another module.
- A failing entry point leaves the registry exactly as it was before the load.
- `TypeRegistry` has no `BeginModule` / `EndModule`: it does not need to know that modules exist.

## Unloading and hot reload

Unloading is only safe if nothing from the DLL is still reachable. The code and the static data of the module disappear at `dlclose` / `FreeLibrary`, so any pointer into them dangles. The editor follows this order:

1. Destroy every object whose type comes from the module (through `TypeInfo::Destroy`, while the type still exists).
2. Drop every cached `TypeInfo const*`, `FieldInfo const*` and `FieldRef`. Keep names or ids and resolve them again after a reload.
3. Call `UnregisterType` for each id the module added.
4. Close the library.

When several modules are loaded, unload them in reverse load order, because a later module may derive from a type of an earlier one.

Hot reload is unload followed by load of the same path, and the test confirmed that the type is found again afterwards. On Windows the loaded DLL file is locked, so a rebuild fails while it is loaded. The usual fix is to copy the DLL to a temporary name and load the copy. This copy step has not been tested yet.

## Memory across modules

An object must be freed by the module that allocated it. `Construct` and `Destroy` are inline header code, so they run in whichever module calls them. If the editor constructs an object and the DLL destroys it (or the reverse), allocation and free can land in two different heaps. On Windows with separate CRTs this corrupts memory; on Linux with a shared libc it usually works but is still not guaranteed.

Two ways to keep both operations in one module:

| Option | How it works | Trade-off |
| --- | --- | --- |
| A. The type’s own lambdas | `m_Construct` / `m_Destroy` are captureless lambdas created inside the DLL by `MakeTypeInfo<T>()`; they allocate and free there | Simple and already close to the current code; the editor must always go through `TypeInfo` and never `delete` directly |
| B. Engine-owned memory | The engine exports an allocator or arena; the DLL constructs with placement new into it and destroys by calling the destructor only | One allocator for everything and no per-module heaps; needs an allocator interface and a decision on who owns the pool |

Both options need the same rule: the pointer travels as `void*` inside an `ObjectRef`, and the only code that frees it is the `Destroy` that belongs to its `TypeInfo`.

The choice is open and is listed under decisions below.

## Platform notes

The same design maps to both platforms, with these differences:

|  | Linux (tested) | Windows (not tested) |
| --- | --- | --- |
| Open | `dlopen( path, RTLD_NOW )` | `LoadLibraryW( path )` |
| Find the entry point | `dlsym` | `GetProcAddress` |
| Close | `dlclose` | `FreeLibrary` |
| Export | `__attribute__((visibility("default")))` with `-fvisibility=hidden` | `__declspec(dllexport)` |
| Rebuild while loaded | Allowed | Blocked by the file lock, so load a temporary copy |
| Type names | `__PRETTY_FUNCTION__` | `__FUNCSIG__` branch, untested |

A small macro hides the export difference:

```cpp
#if defined( _WIN32 )
    #define ASGE_MODULE_EXPORT extern "C" __declspec( dllexport )
#else
    #define ASGE_MODULE_EXPORT extern "C" __attribute__(( visibility( "default" ) ))
#endif

ASGE_MODULE_EXPORT bool asge_register_types( ITypeRegistry& registry );
```

Because type ids are a hash of the qualified name and not the address of a static, the editor and a DLL compute the same id for `game::Quest`. The earlier address-based scheme gave different ids per module; this was shown by test.

One item is not built yet: an ABI version exported next to the entry point (for example `asge_module_abi_version()`), checked by the loader before it calls anything. It lets the editor refuse a module built against an incompatible `TypeInfo` layout.

## Test status and open decisions

The Linux path is verified with real `dlopen` / `dlclose`, on GCC 13 and Clang 18 (`-std=c++20 -Wall -Wextra -pedantic`). Windows and MSVC are not verified.

| Scenario | Result |
| --- | --- |
| Load `libgame_a` (`game::Quest`, `game::BossQuest`) | 2 types registered |
| Construct a `BossQuest` through its `TypeInfo`, set inherited and own fields | The DLL’s own check confirmed the real struct |
| Load `libgame_b`, which registers one type and returns `false` | Rolled back, 1 type removed |
| Unload `libgame_a` | 2 types removed, `dlclose` returned 0 |
| Reload `libgame_a` | Type found again |
| Type id of `Player` in the exe and in a shared library | Equal with name hashing; different with the old address scheme |

**Open decisions**

- [ ] Same-module allocation: option A (the type’s own lambdas) or option B (engine-owned memory).
- [ ] Write a macro that generates `asge_register_types` from one line per type, or keep writing the entry point by hand.
- [ ] Add the ABI version check to the entry point.
- [ ] Add a compile-time check that field names are unique within a type.
- [ ] Test on Windows: `LoadLibrary`, the MSVC type-name branch, DLL file locking and the temporary-copy reload.
