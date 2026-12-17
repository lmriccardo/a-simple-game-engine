# Plan: reflected quest events, loaded from a game DLL

**Goal:** the editor loads the game's module and learns its quest events from reflection, with no hand-written field list.
Follows `docs/theory/Dynamic loading of game modules (DLL plugins).md`. ECS and serialization are out of scope.

**Phase 1: quest events from `Reflect<T>` (no DLL yet)**
- Add an `ASGE_REFLECT( Type, fields... )` macro, and a variant that names parents.
- Game events stay plain structs: no base class or marker. The module registers them, and each is offered as an event.
- `Register<T>( "EnemyKilled" )` takes its fields from reflection. The editor uses the unqualified type name, so keep them equal.
- Field names drop the `m_` prefix and lowercase the first letter, so existing quest files (`target`) keep loading.
- Fields with no filter type are skipped instead of failing registration.
- Include inherited fields. Move the demo, the tests and the generated `RegisterQuests` over.

**Phase 2: Windows test with a throwaway module**
- Load, register, construct, destroy, unload, reload. Check the MSVC type names match across modules.
- `Construct`/`Destroy` already allocate and free inside the module (option A, your latest change).

**Phase 3: module loader**
- `LoadModule`/`UnloadModule` return `Result`, roll back on failure and unload in reverse load order.
- `ASGE_MODULE_EXPORT` macro and an ABI version checked before the entry point is called.
- Load a temporary copy of the DLL, so rebuilding is not blocked by the file lock.
- The module only registers types: ASGE is static, so it must not use the editor's `EventBus`.

**Phase 4: editor integration**
- Generated projects get a `SHARED` module target next to the game executable.
- The quest editor reads events and fields from the loaded types, and reloads after a build.
- Actions and conditions are names, not types: keep the XML vocabulary for them for now.

**Each phase** ships with its tests and can be merged on its own.
**Decide:** OK to drop `m_`? OK to keep the module registration-only? Keep actions and conditions in XML?
