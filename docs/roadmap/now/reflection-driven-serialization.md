# Reflection-driven serialization

## Goal
Write and read reflected structs by walking their fields, so a plain-data component
needs no hand-written `Serializer<T>`. Today most components have a hand-written
`ToToml` / `FromToml` (see `Game/Scene/Serialize.hpp`).

**Why it is next:** reflection with field attributes is done (see
[reflection](../done/reflection.md)); this is what it was built for.

## Depends on
Nothing open. Own branch and PR.

## First step
**Counted: 8 of the 24 serialized components are plain data** and are converted:
`Velocity`, `Rigidbody`, `Camera`, `Name`, `RenderInfo`, `PathFollow`, `AudioSource`
and `Animator`. None of the engine's components was reflected before this, so each
conversion is an `ASGE_REFLECT` in its header plus deleting its serializer.

Once `Float2` and colour leaves existed, `Transform`, `UIRect`, `Interactable`,
`UIButton`, `UICheckbox` and `UISlider` converted too (`Interactable` was only
overlooked in the first count): 14 in all. Reflected enums then unblocked `UILabel`,
`UILayoutItem` and `UIProgressBar`, and optional sub-tables with `AsNumber` unblocked
`Sprite`, and lists unblocked `Path`: 19 in all.

The other 5 stay hand-written for now: `Collider`, `Hierarchy` (entity references),
`Disable` (marker), `UIPanel` (a layout variant, shorthand keys) and
`UIStateAppearance` (per-state sub-tables, optional values).

## Design
The walk writes straight into the TOML table, with no intermediate value and no
allocation. It is static: the component type is known where `Serializer<T>` is used, so
the walk iterates `Reflect<T>::k_Fields` and dispatches leaves with `if constexpr`.
`FieldInfo` supplies the member name and the attributes.

```
Write(obj, table):
  for each field of the object's reflected type:
    Transient       -> skip
    leaf type       -> table.Set(key, value)
    reflected class -> recurse into table.Table(key)
    else            -> compile error: keep a hand-written Serializer
```

- **Leaf types:** bool, every integer width (stored as int64, range-checked on read),
  float, double and string. A `Float2` is two floats under `<key>X` and `<key>Y`, so
  `Key{ "m_" }` on a position gives the existing `m_X` and `m_Y`. A colour is its packed
  `RGBATo32A` integer. An enum is its reflected name (see below).
- **Reading** is the same walk over a default-constructed object, so a missing key keeps
  the field's default (this replaces today's `Get(key, default)` fallbacks). Floats
  accept int values (TOML `y = 528` reads as `528.0`).
- `Serializer<T>` stays as an **override**: a constrained partial specialization covers
  every reflected `T`, and a full specialization still wins. `kTableName` is the
  unqualified type name.
- The serializer layer defines its own attributes, `scene::Key{ "m_OffsetX" }` (file
  key differs from the member name), `scene::Transient{}` (not saved) and
  `scene::Inline{}` (a nested class writes its fields into the parent table). Reflection
  stays generic, and `Hidden` is not about saving. Runtime-only fields are simply left
  out of `ASGE_REFLECT`. An unknown enum name now keeps the default (it used to become
  `TextAlign::None` or `VerticalAlign::Top`).
- **Enums are reflected, not special-cased in the serializer.** `ASGE_REFLECT_ENUM( E,
  Named( "left", T::Left ), ... )` (`Core/Meta/Reflection/Enum.hpp`) gives each
  enumerator the name it is shown and saved under, so a tool can list the options too.
  `EnumName`, `EnumFromName` and `EnumEntries` read it back. The walk stores the name,
  keeps the field's default for a missing or unknown name, and writes nothing for an
  enumerator with no name, so name every one (`TextAlign::None` included). An enum
  that is not reflected fails to compile.
- **Optional classes:** a `std::optional<T>` of a reflected class is a subtable that
  exists only while the optional holds a value (`Sprite`'s `SourceRect` and `Slice`).
- **Lists:** a `std::vector` of leaves is a native TOML array, of `Float2` two parallel
  arrays (`<key>X`, `<key>Y`, so `Key{ "m_Waypoint" }` gives `Path`'s layout), and of a
  reflected class an array of tables. Any container with `begin`, `end`, `clear` and
  `push_back` counts; no registry is needed. A missing or empty list keeps the field's
  default, since the TOML reader cannot tell them apart.
- **`scene::AsNumber{}`** stores an enum as its number, for files that already did
  (`Sprite`'s blend mode). A read takes only a number that matches a reflected
  enumerator.
- `math::Rect` is reflected in `Serialize.hpp` with the keys `x`, `y`, `w` and `h`. A
  `Collider` keeps its own `m_OffsetX` layout through `Serializer<math::Rect>`.
- A component with `void AfterLoad()` has it called after a read, for state derived from
  what was loaded (`Transform` sets `m_Dirty`, `UIProgressBar` resets its value).
- Not needed yet: a `TypeId` table of leaf functions, which only matters for a type not
  known at compile time (a module's component loaded by the editor), and a format
  `Archive`, which waits for the XML walk.

## Stays hand-written
- Entity and asset references (need `SaveContext` / `LoadContext`, `IdContext`).
- Presence-only markers such as `Disable` (an empty table whose existence is the data).
- Tagged types such as `Collider` with its `m_Shape` discriminator.
- Existing file layouts: `Rect` writes `m_OffsetX` from the field `m_X`, so those need
  `Key` attributes or a migration. Existing scene files must keep loading.

## Tasks
- [x] Count plain-data components, record the number (small)
- [x] The TOML field walk, write and read, including recursion into reflected classes (medium)
- [x] `scene::Key` and `scene::Transient` attributes (small)
- [x] Fall back to the walk when no `Serializer<T>` exists (small)
- [x] Convert the 8 plain-data components, deleting their serializers (medium)
- [x] Reflect enums and store them by name; convert `UILabel`, `UILayoutItem` and
      `UIProgressBar` (medium)
- [x] Lists of leaves, `Float2` and reflected classes; convert `Path` (small)
- [x] Optional classes and `AsNumber`; convert `Sprite` (small)
- [x] Leaf entries for `Float2` and packed colours, `Inline` and `AfterLoad`, then
      convert `Transform` and the colour-based UI components (medium)
- [ ] The same walk for XML, once the container question below is answered (medium)

## Tests
Round trip per leaf type; a missing key keeps the default; float read from an int; an
out-of-range integer keeps the default; `Key` and `Transient`; a converted component
writes the same keys as before. The existing scene round trip tests still pass.

## Risks and open questions
- XML has no arrays: how are lists written? The TOML walk shows the three shapes to
  render (leaf array, parallel `Float2` arrays, array of tables).
- A type-erased element description in `FieldInfo` (element type, size, append) for the
  inspector, once the editor needs lists of a module's types.
- Does a key rename need a scene or prefab file version bump?
- Enums beyond serialization: listing the options in the inspector, and the quest
  editor's check of enum values, can read `EnumEntries` later.

## Out of scope
References, tagged types and presence markers stay as they are. The quest filter types
and the editor's check of name and custom values do not use this yet; they can reuse
the same leaf handling later, as their own item.

## Done when
The counted plain-data components have no hand-written serializer, and the scene round
trip tests pass on files written before the change.
