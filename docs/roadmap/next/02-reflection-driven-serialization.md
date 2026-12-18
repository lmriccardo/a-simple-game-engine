# Reflection-driven serialization

## Goal
Write and read reflected structs by walking their fields, so a plain-data component
needs no hand-written `Serializer<T>`. Today every component has a hand-written
`ToToml` / `FromToml` (see `Game/Scene/Serialize.hpp`).

## Depends on
[Leaf codec](01-leaf-codec.md). Do not start before it. Own branch and PR.

## First step
Count how many components are plain data and write the number here. If most carry
references or renamed keys, the gain is smaller than it looks and this plan shrinks.

## Design
```
Write(obj, table):
  for each field of the object's TypeInfo:
    known leaf      -> codec: Scalar -> table.Set(key, value)
    reflected class -> recurse into table.Table(key)
    container       -> format-specific code
    else            -> skip or report
```
Reading is the same walk over a default-constructed object, so a missing key keeps
the field's default (this replaces today's `Get(key, default)` fallbacks).

- `Serializer<T>` stays as an **override**: used when a specialization exists,
  otherwise the reflection walk runs.
- The serializer layer defines its own attributes, `scene::Key{ "m_OffsetX" }` (file
  key differs from the member name) and `scene::Transient{}` (not saved). Reflection
  stays generic, and `Hidden` is not about saving.

## Stays hand-written
- Entity and asset references (need `SaveContext` / `LoadContext`, `IdContext`).
- Presence-only markers such as `Disable` (an empty table whose existence is the data).
- Tagged types such as `Collider` with its `m_Shape` discriminator.
- Value types that are not plain fields (`Float2`: `Circle::m_Center` uses `.x()` and
  `.y()`), one small codec each.
- Existing file layouts: `Rect` writes `m_OffsetX` from the field `m_X`, so those need
  `Key` attributes or a migration. Existing scene files must keep loading.

## Tasks
- [ ] Count plain-data components, record the number (small)
- [ ] The field walk for TOML, write and read (medium)
- [ ] `scene::Key` and `scene::Transient` attributes (small)
- [ ] Fall back to the walk when no `Serializer<T>` exists (small)
- [ ] Convert plain-data components one at a time, deleting their serializers (medium)
- [ ] The same walk for XML, once the container question below is answered (medium)

## Tests
Per converted component: the output equals the old serializer's output on an existing
scene file, and old files still load. Missing key keeps the default.

## Risks and open questions
- XML has no arrays: how are containers written?
- Does a key rename need a scene or prefab file version bump?

## Out of scope
References, tagged types and presence markers stay as they are.

## Done when
The counted plain-data components have no hand-written serializer, and the scene round
trip tests pass on files written before the change.
