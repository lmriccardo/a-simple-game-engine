# Reflection-driven serialization

## Goal
Write and read reflected structs by walking their fields, so a plain-data component
needs no hand-written `Serializer<T>`. Today every component has a hand-written
`ToToml` / `FromToml` (see `Game/Scene/Serialize.hpp`).

**Why it is next:** reflection with field attributes is done (see
[reflection](../done/reflection.md)); this is what it was built for.

## Depends on
Nothing open. Own branch and PR.

## First step
Count how many components are plain data and write the number here. If most carry
references or renamed keys, the gain is smaller than it looks and this plan shrinks.

## Design
The walk writes straight into the format, with no intermediate value and no allocation.
It is a template over an `Archive` (TOML first, XML later) that offers
`Write(key, value)`, `Read(key, value&)` and `BeginTable(key)`.

```
Write(obj, archive):
  for each field of the object's TypeInfo:
    leaf type       -> leaf table: write(archive, key, field ptr)
    reflected class -> archive.BeginTable(key), recurse
    container       -> format-specific code
    else            -> skip or report
```

- **Leaf table:** `TypeId` to a pair of plain function pointers, `write` and `read`, for
  bool, every integer width, float, double and string. A value type such as `Float2` or
  a name id registers one pair. No `std::function`, no text parsing path.
- **Reading** is the same walk over a default-constructed object, so a missing key keeps
  the field's default (this replaces today's `Get(key, default)` fallbacks). Floats
  accept int values (TOML `y = 528` reads as `528.0`).
- `Serializer<T>` stays as an **override**: used when a specialization exists,
  otherwise the walk runs. Components migrate one at a time.
- The serializer layer defines its own attributes, `scene::Key{ "m_OffsetX" }` (file
  key differs from the member name) and `scene::Transient{}` (not saved). Reflection
  stays generic, and `Hidden` is not about saving.
- A module's leaf entries are dropped on unload, as `RecordingRegistry` does for types.

## Stays hand-written
- Entity and asset references (need `SaveContext` / `LoadContext`, `IdContext`).
- Presence-only markers such as `Disable` (an empty table whose existence is the data).
- Tagged types such as `Collider` with its `m_Shape` discriminator.
- Existing file layouts: `Rect` writes `m_OffsetX` from the field `m_X`, so those need
  `Key` attributes or a migration. Existing scene files must keep loading.

## Tasks
- [ ] Count plain-data components, record the number (small)
- [ ] `Archive` concept and the TOML archive over `TOMLTableView` (small)
- [ ] Leaf table with the built-in types, plus module unload cleanup (small)
- [ ] The field walk, write and read, including recursion into reflected classes (medium)
- [ ] `scene::Key` and `scene::Transient` attributes (small)
- [ ] Fall back to the walk when no `Serializer<T>` exists (small)
- [ ] Convert plain-data components one at a time, deleting their serializers (medium)
- [ ] The same walk for XML, once the container question below is answered (medium)

## Tests
Round trip per leaf type; a missing key keeps the default; float read from an int. Per
converted component: the output equals the old serializer's output on an existing scene
file, and old files still load.

## Risks and open questions
- XML has no arrays: how are containers written?
- Does a key rename need a scene or prefab file version bump?
- Whether enums (name to value) get a leaf entry now or later.

## Out of scope
References, tagged types and presence markers stay as they are. The quest filter types
and the editor's check of name and custom values do not use this yet; they can read the
same leaf table later, as their own item.

## Done when
The counted plain-data components have no hand-written serializer, and the scene round
trip tests pass on files written before the change.
