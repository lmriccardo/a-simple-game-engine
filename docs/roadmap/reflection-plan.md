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

**Phase 2: Windows test with a throwaway module (done, Debug build only)**
- Load, register, construct, destroy, unload, rollback and reload all work. MSVC type names and ids match.
- A loaded DLL is locked; loading a temporary copy lets the original be rebuilt.
- `TypeIndexOf` differs per module, so a module must not use the editor's `EventBus`.
- A `std::error_code` made in the DLL does not equal the host's: none may cross the boundary.

**Phase 3: module loader (done: `ModuleLoader` and `ASGE_MODULE`)**
- `LoadModule`/`UnloadModule` return `Result`, roll back on failure and unload in reverse load order.
- `ASGE_MODULE_EXPORT` macro, an entry point returning `bool`, and an ABI version (including Debug/Release) checked first.
- Load a temporary copy of the DLL, so rebuilding is not blocked by the file lock.
- The module only registers types: ASGE is static, so it must not use the editor's `EventBus`.

**Phase 4: editor integration (done, awaiting a manual test)**
- Generated projects get a `SHARED` module target next to the game executable.
- The quest editor reads events and fields from the loaded types, and reloads after a build.
- Actions and conditions are types too, derived from `quest::Action` or `quest::Condition`; their fields are the arguments. There is no vocabulary file.

**Each phase** ships with its tests and can be merged on its own.
**Decide:** OK to drop `m_`? OK to keep the module registration-only? Keep actions and conditions in XML?
