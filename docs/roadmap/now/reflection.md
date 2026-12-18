# Plan: reflected quest events, loaded from a game DLL
<!-- name: Reflection and game modules -->
<!-- summary: Quest events from reflected types loaded from a game DLL; field attributes are done. -->

**Goal:** the editor loads the game's module and learns its quest events from reflection, with no hand-written field list.
Follows `docs/theory/Dynamic loading of game modules (DLL plugins).md`. ECS and serialization are out of scope.

**Phase 1: quest events from `Reflect<T>` (done)**
- Add an `ASGE_REFLECT( Type, fields... )` macro, and a variant that names parents.
- Game events stay plain structs: no base class or marker. The module registers them; one that is not an action or a condition is offered as an event.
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
- `ModuleLoader::Load` returns a `Result`, roll back on failure and unload in reverse load order.
- `ASGE_MODULE_EXPORT` macro, an entry point returning `bool`, and an ABI version (including Debug/Release) checked first.
- Load a temporary copy of the DLL, so rebuilding is not blocked by the file lock.
- The module only registers types: ASGE is static, so it must not use the editor's `EventBus`.

**Phase 4: editor integration (done)**
- Generated projects get a `MODULE` library target next to the game executable.
- The quest editor reads events, actions, conditions and their fields from the loaded types, and reloads after a build.
- Actions and conditions are types too, derived from `quest::Action` or `quest::Condition`; their fields are the arguments. There is no vocabulary file.

**Phase 5: field attributes (done)**
- A reflected field can carry attributes: any constexpr type attached in `ASGE_REFLECT` with `Field<&T::m_X>( attrs... )`, read back with `FieldInfo::Attribute<A>()` or `Has<A>()`. Reflection stores them and never interprets them, so each system (quests, serializers, the editor) defines its own.
- Two stock attributes: `Hidden` (tools should not offer the field) and `Range<T>` (numeric bounds).
- An attribute that does not fit its field, such as a `Range<float>` on a `bool` or a string, fails to compile.
- Quests skip `Hidden` fields: they are not filters or action and condition arguments, and the editor does not list them.
- Plain `&T::m_X` entries keep working. `FieldInfo` grew, so every game module must be rebuilt.

**Later, each with its own plan and PR**
- **Leaf codec:** one format-neutral conversion between a leaf type (bool, numbers, string, name ids) and a value, shared by TOML, XML, the inspector and quests.
- **Reflection-driven serialization:** write and read reflected structs by walking their fields, with the hand-written serializers kept for what reflection cannot express (references, markers, tagged types).

**Each phase** ships with its tests and can be merged on its own.
**Not yet verified:** module loading in Release and on Linux.
