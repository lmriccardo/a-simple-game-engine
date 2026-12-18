# Reflection-driven serialization
<!-- name: Reflection-driven serialization -->
<!-- summary: A reflected component saves itself to TOML by walking its fields; 19 of 24 converted, enums reflected. -->

**Goal:** write and read reflected structs by walking their fields, so a plain-data component needs no hand-written `Serializer<T>`.

**What shipped** (`src/ASGE/Game/Scene/ReflectSerializer.hpp`, `Serialize.hpp`)
- The walk writes straight into the TOML table, with no intermediate value and no allocation. Reading starts from a default-constructed component, so a missing key keeps the field's default.
- A constrained `Serializer<T>` covers any reflected `T`. A hand-written specialization still wins. The table is named after the unqualified type name.
- Field types: bool, integers (range-checked on read), float, double, string, `Float2` (`<key>X`, `<key>Y`), colours (packed `RGBATo32A`), enums, reflected structs, `std::optional` of one (a subtable that exists while engaged) and lists (a TOML array, parallel `Float2` arrays, or an array of tables). Any other field type fails to compile.
- Attributes in the serializer layer: `scene::Key` (another file key), `Transient` (reflected, not saved), `Inline` (a nested struct's fields go in the parent table) and `AsNumber` (an enum as its number). A component may define `AfterLoad()` for derived state (`Transform`, `UIProgressBar`).
- `math::Rect` is reflected with the keys `x`, `y`, `w`, `h`. `Collider` keeps its own `m_OffsetX` layout through `Serializer<math::Rect>`.

**Enums are reflected** (`Core/Meta/Reflection/Enum.hpp`)
- `ASGE_REFLECT_ENUM( E, Named( "left", T::Left ), ... )` names each enumerator. `EnumName`, `EnumFromName` and `EnumEntries` read it back for tools.
- The walk stores the name and writes nothing for an enumerator with no name, so every one is named. An unknown or missing name keeps the field's default; it used to become `TextAlign::None` or `VerticalAlign::Top`.

**Converted (19 of 24):** `Transform`, `Velocity`, `Rigidbody`, `Camera`, `Name`, `RenderInfo`, `PathFollow`, `AudioSource`, `Animator`, `Sprite`, `Path`, `UIRect`, `Interactable`, `UIButton`, `UICheckbox`, `UISlider`, `UILabel`, `UILayoutItem`, `UIProgressBar`. File layouts are unchanged. Each is an `ASGE_REFLECT` in its header; runtime-only fields are left out of the list.

**Stays hand-written, on purpose:** `Collider` (tagged shape), `Hierarchy` (entity references), `Disable` (presence-only marker), `UIPanel` (a layout variant, shorthand keys) and `UIStateAppearance` (per-state subtables, optional values).

**Tests:** `tests/unit/Components/ReflectSerializerTests.cpp`, plus the existing component and scene tests. The TOML builder test for an array of tables nested under an element subtable is in `TOMLBuilderTests.cpp`.

**Follow-up:** the XML walk, and a list description in `FieldInfo` for the inspector, are in [XML reflection serialization](../next/03-xml-reflection-serialization.md). The quest filter types and the editor's check of name and custom values can reuse the enum names later.
